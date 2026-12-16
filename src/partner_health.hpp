// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <array>
#include <memory>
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
// Each life starts empty. Slots only transition from zero to one address.
// A concurrent observation can fill the next slot, never evict a known pool.
struct Components {
    static constexpr unsigned Capacity=128;
    std::array<std::atomic<Id>,Capacity> slots{};
    bool Remember(Id pool){
        if(!pool)return false;
        for(auto& slot:slots){
            auto value=slot.load(std::memory_order_relaxed);
            if(!value&&slot.compare_exchange_strong(value,pool,std::memory_order_relaxed))return true;
            if(value==pool)return true;
        }
        return false;
    }
    bool Contains(Id pool)const{
        for(const auto& slot:slots){
            const auto value=slot.load(std::memory_order_relaxed);
            if(!value)return false;
            if(value==pool)return true;
        }
        return false;
    }
};
struct Seat {
    Id slot{},generation{},body{};
    Pools pools{};
};
enum class Operation {Debit,Set,Reaction};
inline const char* Name(Operation op){
    return op==Operation::Debit?"debit":op==Operation::Set?"set":"hit response";
}
inline bool Withhold(Operation op,float amount){
    return (op==Operation::Debit&&!(amount<=0.f))||(op==Operation::Set&&amount<=0.f);
}
enum class Owner {Unverified,Partner,Other,SignedTerminal};
// Only known pools enter validation. A failed check is never a release.
template<class Check>
bool Inspect(const Components& known,Id component,Operation op,float amount,Check check){
    if(!known.Contains(component))return false;
    auto owner=check();
    if(owner==Owner::Unverified)owner=check();
    return Withhold(op,amount)&&owner!=Owner::Other&&owner!=Owner::SignedTerminal;
}
template<class Key,class Link> bool OwnerTerminal(const Key& key,const Link& link,std::array<Id,2> incarnations){
    return key.Valid()&&key.bodies==incarnations&&key.hostBoot==link.hostBoot&&key.guestBoot==link.joinBoot&&
        key.run==link.run&&key.encounter==link.encounter&&
        (key.VictimHost()!=link.host||key.cause==decltype(key.cause)::BothDown);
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
    Id received{},lastSequence{};
    bool Fresh(Id now)const{return live&&received&&now>=received&&now-received<=350;}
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
    Id tick{},nextFrame{},nextSequence{},order{};
    const char* exit{};
};
struct Hide {
    Clock clock{};
    Id tick{},caller{};
    const char* method{};
    bool terminal{};
};
inline std::atomic<Id> eventOrder{};
inline const char* Outcome(bool life,bool admitted,bool measured,bool matches){
    if(!life)return "life refused before publication";
    if(!measured)return "final position unavailable";
    if(!matches)return "final position mismatch";
    return admitted?"placed":"root publication refused";
}
struct Evidence {
    Clock current{};
    Loss zero{};
    Hide hidden{};
    Pools previous{};
    Clock sampled{},rediscovered{};
    Id rediscoveredAt{},priorFrame{},priorReceived{};
    void Retire(Id lease){
        if(zero.tick&&!zero.exit&&zero.clock.lease==lease)zero.exit="retired";
        if(current.lease==lease){current={};sampled={};previous={};}
    }
    void Begin(Id frame,Id lease,Id generation){
        if(current.lease!=lease||current.generation!=generation)Retire(current.lease);
        current.frame=frame;current.lease=lease;current.generation=generation;
        current.live=false;current.sequence=0;
    }
    void Lost(Id lease,Id generation,Id tick,const Write& write){
        if(!lease||lease!=current.lease||generation!=current.generation||!current.Fresh(tick))return;
        const bool primary=write.before.primary&&write.before.primary==write.after.primary&&
            write.before.hp>0&&write.after.hp==0;
        const bool secondary=write.before.secondary&&write.before.secondary==write.after.secondary&&
            write.before.down>0&&write.after.down==0&&write.after.hp==0;
        if(!primary&&!secondary)return;
        // A direct observation closes this positive interval, even if the
        // next frame is missed. A fresh positive sample opens another one.
        previous=write.after;
        if(zero.clock.lease!=lease)zero={current,write,tick,0,0,++eventOrder};
    }
    void Sample(Clock clock,Id tick,Pools pools,Id cached){
        const bool same=sampled.lease&&sampled.lease==clock.lease&&sampled.generation==clock.generation;
        const bool continuous=same&&sampled.frame+1==clock.frame&&sampled.Fresh(tick);
        clock.lastSequence=clock.sequence?clock.sequence:current.lastSequence;
        clock.live=clock.Fresh(tick);
        current=clock;
        if(!clock.live)return;
        if(same&&!continuous&&rediscovered.lease!=clock.lease&&pools.hp==0&&
           ((pools.primary&&pools.primary==previous.primary&&previous.hp>0)||
            (pools.secondary&&pools.secondary==previous.secondary&&previous.down>0&&pools.down==0))){
            rediscovered=clock;rediscoveredAt=tick;priorFrame=sampled.frame;priorReceived=sampled.received;
        }
        sampled=clock;
        if(continuous)Lost(clock.lease,clock.generation,tick,{0,pools.primary,cached,previous,pools,
            std::numeric_limits<float>::quiet_NaN(),"frame readback","write not observed"});
        previous=pools;
    }
    void Placement(Id lease,Id generation,Id order,Id frame,Id sequence,const char* reason){
        if(zero.tick&&!zero.exit&&zero.clock.lease==lease&&zero.clock.generation==generation&&order>zero.order&&frame>=zero.clock.frame){
            zero.nextFrame=frame;zero.nextSequence=sequence;zero.exit=reason;
        }
    }
    void Visibility(bool before,bool after,Id tick,Id caller,const char* method,bool terminal){
        if(before&&!after&&current.lease&&hidden.clock.lease!=current.lease)
        {
            hidden={current,tick,caller,method,terminal};
            if(!current.Fresh(tick)){hidden.clock.live=false;hidden.clock.sequence=0;}
        }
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
               <<",\"ownerReceived\":"<<c.received<<",\"lastKnownSequence\":"<<c.lastSequence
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
        out<<",\"zeroAfterGap\":";
        if(!copy.rediscoveredAt)out<<"null";
        else{
            out<<'{';clock(copy.rediscovered);
            out<<",\"tick\":"<<copy.rediscoveredAt<<",\"priorFrame\":"<<copy.priorFrame
               <<",\"priorOwnerReceived\":"<<copy.priorReceived<<",\"transitionKnown\":false}";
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
    Id lease{},generation{},order{};
    void Decided(){if(!order)order=++eventOrder;}
    ~Placement(){
        if(!lease)return;
        Decided();
        journal.Update([&](Evidence& e){e.Placement(lease,generation,order,frame,sequence,reason);});
    }
    void Begin(Id binding,Id gen){
        lease=binding;generation=gen;
        journal.Update([&](Evidence& e){e.Begin(frame,lease,generation);});
    }
    void Owner(Clock clock,Id tick,Pools pools,Id cached){
        if(!lease||clock.generation!=generation)return;
        clock.lease=lease;sequence=clock.sequence;
        journal.Update([&](Evidence& e){e.Sample(clock,tick,pools,cached);});
    }
};
}
