#pragma once
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace nr_pose_permissions {
struct Region {std::uintptr_t begin{},end{};std::uint64_t at{};};
// Permissions do not establish object identity. Callers still validate every
// actor/job/range immediately before guarded writes. Only the network worker
// queries Windows. Cache misses defer presentation; they never authorize writes.
class Broker {
    struct Request {std::uintptr_t at{};std::uint64_t epoch{};bool renew{};};
    SRWLOCK lock_=SRWLOCK_INIT;
    std::array<Region,32> regions_{};
    std::array<Request,64> pending_{};
    unsigned cursor_{};std::uint64_t epoch_{1};
    std::atomic<std::uint64_t> revision_{1};
    bool executable_{};
    bool Find(std::uintptr_t at,std::uint64_t now,Region& out)const{
        for(const auto& r:regions_)if(r.begin<=at&&at<r.end&&now>=r.at&&now-r.at<LifetimeMs){out=r;return true;}
        return false;
    }
    // Caller holds lock_. A renewal never authorizes a new write: it only
    // asks the worker to replace a still-current permission proof in time.
    bool Queue(std::uintptr_t at,bool renew){
        Request* free=nullptr;
        for(auto& p:pending_){if(p.at==at){const bool added=renew&&!p.renew;p.renew=p.renew||renew;return added;}if(!p.at&&!free)free=&p;}
        if(!free){++full;return false;}*free={at,epoch_,renew};return true;
    }
public:
    static constexpr std::uint64_t LifetimeMs=5000,RefreshAfterMs=3000,RefreshRetryMs=100;
    std::atomic<std::uint64_t> queries{},hits{},deferred{},busy{},full{},denied{},invalidated{},queryTicks{},maxQueryTicks{};
    std::atomic<std::uint64_t> renewQueued{},renewed{},renewBusy{},revoked{},discardedResults{};
    explicit Broker(bool executable=false):executable_(executable){}
    static bool Query(std::uintptr_t at,Region& out,bool executable=false){
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof(info)))return false;
        const auto p=info.Protect&0xff;const auto base=reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        const bool writable=p==PAGE_READWRITE||p==PAGE_WRITECOPY||
            (executable&&(p==PAGE_EXECUTE_READWRITE||p==PAGE_EXECUTE_WRITECOPY));
        if(info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!writable||!info.RegionSize||base>UINTPTR_MAX-info.RegionSize)return false;
        out={base,base+info.RegionSize,0};return base<=at&&out.end>at;
    }
    std::uint64_t Revision()const{return revision_.load(std::memory_order_acquire);}
    void Invalidate(){AcquireSRWLockExclusive(&lock_);regions_={};pending_={};++epoch_;++revision_;ReleaseSRWLockExclusive(&lock_);++invalidated;}
    // Only the player writer calls this while its exact actor/buffers still
    // match a live proof. Enemy scheduling remains unchanged. No OS calls.
    void Refresh(std::uintptr_t at,std::size_t size,std::uint64_t now){
        if(at<0x10000||!size||size>65536||at>UINTPTR_MAX-size)return;
        if(!TryAcquireSRWLockExclusive(&lock_)){++renewBusy;return;}
        const auto end=at+size;
        while(at<end){
            Region r;
            if(!Find(at,now,r)){Queue(at,false);break;}
            // VirtualQuery starts at the queried page. An interior buffer can
            // therefore return only a suffix of this still-writable region.
            // Renew its verified base so different buffer orders cannot cause
            // false narrowing/revocation or one-frame native pose leaks.
            if(now-r.at>=RefreshAfterMs&&Queue(r.begin,true))++renewQueued;
            at=r.end;
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    bool Resolve(std::uintptr_t at,Region& out,std::uint64_t now){
        if(at<0x10000)return false;
        if(!TryAcquireSRWLockExclusive(&lock_)){++busy;return false;}
        if(Find(at,now,out)){ReleaseSRWLockExclusive(&lock_);++hits;return true;}
        Queue(at,false);
        ReleaseSRWLockExclusive(&lock_);++deferred;
#ifdef NR_POSE_PERMISSIONS_SYNCHRONOUS_FIXTURE
        // Old native ABI fixtures exercise immediate application in fake memory.
        // Separate r8 tests run the actual deferred path without this define.
        for(unsigned i=0;i<64;++i){Pump(now);AcquireSRWLockShared(&lock_);const bool found=Find(at,now,out);ReleaseSRWLockShared(&lock_);if(found)return true;}
#endif
        return false;
    }
    bool Check(std::uintptr_t at,std::size_t size,std::uint64_t now,std::uint64_t* checkedAt=nullptr){
        if(at<0x10000||!size||size>65536||at>UINTPTR_MAX-size)return false;
        const auto end=at+size;
        while(at<end){Region r;if(!Resolve(at,r,now))return false;if(checkedAt&&r.at<*checkedAt)*checkedAt=r.at;at=r.end;}
        return true;
    }
    template<class QueryFn> bool Pump(std::uint64_t now,QueryFn&& query){
        Request request;
        AcquireSRWLockExclusive(&lock_);
        for(auto& p:pending_)if(p.at){Region cached;const auto queued=p;p={};
            if(Find(queued.at,now,cached)&&(!queued.renew||now-cached.at<RefreshAfterMs))continue;
            request=queued;break;}
        ReleaseSRWLockExclusive(&lock_);
        if(!request.at)return false;
        Region result;LARGE_INTEGER begin{},end{};QueryPerformanceCounter(&begin);
        const bool ok=query(request.at,result);QueryPerformanceCounter(&end);++queries;
        const auto elapsed=static_cast<std::uint64_t>(end.QuadPart-begin.QuadPart);queryTicks+=elapsed;
        auto previous=maxQueryTicks.load();while(previous<elapsed&&!maxQueryTicks.compare_exchange_weak(previous,elapsed)){}
        const bool accepted=ok&&result.begin<=request.at&&result.end>request.at;
        if(!accepted)++denied;
        // Query completion time is conservative: the snapshot was made at the
        // start of this worker pass, not at the next animation callback.
        result.at=now;
        AcquireSRWLockExclusive(&lock_);
        if(request.epoch!=epoch_)++discardedResults;
        else if(!accepted){
            // A negative refresh revokes the old proof immediately, including
            // any caller memo made from it. Do not retain it until the TTL.
            for(auto& r:regions_)if(r.begin<=request.at&&request.at<r.end)r={};
            ++revision_;++revoked;
        }else{
            Region* same=nullptr;bool narrowed=false;
            for(auto& r:regions_){
                if(r.begin==result.begin&&r.end==result.end){same=&r;continue;}
                if(r.begin<result.end&&result.begin<r.end){
                    if(r.begin<result.begin||r.end>result.end)narrowed=true;r={};
                }else if(r.begin<=request.at&&request.at<r.end){narrowed=true;r={};}
            }
            // Renew in place so repeated refreshes cannot evict other live
            // buffers with duplicate copies of this same memory region.
            if(same)*same=result;else regions_[cursor_++%regions_.size()]=result;
            if(narrowed){++revision_;++revoked;}
            if(request.renew)++renewed;
        }
        ReleaseSRWLockExclusive(&lock_);return true;
    }
    bool Pump(std::uint64_t now){return Pump(now,[&](std::uintptr_t at,Region& r){return Query(at,r,executable_);});}
    std::string Json()const{
        LARGE_INTEGER f{};QueryPerformanceFrequency(&f);const double scale=1000000.0/static_cast<double>(f.QuadPart);
        return "{\"queries\":"+std::to_string(queries.load())+",\"hits\":"+std::to_string(hits.load())+
            ",\"deferred\":"+std::to_string(deferred.load())+",\"busy\":"+std::to_string(busy.load())+",\"queueFull\":"+std::to_string(full.load())+
            ",\"denied\":"+std::to_string(denied.load())+",\"invalidated\":"+std::to_string(invalidated.load())+
            ",\"renewQueued\":"+std::to_string(renewQueued.load())+",\"renewed\":"+std::to_string(renewed.load())+
            ",\"renewBusy\":"+std::to_string(renewBusy.load())+",\"revoked\":"+std::to_string(revoked.load())+
            ",\"discardedResults\":"+std::to_string(discardedResults.load())+
            ",\"totalUs\":"+std::to_string(static_cast<double>(queryTicks.load())*scale)+",\"maxUs\":"+std::to_string(static_cast<double>(maxQueryTicks.load())*scale)+"}";
    }
};
inline Broker enemies{false},player{true};
}
