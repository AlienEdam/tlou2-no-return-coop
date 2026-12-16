// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <limits>

namespace standalone::partner_health {
using Id=std::uint64_t;
struct Pools {
    Id primary{},secondary{};
    int hp{-1},down{-1};
    bool Owns(Id component)const{return component&&(component==primary||component==secondary);}
};
struct Seat {
    Id slot{},generation{},body{};
    Pools pools{};
};
enum class Operation {Debit,Set,Prediction,Die,Reaction};
inline const char* Name(Operation op){
    switch(op){
    case Operation::Debit:return "debit";
    case Operation::Set:return "set";
    case Operation::Prediction:return "prediction";
    case Operation::Die:return "die";
    default:return "hit response";
    }
}
inline bool Withhold(Operation op,float amount){
    switch(op){
    case Operation::Debit:return !(amount<=0.f);
    case Operation::Set:return amount<=0.f;
    case Operation::Reaction:return false;
    default:return true;
    }
}
template<class View,class Link,class Key> bool OwnerTerminal(const View& view,const Link& link,Id version,const Key& key){
    return view.terminal&&key.Valid()&&view.deathRoom.generation==version&&view.deathRoom.link.Same(link)&&
        view.deathRoom.link.host==link.host&&(key.VictimHost()!=link.host||key.cause==decltype(key.cause)::BothDown);
}
struct Gate {
    Seat local{},partner{};
    Id publishedLocal{},localGeneration{},publishedPartner{},partnerGeneration{};
    bool encounter{},signedTerminal{};
    bool Protect(Id component)const{
        return encounter&&!signedTerminal&&partner.slot&&partner.generation&&local.slot&&local.generation&&
            local.body&&partner.body&&local.body!=partner.body&&local.slot!=partner.slot&&
            local.slot==publishedLocal&&local.generation==localGeneration&&
            partner.slot==publishedPartner&&partner.generation==partnerGeneration&&
            partner.pools.Owns(component)&&!local.pools.Owns(component);
    }
};
struct Clock {
    Id frame{},lease{},generation{},sequence{};
    bool host{},live{};
};
struct Write {
    Id hit{},component{},cached{};
    Pools before{},after{};
    float debit{};
    const char* method{};
    const char* decision{};
};
struct Loss {
    Clock clock{};
    Write write{};
    Id tick{},nextFrame{},nextSequence{};
    const char* exit{};
};
struct Hide {
    Clock clock{};
    Id tick{},caller{};
    const char* method{};
    bool terminal{};
};
struct Evidence {
    Clock current{};
    Loss zero{};
    Hide hidden{};
    Pools previous{};
    void Lost(Id lease,Id generation,Id tick,const Write& write){
        if(!lease||lease!=current.lease||generation!=current.generation||!current.live||
           zero.clock.lease==lease)return;
        const bool primary=write.before.primary&&write.before.primary==write.after.primary&&
            write.before.hp>0&&write.after.hp==0;
        const bool secondary=write.before.secondary&&write.before.secondary==write.after.secondary&&
            write.before.down>0&&write.after.down==0&&write.after.hp==0;
        if(!primary&&!secondary)return;
        zero={current,write,tick};
    }
    void Sample(Clock clock,Id tick,Pools pools,Id cached){
        const bool continuous=current.lease==clock.lease&&current.generation==clock.generation&&current.live;
        current=clock;
        if(continuous)Lost(clock.lease,clock.generation,tick,{0,pools.primary,cached,previous,pools,
            std::numeric_limits<float>::quiet_NaN(),"frame readback","write not observed"});
        previous=pools;
    }
    void Placement(Id frame,Id sequence,const char* reason){
        if(zero.tick&&!zero.exit&&frame>=zero.clock.frame){
            zero.nextFrame=frame;zero.nextSequence=sequence;zero.exit=reason;
        }
    }
    void Visibility(bool before,bool after,Id tick,Id caller,const char* method,bool terminal){
        if(before&&!after&&current.lease&&hidden.clock.lease!=current.lease)
            hidden={current,tick,caller,method,terminal};
    }
};
// Copy a few words under a non-waiting claim. No engine calls or formatting
// inside the claim. Last incidents survive the end of the encounter.
class Journal {
    std::atomic_flag busy{};
    Evidence evidence{};
    std::atomic<Id> missed{};
public:
    template<class Fn> void Update(Fn fn){
        if(busy.test_and_set(std::memory_order_acquire)){++missed;return;}
        fn(evidence);
        busy.clear(std::memory_order_release);
    }
    std::string Status(){
        Evidence copy{};
        Update([&](Evidence& e){copy=e;});
        std::ostringstream out;
        const auto clock=[&](const Clock& c){
            out<<"\"frame\":"<<c.frame<<",\"lease\":"<<c.lease<<",\"generation\":"<<c.generation
               <<",\"ownerSequence\":"<<c.sequence<<",\"ownerLive\":"<<c.live<<",\"seat\":\""<<(c.host?"host":"guest")<<"\"";
        };
        out<<std::boolalpha<<"{\"missed\":"<<missed.load()<<",\"firstZero\":";
        const auto& z=copy.zero;
        if(!z.tick)out<<"null";
        else{
            const auto& w=z.write;
            out<<'{';clock(z.clock);
            out<<",\"tick\":"<<z.tick<<",\"hit\":"<<w.hit<<",\"method\":\""<<w.method
               <<"\",\"decision\":\""<<w.decision<<"\",\"component\":"<<w.component
               <<",\"cachedPrimary\":"<<w.cached<<",\"currentPrimary\":"<<w.before.primary
               <<",\"cachedMatch\":"<<(w.cached==w.before.primary)<<",\"debit\":";
            if(std::isfinite(w.debit))out<<w.debit;else out<<"null";
            out<<",\"primary\":["<<w.before.hp<<','<<w.after.hp<<"],\"secondary\":["<<w.before.down<<','<<w.after.down
               <<"],\"nextFrame\":"<<z.nextFrame<<",\"nextSequence\":"<<z.nextSequence
               <<",\"nextPlacement\":\""<<(z.exit?z.exit:"pending")<<"\"}";
        }
        out<<",\"firstHudHidden\":";
        const auto& h=copy.hidden;
        if(!h.tick)out<<"null";
        else{
            out<<'{';clock(h.clock);
            out<<",\"tick\":"<<h.tick<<",\"caller\":"<<h.caller<<",\"method\":\""<<h.method
               <<"\",\"terminal\":"<<h.terminal<<'}';
        }
        out<<'}';return out.str();
    }
};
inline Journal journal;
inline std::atomic<Id> cachedPrimary{};
struct Placement {
    Id frame{},sequence{};
    const char* reason{"no session"};
    ~Placement(){journal.Update([&](Evidence& e){e.Placement(frame,sequence,reason);});}
    void Begin(Id lease){
        journal.Update([&](Evidence& e){
            if(!lease||e.current.lease!=lease)e.current={};
            e.current.frame=frame;
        });
    }
    void Owner(Clock clock,Id tick,Pools pools,Id cached){
        sequence=clock.sequence;
        journal.Update([&](Evidence& e){e.Sample(clock,tick,pools,cached);});
    }
};
}
