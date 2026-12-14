#pragma once
#include "../src/tw_player_root_commit.hpp"
#include <stdexcept>

namespace tw_root_commit_tests {
namespace rc=standalone::tw_player_root_commit;
using native_join::Body;
inline void Require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class T> inline std::uintptr_t Address(T& object){return reinterpret_cast<std::uintptr_t>(&object);}
template<class T> inline void Put(std::uintptr_t at,const T& value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof value);}
inline bool ReadFixtureCache(const void* cache,Body& out){
    rc::Frame f{};
    if(!cache||!rc::mem::Read(reinterpret_cast<std::uintptr_t>(cache),f)||!rc::Unparented(f.parent))return false;
    out=f.local;
    return true;
}
struct Fixture;
inline thread_local Fixture* active{};
struct Fixture {
    alignas(16) std::array<std::byte,0x5540> actor{};
    rc::Frame caches[2]{};
    std::array<std::uintptr_t,2> handleSlot{};
    std::array<rc::mem::Handle,2> seats{};
    const std::uintptr_t previousGame=rc::mem::game;
    std::uintptr_t base=Address(caches)-rc::Cache;
    std::uint32_t generation=39;
    rc::Selection selected{};
    unsigned calls{},queries{};
    bool held{},dead{},switchOnConfirm{},releaseChecked{},captureError{};
    Fixture* previous=active;
    Fixture(){
        active=this;
        handleSlot[1]=Address(actor);
        seats[1]={Address(handleSlot),generation};
        Put(Address(actor)+0x80,Address(handleSlot));
        rc::mem::game=Address(seats)-0x41227b0;
        Put(Address(actor),base+standalone::tw_player_locator::PlayerVtable);
        Put(Address(actor)+0x5528,std::uint32_t{1});
        Put(Address(actor)+0x94,generation);
    }
    ~Fixture(){rc::mem::game=previousGame;active=previous;}
    rc::Frame Native() const{
        rc::Frame f{};std::memcpy(&f,actor.data()+0x100,sizeof f);return f;
    }
    void Native(const rc::Frame& f){Put(Address(actor)+0x100,f);}
    bool Authorize(const Body& root){
        rc::Frame initial{};
        initial.parent.names[0]=initial.parent.names[1]=0x7fcccccc;
        initial.parent.pose.v[7]=1;
        initial.local=root;
        Native(initial);
        rc::Frame accepted{};
        if(!rc::ReadAccepted(Address(actor),root,accepted))return false;
        rc::Change([&]{++selected.serial;selected.frame=accepted;});
        return true;
    }
    void Compete(const Body& body){auto f=Native();f.local=body;Native(f);}
    static bool __fastcall Select(std::uintptr_t addr,std::uint32_t gen,rc::Selection& result) noexcept {
        auto& f=*active;
        ++f.queries;
        if(f.held||f.dead||addr!=Address(f.actor)||gen!=f.generation)return false;
        result=f.selected;
        if(f.switchOnConfirm&&f.queries==2)++result.serial;
        return true;
    }
    static void* __fastcall Stock(void* dest,const void* source){
        auto& f=*active;
        ++f.calls;
        if(GetLastError()!=51)f.captureError=true;
        if(TryAcquireSRWLockExclusive(&rc::admissionLock)){
            f.releaseChecked=true;
            ReleaseSRWLockExclusive(&rc::admissionLock);
        }
        std::memcpy(dest,source,sizeof(rc::Frame));
        SetLastError(71);
        return dest;
    }
    void* Commit(unsigned slot=1,const void* source=nullptr){
        queries=0;
        const auto from=source?source:actor.data()+0x100;
        SetLastError(51);
        return rc::Dispatch(base,&Select,&Stock,&caches[slot],from);
    }
};
struct ReplayResult {
    Body physical{},cached{},nextPhysical{};
    unsigned stockCalls{},authorityWrites{};
    bool accepted{};
};
template<class After> inline ReplayResult ReplayWith(const Body& desired,const Body& competing,bool held,After&& after){
    Fixture f;
    ReplayResult result{};
    result.accepted=f.Authorize(desired);
    f.held=held;
    f.Compete(competing);
    const auto count=rc::corrected.load();
    f.Commit();
    result.physical=f.Native().local;
    result.cached=f.caches[1].local;
    after(Address(f.actor),&f.caches[1]);
    result.nextPhysical=f.Native().local;
    result.stockCalls=f.calls;
    result.authorityWrites=static_cast<unsigned>(rc::corrected.load()-count);
    return result;
}
inline ReplayResult Replay(const Body& desired,const Body& competing,bool held=false){
    return ReplayWith(desired,competing,held,[](std::uintptr_t,const void*){});
}
inline void Units(){
    const Body want{{23,-6,17,1,.5f,-.5f,.5f,-.5f}},other{{11,25,56,1,-.5f,.5f,.5f,.5f}};
    Fixture f;
    Require(f.Authorize(want),"admit actual stock unparented root readback");
    // World/local full pose, rotation or position are converted upstream. All seven
    // native routines notify the same cache after writing the indicated actor lanes.
    for(unsigned path=0;path<std::size(rc::Writers);++path){
        auto candidate=want;
        if(path<=2||path>=5)for(unsigned i=0;i<4;++i)candidate.v[i]=other.v[i];
        if(path<=4)for(unsigned i=4;i<8;++i)candidate.v[i]=other.v[i];
        f.Compete(candidate);
        const auto before=f.calls;
        Require(f.Commit()==&f.caches[1]&&f.calls==before+1&&GetLastError()==71&&!f.captureError&&
                f.releaseChecked&&f.Native().local.v==want.v&&f.caches[1].local.v==want.v,
                "playable setter publishes corrected physical frame once through native copy");
    }
    const auto writes=rc::corrected.load();
    f.Commit();
    Require(rc::corrected.load()==writes&&f.Native().local.v==want.v,"already correct physical root is untouched");
    f.Compete(other);f.Commit(0);
    Require(f.queries==0&&f.Native().local.v==other.v&&f.caches[0].local.v==other.v,"seat-zero cache forwards untouched");
    f.held=true;
    f.Commit();Require(f.Native().local.v==other.v&&f.caches[1].local.v==other.v,"paired move retains physical and cached roots");
    f.held=false;
    const Body resumed{{51,19,9,1,0,0,0,1}};
    Require(f.Authorize(resumed),"re-arm same actor with fresh handback target");
    f.Compete(other);f.Commit();
    Require(f.Native().local.v==resumed.v&&f.caches[1].local.v==resumed.v,"same native actor resumes ordinary ownership on handback");
    f.dead=true;f.Compete(other);f.Commit();
    Require(f.Native().local.v==other.v,"dead playable retains native placement");f.dead=false;
    f.switchOnConfirm=true;f.Commit();
    Require(f.Native().local.v==other.v,"changed selection never wins the write");f.switchOnConfirm=false;
    auto frame=f.Native();frame.parent.handle=91;f.Native(frame);f.Commit();
    Require(f.Native().local.v==other.v&&f.caches[1].parent.handle==91,"foreign parent and its local frame are preserved");
    rc::Frame output{};
    Require(!rc::ReadAccepted(Address(f.actor),other,output),"attached source cannot arm arbitration");
    frame.parent.handle=0;frame.parent.names[0]=7;f.Native(frame);f.Commit();
    Require(f.Native().local.v==other.v,"different unparented context is preserved");
    frame.parent=f.selected.frame.parent;f.Native(frame);
    Put(Address(f.actor)+0x94,f.generation+1);f.Commit();
    Require(f.Native().local.v==other.v,"recycled address cannot receive an old generation");
    Put(Address(f.actor)+0x94,f.generation);
    Put(Address(f.actor)+0x5528,std::uint32_t{0});f.Commit();
    Require(!f.queries&&f.Native().local.v==other.v,"foreign physical seat declines before lookup");
    Put(Address(f.actor)+0x5528,std::uint32_t{1});
    {rc::NetworkSetScope outer;rc::NetworkSetScope nested;f.Commit();}
    Require(!f.queries&&f.Native().local.v==other.v,"genuine incoming SET bypasses previous owner target");
    rc::Change([&]{f.Commit();});
    Require(!f.queries&&f.Native().local.v==other.v,"concurrent transition forwards without waiting for admission");
    f.Commit();Require(f.Native().local.v==resumed.v&&f.caches[1].local.v==resumed.v,"ordinary correction recovers");
    const auto refusals=standalone::root_write::refusals.next.load();
    const auto repairs=rc::repairedInvalid.load();
    Body broken=other;broken.v[7]=0;
    f.Compete(broken);const auto before=f.calls;f.Commit();
    Require(f.calls==before+1&&f.caches[1].local.v==resumed.v&&rc::repairedInvalid==repairs+1&&
            standalone::root_write::refusals.next==refusals,"a repaired competing pose is published, and is not a refused cache copy");
    f.held=true;f.Compete(broken);const auto blocked=rc::blockedCacheLocal.load();f.Commit();
    Require(f.calls==before+1&&f.caches[1].local.v==resumed.v&&rc::blockedCacheLocal==blocked+1,
            "invalid outgoing local pose actually blocks the stock copy");
    f.Compete(other);const auto changed=rc::blockedCacheBinding.load();
    f.handleSlot[1]=0;f.Commit();
    Require(f.calls==before+1&&rc::blockedCacheBinding==changed+1,"retired binding cannot publish a valid pose to the old cache");
    f.handleSlot[1]=Address(f.actor);auto attached=f.Native();attached.parent.pose.v[7]=0;f.Native(attached);
    const auto badParent=rc::blockedCacheParent.load();f.Commit();
    Require(f.calls==before+1&&rc::blockedCacheParent==badParent+1,"invalid outgoing parent cannot replace valid cached data");
    attached.parent.pose.v[7]=1;f.Native(attached);f.Commit();
    Require(f.calls==before+2&&f.caches[1].local.v==other.v,"fresh native copy resumes on the verified binding");
    Body invalid=want;invalid.v[7]=9;
    Require(!f.Authorize(invalid)&&!rc::Verify(0),"invalid accepted input rejected");
}
} // namespace tw_root_commit_tests
