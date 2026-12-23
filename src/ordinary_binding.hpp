#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::ordinary_binding {
using Id=std::uint64_t;
enum class Read {MissingFamily, MissingRig, Infected, Other, Dog};
struct Probe {Read result{};unsigned rig{};};
enum class Decision {First, Ordinary, Rechecked, HoldFamily, HoldRig, Unsupported, RigChanged, Unverified};
inline const char* Name(Decision d){
    constexpr const char* names[]{"first verified binding","ordinary lease verified","same-pass recheck verified",
        "family unreadable twice","rig unreadable twice","unsupported family","receiver rig changed","lease or identity unverified"};
    return names[static_cast<unsigned>(d)];
}
inline bool Held(Decision d){return d==Decision::HoldFamily||d==Decision::HoldRig;}
template<class Verify,class ReadNow>
Decision Admit(unsigned previousRig,Verify verify,ReadNow read,unsigned& rig){
    if(!verify())return Decision::Unverified;
    auto probe=read();
    bool repeated=false;
    if(previousRig&&(probe.result==Read::MissingFamily||probe.result==Read::MissingRig)){
        if(!verify())return Decision::Unverified;
        probe=read();repeated=true;
    }
    if(!verify())return Decision::Unverified;
    if(probe.result==Read::Other)return Decision::Unsupported;
    if(probe.result==Read::Dog&&!probe.rig)return Decision::Unverified;
    if(probe.result!=Read::Infected&&probe.result!=Read::Dog)return !previousRig?Decision::Unverified:
        probe.result==Read::MissingRig?Decision::HoldRig:Decision::HoldFamily;
    if(previousRig&&previousRig!=probe.rig)return Decision::RigChanged;
    rig=probe.rig;
    return repeated?Decision::Rechecked:previousRig?Decision::Ordinary:Decision::First;
}

// The script owns enrollment. The receiver alone crosses the fresh-input fence.
// A generation change or an intervening second outage invalidates an in-flight store.
enum class Mode:unsigned {Off,Ready,Unresolved,AwaitPacket};
struct Gate {
    std::atomic<Id> word{};
    std::atomic<Id> firstFresh{};
    std::uint32_t Floor(unsigned lease)const{
        const auto mark=firstFresh.load();
        return Lease(mark)==lease?static_cast<std::uint32_t>(mark):0;
    }
    static Mode State(Id word){return static_cast<Mode>(word&3);}
    static Id Lease(Id word){return word>>32;}
    void Open(unsigned lease){firstFresh=0;word.store(Id(lease)<<32|1);}
    void Close(){word.store(0);}
    void Publish(bool missing){
        auto old=word.load();
        for(;;){
            if(!old)return;
            const auto mode=State(old);
            if(missing&&mode==Mode::Unresolved)return;
            if(!missing&&mode!=Mode::Unresolved)return;
            const Id next=missing?((old&~Id{3})+4)|2:(old&~Id{3})|3;
            if(word.compare_exchange_weak(old,next))return;
        }
    }
    bool Fresh(Id observed,std::uint32_t seq){
        if(State(observed)!=Mode::AwaitPacket)return State(observed)==Mode::Ready&&word.load()==observed;
        firstFresh.store((observed&0xffffffff00000000ULL)|seq);
        return word.compare_exchange_strong(observed,(observed&~Id{3})|1);
    }
};
struct Ticket {
    Gate* gate{};unsigned lease{};
    bool operator==(const Ticket&)const=default;
    Id Read()const{
        const auto word=gate?gate->word.load():0;
        return Gate::Lease(word)==lease?word:0;
    }
    bool Holding()const{const auto w=Read();return w&&Gate::State(w)!=Mode::Ready;}
};
inline bool AfterFloor(std::uint32_t seq,std::uint32_t first){return !first||static_cast<std::int32_t>(seq-first)>=0;}
}
