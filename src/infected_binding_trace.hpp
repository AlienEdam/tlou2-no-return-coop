#pragma once
#include "ordinary_frame.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <sstream>

// Evidence only. Writers try once. A missed builder or a late post pass must
// never borrow the previous job's joint readback.
namespace standalone::infected_binding {
using Id=std::uint64_t;
struct Check {
    Id binding{},handle{},original{},registered{},current{},id{},look{},model{},rig{},control{};
    unsigned generation{};
    const char* failed="none";
    const char* follow="not attempted";
    bool operator==(const Check&)const=default;
};
struct Event : Check {
    Id frame{},tick{},spawner{},serial{};
    unsigned slot{},occurrence{},sequence{},fence{},senderSkeleton{},bodySkeleton{};
    const char* result="unchecked";
    bool draw{};
    Id jointHash{};
    std::array<float,6> local{};
    bool Same(const Event& e)const{
        return static_cast<const Check&>(*this)==e&&result==e.result&&
            senderSkeleton==e.senderSkeleton&&bodySkeleton==e.bodySkeleton;
    }
};
struct Post {
    Id frame{},actor{},handle{},rig{},model{},id{};
    unsigned generation{};
};
class Journal {
    static constexpr unsigned Capacity=2048,First=128;
    struct History {Id total{};std::array<Event,Capacity> events{};};
    History history_{};
    std::array<Event,64> last_{};
    std::array<std::atomic<Id>,32> pending_{};
    std::atomic_flag busy_{};
    std::atomic<Id> dropped_{};
    static Id Index(Id serial){return serial<=First?serial-1:First+(serial-First-1)%(Capacity-First);}
public:
    void Record(Event e){
        if(!e.binding||!e.handle||e.slot>=32)return;
        if(busy_.test_and_set(std::memory_order_acquire)){++dropped_;return;}
        auto& last=last_[e.slot+(e.draw?32:0)];
        if(!last.Same(e)){
            e.serial=++history_.total;
            history_.events[Index(e.serial)]=last=e;
            if(e.draw)pending_[e.slot].store(e.handle,std::memory_order_release);
        }
        busy_.clear(std::memory_order_release);
    }
    template<class Read>void Finish(const Post& p,Read read){
        if(!p.frame||!p.handle||!p.actor)return;
        for(unsigned i=0;i<pending_.size();++i){
            if(pending_[i].load(std::memory_order_acquire)!=p.handle)continue;
            if(busy_.test_and_set(std::memory_order_acquire)){++dropped_;return;}
            const auto job=last_[32+i];
            const bool match=job.frame==p.frame&&job.current==p.actor&&job.handle==p.handle&&
                job.generation==p.generation&&job.id==p.id&&job.model==p.model&&job.rig==p.rig;
            if(job.frame<=p.frame)pending_[i]=0;
            busy_.clear(std::memory_order_release);
            if(!match)continue;
            std::array<float,6> local{};
            const auto hash=read(local);
            if(!hash)return;
            if(busy_.test_and_set(std::memory_order_acquire)){++dropped_;return;}
            auto& e=history_.events[Index(job.serial)];
            if(e.serial==job.serial){e.jointHash=hash;e.local=local;}
            busy_.clear(std::memory_order_release);
            return;
        }
    }
    std::string Json(){
        auto h=std::make_unique<History>();
        if(busy_.test_and_set(std::memory_order_acquire))return "{\"busy\":true}";
        *h=history_;
        busy_.clear(std::memory_order_release);
        std::ostringstream out;
        out<<"{\"total\":"<<h->total<<",\"dropped\":"<<dropped_.load()<<",\"events\":[";
        for(Id n=1;n<=h->total;++n){
            if(n==First+1&&h->total>Capacity)n=h->total-(Capacity-First)+1;
            const auto& e=h->events[Index(n)];
            if(n>1)out<<',';
            out<<"{\"serial\":"<<n<<",\"tick\":"<<e.tick<<",\"frame\":"<<e.frame<<",\"stage\":\""<<(e.draw?"draw":"receive")
               <<"\",\"binding\":"<<e.binding<<",\"slot\":"<<e.slot<<",\"spawner\":"<<e.spawner<<",\"occurrence\":"<<e.occurrence
               <<",\"handle\":"<<e.handle<<",\"generation\":"<<e.generation<<",\"id\":"<<e.id<<",\"look\":"<<e.look
               <<",\"original\":"<<e.original<<",\"registered\":"<<e.registered<<",\"current\":"<<e.current
               <<",\"model\":"<<e.model<<",\"rig\":"<<e.rig<<",\"control\":"<<e.control
               <<",\"failed\":\""<<e.failed<<"\",\"follow\":\""<<e.follow<<"\",\"result\":\""<<e.result
               <<"\",\"sequence\":"<<e.sequence<<",\"fence\":"<<e.fence<<",\"senderSkeleton\":"<<e.senderSkeleton
               <<",\"bodySkeleton\":"<<e.bodySkeleton<<",\"finalCoreHash\":"<<e.jointHash<<",\"localJoints1and2\":";
            if(!e.jointHash)out<<"null";
            else{out<<'[';for(unsigned j=0;j<e.local.size();++j)out<<(j?",":"")<<e.local[j];out<<']';}
            out<<'}';
        }
        return out.str()+"]}";
    }
};
inline Journal journal;
}
