#pragma once
#include "arcade_arrivals.hpp"

// Boss messages negotiate script decisions. Health, hits, life witnesses and
// deaths keep using the authenticated enemy book.
namespace standalone::boss_schedule {
namespace br=boss_rooms;
namespace bi=boss_infected;
using br::Id;
using br::Sid;
using arcade::Epoch;
using theater::Room;
constexpr Id Command=Sid("nr-scripted-boss");
enum Operation : unsigned {Choose,Wave,Result,Phase,Combat,Reserve,SplitComplete,Share,
                           Request,PublishHealth,OfferHealth,TakeHealth,Consume};
constexpr Id Wait=3,AlreadyApplied=0x7fffffff;
enum HealthEvent : unsigned {FightUpdate,LocalEffect,PriorHit};
// Only the host assigns steps. A fresh roster serial can correct the same
// step, including a guest prediction. Link clears both lives on retry.
struct HealthTrack {
    unsigned issued{},phase{},applied{};
    Id book{},generation{},handle{},serial{},offered{},sampleAt{};
    float sourceHp{},callbackHp{};
    bool localEffect{},sampling{};
};
constexpr unsigned Slots=13;
constexpr unsigned waves[]{2,4,7,9,11,13};
constexpr unsigned sources[]{1,2,3,4,3,4,5,6,7,7,8,7,9};
constexpr unsigned occurrence[]{0,0,0,0,1,1,0,0,0,1,0,2,0};
constexpr Id levels[]{Sid("ultra-easy"),Sid("easy"),Sid("normal"),Sid("hard"),Sid("survivor"),Sid("grounded")};
constexpr Id Member(Id sub,unsigned slot){
    if(sub==br::Duo&&slot<3)return br::duo[slot+4].source;
    if(sub!=br::Court||slot>=Slots)return 0;
    const auto source=br::court[sources[slot]].source;
    return slot<2?source:bi::ScriptId(source,static_cast<std::uint16_t>(occurrence[slot]));
}
constexpr unsigned Slot(Id sub,Id id){
    for(unsigned i=0;i<Slots;++i)if(id&&Member(sub,i)==id)return i;
    return Slots;
}
constexpr unsigned Bit(unsigned i){return 1u<<i;}
constexpr unsigned Group(unsigned wave){return wave<5?Bit(waves[wave+1])-Bit(waves[wave]):0;}
constexpr unsigned Choice(Id sub,Id v){
    if(sub==br::Duo)return v<=1?1+unsigned(v):0;
    if(sub==br::Court)for(unsigned i=0;i<6;++i)if(levels[i]==v)return i+1;
    return 0;
}
constexpr Id Value(Id sub,unsigned choice){
    return sub==br::Duo?choice-1:levels[choice-1];
}
struct Plan {
    unsigned choice{},phase{},issued{},success{};
    bool operator==(const Plan&)const=default;
    bool Valid(Id sub)const{
        if(success&~issued)return false;
        if(sub==br::Rat)return !choice&&!issued&&phase<=2;
        if(sub==br::Duo)return choice<=2&&phase<=1&&issued<8&&(!(issued&1)||choice==2)&&(!(issued&6)||phase);
        if(sub!=br::Court||choice>6||phase>2||issued>=Bit(Slots))return false;
        const unsigned opening=choice<=2?0:choice<=4?1:3;
        if((issued&3)&~opening)return false;
        const auto tail=issued>>2;
        return !(tail&(tail+1))&&(!tail||(choice&&(issued&3)==opening));
    }
    bool Extends(const Plan& prev)const{
        return (!prev.choice||prev.choice==choice)&&phase>=prev.phase&&
               (issued&prev.issued)==prev.issued&&(success&prev.issued)==prev.success;
    }
    bool Permits(Id sub,Id id)const{
        if(!bi::ExactRole(sub,id))return false;
        if(id==br::Detached)return phase>=1;
        const auto slot=Slot(sub,id);
        if(slot==Slots)return true;
        if(!(success&Bit(slot)))return false;
        if(sub==br::Court)for(unsigned i=0;i<slot;++i)
            if(sources[i]==sources[slot]&&!(success&Bit(i)))return false;
        return true;
    }
    bool Record(Id sub,unsigned slot,Id source,Id result){
        if(slot>=Slots||!Member(sub,slot)||(issued&Bit(slot)))return false;
        const auto expected=sub==br::Court?br::court[sources[slot]].source:Member(sub,slot);
        if(source!=expected)return false;
        auto next=*this;
        next.issued|=Bit(slot);
        if(result==Member(sub,slot))next.success|=Bit(slot);
        if(!next.Valid(sub))return false;
        *this=next;return true;
    }
};
// A domain-specific signed echo negotiates support, including the two different
// local attempt numbers. Slot numbers imply exact source, occurrence and ID.
struct Update {
    Room room{};
    Id sub{},serial{};
    Epoch sender{},receiver{};
    bool host{},fallback{};
    Plan plan{};
    bool healthPairs{};
};
// Earlier peers understand neither ongoing snapshots nor the inactive
// detached row. Negotiate these semantics before pairing either body.
constexpr unsigned HealthPairs=8;
template<class Signer> std::vector<std::uint8_t> Encode(const Signer& signer,const Update& u){
    std::vector<std::uint8_t> b{'B','S','C','1',std::uint8_t(u.host),std::uint8_t(unsigned(u.fallback)|(u.healthPairs?HealthPairs:0)),
        std::uint8_t(u.plan.choice),std::uint8_t(u.plan.phase)};
    for(Id v:{u.room.host,u.room.guest,u.room.run,u.room.encounter,u.sub,u.serial,u.sender.scope,u.sender.attempt,
              u.receiver.scope,u.receiver.attempt,Id{u.plan.issued},Id{u.plan.success}})
        for(unsigned i=0;i<8;++i)b.push_back(std::uint8_t(v>>(i*8)));
    const auto mac=signer.ExtensionMac(b);b.insert(b.end(),mac.begin(),mac.end());return b;
}
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&!std::memcmp(b.data(),"BSC1",4);}
template<class Signer> bool Decode(const Signer& signer,std::span<const std::uint8_t> b,Update& out){
    if(!Marker(b)||b.size()!=104+arcade::Mac||b[4]>1||(b[5]&~(HealthPairs|1u)))return false;
    const auto mac=signer.ExtensionMac(b.first(104));unsigned diff{};
    for(unsigned i=0;i<arcade::Mac;++i)diff|=mac[i]^b[104+i];
    if(diff)return false;
    unsigned at=8;
    auto read=[&]{Id v{};for(unsigned i=0;i<8;++i)v|=Id{b[at++]}<<(i*8);return v;};
    Update u{};u.room={read(),read(),read(),read()};u.sub=read();u.serial=read();
    u.sender={read(),read()};u.receiver={read(),read()};u.host=b[4]!=0;u.fallback=(b[5]&1)!=0;
    u.healthPairs=(b[5]&HealthPairs)!=0;
    if(u.healthPairs&&u.sub!=br::Rat)return false;
    const auto issued=read(),success=read();
    if(!u.room||!u.serial||!u.sender||issued>=Bit(Slots)||success>=Bit(Slots))return false;
    u.plan={b[6],b[7],unsigned(issued),unsigned(success)};
    if(!u.plan.Valid(u.sub)||(!u.host&&u.plan!=Plan{})||
       (!u.receiver&&(u.receiver!=Epoch{}||u.fallback||u.plan!=Plan{})))return false;
    out=u;return true;
}
struct State {
    Room room{};
    Id sub{},scope{},attempt{},until{},lastSent{},sent{},seen{},peerAt{},first{},through{},lost{};
    Epoch peer{};
    Plan local{},hostPlan{};
    bool host{},closed{},fallback{},combatPending{},healthPairs{};
    unsigned released{},consumed{};
    HealthTrack main{},detached{};
    const char* reason{""};
    bool Same(const bi::Room& r)const{
        return room&&r.node==br::Boss&&r.sub==sub&&r.attempt&&attempt==r.attempt&&host==r.hosting&&
               room==Room{r.host,r.guest,r.run,r.encounter};
    }
    bool Active(Id now)const{return room&&scope&&attempt&&!closed&&now&&now<until;}
    bool Ready(Id now)const{return Active(now)&&!fallback&&peerAt&&LocalObservationAge(now,peerAt)<1800;}
    void Stop(const char* why){if(!fallback)reason=why;fallback=true;}
    void Link(const bi::Room& r,Id expiry,bool closing){
        if(!r.scope||!r.attempt||!bi::ScriptRoom(r.sub)){until=0;return;}
        if(!Same(r)){
            const Id progress=through;
            *this={};through=progress;room={r.host,r.guest,r.run,r.encounter};sub=r.sub;
            host=r.hosting;attempt=r.attempt;
        }else if(scope!=r.scope){
            peer={};peerAt=seen=lastSent=sent=0;healthPairs=false;
            if(local.issued||local.phase)Stop("connection changed during script");
        }
        scope=r.scope;until=expiry;closed|=closing;
    }
    bool Receive(const Update& u,Id now,Id readAt){
        if(!Active(now)||u.sub!=sub||u.room!=room||u.host==host||u.serial<=seen||!u.sender)return false;
        if(!u.receiver){if(!peerAt)peer=u.sender;return false;}
        if(u.receiver!=Epoch{scope,attempt}||(peerAt&&peer!=u.sender))return false;
        if(!host){
            if(!u.plan.Extends(hostPlan))return false;
            hostPlan=u.plan;
            if(!local.choice&&hostPlan.choice&&(!first||LocalObservationAge(readAt,first)<=arcade::ScheduleWaitMs))
                local.choice=hostPlan.choice;
            if(local.choice&&hostPlan.choice&&local.choice!=hostPlan.choice)Stop("different choices");
        }
        if(u.fallback)Stop("peer running locally");
        peer=u.sender;peerAt=now;seen=u.serial;lost=0;healthPairs=u.healthPairs;
        return true;
    }
    bool Expired(Id now,Id start)const{
        const auto elapsed=LocalObservationAge(now,start);
        return elapsed>=arcade::ScheduleWaitMs&&(LocalObservationAge(through,start)>=arcade::ScheduleWaitMs||
            elapsed>=arcade::ScheduleWaitMs+arcade::WorkerGraceMs);
    }
    Id Select(Id raw,Id now){
        const auto choice=Choice(sub,raw);
        if(!choice){Stop("unknown schedule");return raw;}
        if(!local.choice){
            if(!host&&!fallback){
                if(!first)first=now;
                if(!Expired(now,first))return Wait;
                Stop("schedule timeout");
            }
            local.choice=choice;
        }
        return Value(sub,local.choice);
    }
    bool Allows(const bi::Room& r,Id id,Id now)const{
        return Same(r)&&r.scope==scope&&Ready(now)&&local.Permits(sub,id)&&(host||hostPlan.Permits(sub,id));
    }
    // A guest can reach a local trigger first. Wait for evidence of the
    // consumed group, not a prediction from either player's current HP.
    Id Decide(Operation op,Id index,Id stock,Id now,bool spend=true){
        if(op==Choose)return Select(stock,now);
        // The threshold script and the group's wait run on different tracks.
        // Suppress just the late broadcast. Stock still retires that threshold.
        if(sub==br::Court){
            if(op==Consume){
                if(index>=5||index<consumed)return 0;
                consumed=unsigned(index)+1;
                if(consumed>released)released=consumed;
                return 1;
            }
            if(op==Request)return index<5&&index>=released;
            if(op==Wave&&(index>=5||index<released))return 0;
        }
        const bool combat=op==Combat&&sub==br::Duo&&index==1;
        if(combat){
            if(local.phase)return 0;
            combatPending|=stock!=0;
        }
        if(op==Share&&sub==br::Rat){
            if(host&&!stock)local.phase=2;
            // A schedule alone never proves delivery of a health change.
            return stock;
        }
        if(!host&&!Ready(now)&&!fallback){
            if(!lost)lost=now;
            if(!Expired(now,lost))return op==SplitComplete?Wait:0;
            Stop("lost schedule");
        }
        if(combat){
            if((host||fallback)?!combatPending:!hostPlan.phase)return 0;
            combatPending=false;local.phase=1;return 1;
        }
        if(fallback)return stock;
        if(op==Wave&&sub==br::Court&&index<5){
            const auto mask=Group(unsigned(index));
            if(host)return stock;
            if(index!=released||(hostPlan.issued&mask)!=mask)return 0;
            ++released;return 1;
        }
        if(op==Reserve&&sub==br::Duo&&index>=1&&index<=2)
            return host?stock:bool(hostPlan.issued&Bit(unsigned(index)));
        if((op==Phase&&sub==br::Court&&index>=1&&index<=2)||
           (op==SplitComplete&&sub==br::Rat&&index==1)){
            if(local.phase>=index)return op==SplitComplete;
            const bool go=host?stock!=0:hostPlan.phase>=index;
            if(go&&index==local.phase+1){if(spend)local.phase=unsigned(index);return 1;}
            return op==SplitComplete?Wait:0;
        }
        return stock;
    }
    // Recheck under the channel lock, then publish only an accepted claim.
    // The earlier VM query cannot consume permission or lose a retry.
    template<class Claim> bool ClaimCourt(Id index,Id stock,Id now,Claim claim){
        if(sub!=br::Court||index<1||index>2||!Decide(Phase,index,stock,now,false)||!claim())return false;
        if(!fallback)local.phase=unsigned(index);
        return true;
    }
};
class Channel {
    mutable std::mutex lock_;
    State state_{};
public:
    template<class F> auto With(F f){std::lock_guard guard(lock_);return f(state_);}
    void Link(const bi::Room& r={},Id expiry=0,bool closed=false){
        With([&](State& s){s.Link(r,expiry,closed);});
    }
    void ProcessedThrough(Id tick){With([&](State& s){if(tick>s.through)s.through=tick;});}
    template<class Signer,class Send> void SendDue(const Signer& signer,Id now,Send send){
        Update u{};
        {
            std::lock_guard guard(lock_);
            auto& s=state_;
            if(!s.Active(now)||(s.lastSent&&LocalObservationAge(now,s.lastSent)<50))return;
            s.lastSent=now;
            u={s.room,s.sub,++s.sent,{s.scope,s.attempt},s.peer,s.host,s.peerAt&&s.fallback,
               s.host&&s.peerAt?s.local:Plan{},s.sub==br::Rat};
        }
        send(Encode(signer,u));
    }
    template<class Signer> bool Receive(const Signer& signer,std::span<const std::uint8_t> b,Id now,Id readAt,Id scope){
        if(!Marker(b))return false;
        Update u{};
        if(Decode(signer,b,u))With([&](State& s){if(s.scope==scope)s.Receive(u,now,readAt);});
        return true;
    }
    void Json(std::ostream& out)const{
        std::lock_guard guard(lock_);
        const auto& s=state_;
        out<<",\"bossSchedule\":{\"sub\":"<<s.sub<<",\"scope\":"<<s.scope<<",\"attempt\":"<<s.attempt
           <<",\"peerAt\":"<<s.peerAt<<",\"host\":"<<s.host<<",\"choice\":"<<s.local.choice
           <<",\"phase\":"<<s.local.phase<<",\"issued\":"<<s.local.issued<<",\"success\":"<<s.local.success
           <<",\"hostPhase\":"<<(s.host?s.local:s.hostPlan).phase<<",\"hostSuccess\":"<<(s.host?s.local:s.hostPlan).success
           <<",\"released\":"<<s.released<<",\"consumed\":"<<s.consumed<<",\"combatPending\":"<<s.combatPending
           <<",\"mainApplied\":"<<s.main.applied<<",\"detachedApplied\":"<<s.detached.applied
           <<",\"healthPairs\":"<<s.healthPairs<<",\"refused\":\""<<s.reason<<"\"}";
    }
};
inline Channel channel;
// The carry never owns a world root. Both search tracks retain native
// placement until the original combat transition on this machine.
inline std::atomic<bi::Encounter> combatPlace{};
inline bool ScriptPlacement(Id id,bi::Encounter place){
    if(place.node!=br::Boss)return false;
    if(id==br::Carried)return place.sub==br::Rat;
    return place.sub==br::Duo&&bi::ExactRole(place.sub,id)&&(!place.attempt||combatPlace.load()!=place);
}
inline bool ScriptPlacement(Id id){
    if(id!=br::Carried&&!br::Find(br::Duo)->Find(id))return false;
    return ScriptPlacement(id,bi::current.load());
}
}
