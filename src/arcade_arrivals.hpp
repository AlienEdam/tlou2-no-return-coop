#pragma once
#include "theater_arrivals.hpp"
#include "local_observation_time.hpp"

namespace standalone::arcade {
using boss_infected::Id;
using boss_infected::ScriptId;
using encounter_start::Sid;
using theater::Room;
using theater::Witness;
constexpr Id Select=Sid("nr-arcade-select"),Gate=Sid("nr-arcade-gate"),Begin=Sid("nr-arcade-begin"),
             Before=Sid("nr-arcade-before"),Append=Sid("nr-arcade-append");
inline std::atomic<bool> installed{};
enum Branch : unsigned {Unknown,Locked,Unlocked};
// Only the script reply carries this flag. Begin requires an unflagged choice.
constexpr unsigned LocalOnly=4,PendingList=3;
constexpr Id ScheduleWaitMs=2500,WorkerGraceMs=5000;
enum class Choice {Pending,HostSave,SignedHost,GuestSave,GuestSaveStalled};
inline const char* ChosenBy(Choice choice){
    switch(choice){
    case Choice::HostSave:return "host-save";
    case Choice::SignedHost:return "signed-host";
    case Choice::GuestSave:return "guest-save-timeout";
    case Choice::GuestSaveStalled:return "guest-save-stalled";
    default:return "pending";
    }
}
enum Action : unsigned {Stock,Track,Wait,Skip};
constexpr unsigned Max=6;
struct Member {
    Id source{};
    unsigned wave{},index{},occurrence{};
    Id id{}; // Zero records a refusal, never a guest binding.
    bool operator==(const Member&)const=default;
};
constexpr unsigned Source(Id id){
    for(unsigned i=1;i<std::size(boss_rooms::arcade);++i)if(boss_rooms::arcade[i].source==id)return i;
    return 0;
}
constexpr unsigned Width(Branch branch,unsigned wave){
    return !branch||wave>2?0:branch==Locked&&!wave?1:2;
}
constexpr Id Expected(Branch branch,unsigned wave,unsigned index){
    if(index>=Width(branch,wave))return 0;
    constexpr unsigned roles[3][2]{{1,2},{3,4},{1,5}};
    const auto i=wave==1&&index&&branch==Locked?2:roles[wave][index];
    const auto& role=boss_rooms::arcade[i];
    return role.phases&(boss_rooms::First<<wave)?role.source:0;
}
struct Plan {
    Branch branch{};
    std::array<Member,Max> rows{};
    unsigned count{};
    const Member* Find(unsigned wave,unsigned index)const{
        for(unsigned i=0;i<count;++i)if(rows[i].wave==wave&&rows[i].index==index)return &rows[i];
        return nullptr;
    }
    Member Next()const{
        if(!branch||count>=Max)return {};
        unsigned wave{},index=count;
        while(wave<3&&index>=Width(branch,wave)){index-=Width(branch,wave);++wave;}
        const Id source=Expected(branch,wave,index);
        if(!source)return {};
        unsigned occurrence{};
        for(unsigned i=0;i<count;++i)if(rows[i].source==source&&rows[i].id)++occurrence;
        return {source,wave,index,occurrence,ScriptId(source,static_cast<std::uint16_t>(occurrence))};
    }
    bool Push(Member row){
        auto next=Next();
        if(!next.source)return false;
        if(!row.id)next.id=0;
        else for(unsigned i=0;i<count;++i)if(rows[i].source==row.source&&!rows[i].id)return false;
        if(row!=next)return false;
        rows[count++]=row;return true;
    }
};
// An empty signed advertisement negotiates support. Only the host can
// publish a branch and the ordered results of the original script calls.
struct Epoch {
    Id scope{},attempt{};
    bool operator==(const Epoch&)const=default;
    explicit operator bool()const{return scope&&attempt;}
};
struct Update {
    Room room{};
    Id serial{};
    bool host{},fallback{};
    Plan plan{};
    Epoch sender{},receiver{};
};
constexpr unsigned Header=96,Stride=20,Mac=32;
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&!std::memcmp(b.data(),"ARC1",4);}
template<class Signer> std::vector<std::uint8_t> Encode(const Signer& signer,const Update& u){
    std::vector<std::uint8_t> b{'A','R','C','1'};
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));};
    put(u.host,1);put(u.plan.branch,1);put(u.plan.count,1);put(u.fallback,1);
    for(Id v:{u.room.host,u.room.guest,u.room.run,u.room.encounter,boss_rooms::Arcade,boss_rooms::Reinforcements,u.serial,
              u.sender.scope,u.sender.attempt,u.receiver.scope,u.receiver.attempt})put(v,8);
    for(unsigned i=0;i<u.plan.count;++i){
        const auto& r=u.plan.rows[i];
        put(r.source,8);put(r.id,8);put(r.wave,1);put(r.index,1);put(r.occurrence,2);
    }
    const auto mac=signer.ExtensionMac(b);b.insert(b.end(),mac.begin(),mac.end());return b;
}
template<class Signer> bool Decode(const Signer& signer,std::span<const std::uint8_t> b,Update& result){
    if(!Marker(b)||b.size()<Header+Mac||b[4]>1||b[5]>Unlocked||b[6]>Max||b[7]>1||
       (!b[4]&&(b[5]||b[6]||b[7]))||b.size()!=Header+Stride*b[6]+Mac)return false;
    const auto mac=signer.ExtensionMac(b.first(b.size()-Mac));unsigned diff{};
    for(unsigned i=0;i<Mac;++i)diff|=mac[i]^b[b.size()-Mac+i];
    if(diff)return false;
    unsigned at=8;
    auto word=[&]{Id v{};for(unsigned i=0;i<8;++i)v|=Id{b[at++]}<<(i*8);return v;};
    Update u{};u.room={word(),word(),word(),word()};u.host=b[4]!=0;u.fallback=b[7]!=0;
    if(!u.room||word()!=boss_rooms::Arcade||word()!=boss_rooms::Reinforcements||!(u.serial=word()))return false;
    u.sender={word(),word()};u.receiver={word(),word()};
    if(!u.sender||(!u.receiver&&(u.receiver.scope||u.receiver.attempt||b[5]||b[6]||b[7])))return false;
    u.plan.branch=Branch(b[5]);
    for(unsigned i=0;i<b[6];++i){
        Member m{};m.source=word();m.id=word();m.wave=b[at++];m.index=b[at++];
        m.occurrence=b[at]+256u*b[at+1];at+=2;
        if(!u.plan.Push(m))return false;
    }
    result=u;return true;
}
struct State {
    Room room{};
    Id scope{},attempt{},until{},lastSent{},serial{},seen{},peerAt{},waiting{};
    bool host{},closed{},fallback{};
    Epoch peerEpoch{};
    Plan plan{},local{};
    // The wire prefix and the schedule actually running here can differ.
    Branch schedule{};
    Choice chosenBy{};
    Id firstTrigger{},processedThrough{};
    Member armed{};
    std::array<const char*,Max> refused{};
    const char* reason{""};
    void Commit(Branch branch,Choice why){
        if(!schedule&&branch){schedule=branch;chosenBy=why;}
    }
    bool Active(Id now)const{return room&&scope&&attempt&&!closed&&now&&now<until;}
    bool Ready(Id now)const{
        return Active(now)&&!fallback&&peerAt&&(!schedule||schedule==plan.branch)&&LocalObservationAge(now,peerAt)<1800;
    }
    bool Receive(const Update& u,Id now){return Receive(u,now,now);}
    // Keep the current lease and pairing checks on the network pass clock.
    // Only the first choice depends on when this datagram left the socket.
    bool Receive(const Update& u,Id now,Id readAt){
        if(!Active(now)||u.room!=room||u.host==host||u.serial<=seen)return false;
        // Local attempt numbers need not agree. A beacon advertises only
        // the sender's scope. No decisions are usable until our own scope
        // and attempt have made a signed round trip.
        if(!u.sender)return false;
        if(!u.receiver){if(!peerAt)peerEpoch=u.sender;return false;}
        if(u.receiver!=Epoch{scope,attempt}||(peerAt&&peerEpoch!=u.sender))return false;
        if(!host){
            if((plan.branch&&plan.branch!=u.plan.branch)||u.plan.count<plan.count)return false;
            for(unsigned i=0;i<plan.count;++i)if(plan.rows[i]!=u.plan.rows[i])return false;
            plan=u.plan;
            // Use the receipt clock. A VM frame may span the deadline, and
            // a repeat of an on-time decision must not move its arrival time.
            if(!firstTrigger||LocalObservationAge(readAt,firstTrigger)<=ScheduleWaitMs)
                Commit(plan.branch,Choice::SignedHost);
            if(schedule&&plan.branch&&schedule!=plan.branch)Stop("different schedules");
            if(u.fallback)Stop("host using stock");
        }
        peerEpoch=u.sender;peerAt=now;seen=u.serial;return true;
    }
    void Stop(const char* why){
        if(!fallback)reason=why;
        fallback=true;armed={};waiting=0;
    }
    void Refuse(Id source,const char* why){
        const unsigned i=Source(source);
        if(i&&!refused[i])refused[i]=why;
    }
    Branch Choose(bool unlocked,Id now){
        if(host&&Active(now)){
            const auto selected=unlocked?Unlocked:Locked;
            Commit(selected,Choice::HostSave);
            plan.branch=schedule;
            if(schedule!=selected)Stop("host branch changed");
        }
        return closed?Unknown:schedule;
    }
    // With an agreed schedule the guest follows the first host result.
    // A beacon or an empty echo cannot hold the local trigger indefinitely.
    bool Trigger(unsigned wave,bool stock,Id now)const{
        return host||!Ready(now)||!plan.branch||wave>2?stock:plan.Find(wave,0)!=nullptr;
    }
    bool GateWave(unsigned wave,bool stock,bool current,Id now){
        const bool go=current?Trigger(wave,stock,now):stock;
        if(go&&!host&&!closed&&!wave&&!firstTrigger)firstTrigger=now;
        return go;
    }
    bool SameAttempt(const boss_infected::Room& here)const{
        return room&&attempt&&attempt==here.attempt&&host==here.hosting&&
               here.node==boss_rooms::Boss&&here.sub==boss_rooms::Arcade&&
               room==Room{here.host,here.guest,here.run,here.encounter};
    }
    bool Matches(const boss_infected::Room& here)const{
        return SameAttempt(here)&&here.scope&&scope==here.scope;
    }
    // Resolve the array and the guest's first deadline using only the fight.
    // A connection can be halfway through publishing a new scope here.
    Id ListForAttempt(const boss_infected::Room& here,bool unlocked,Id now,bool first){
        if(!SameAttempt(here)||closed)return Unknown;
        if(schedule||!first)return schedule;
        if(host){
            Commit(unlocked?Unlocked:Locked,Choice::HostSave);
            plan.branch=schedule;
        }else{
            if(!firstTrigger)firstTrigger=now;
            const auto elapsed=LocalObservationAge(now,firstTrigger);
            if(elapsed<ScheduleWaitMs)return PendingList;
            // Receive commits under this same lock. Let every read through
            // the inclusive deadline finish before choosing the local list.
            const bool stalled=LocalObservationAge(processedThrough,firstTrigger)<ScheduleWaitMs;
            if(stalled&&elapsed<ScheduleWaitMs+WorkerGraceMs)return PendingList;
            Commit(unlocked?Unlocked:Locked,stalled?Choice::GuestSaveStalled:Choice::GuestSave);
            if(stalled)Stop("network worker stalled");
            if(plan.branch&&schedule!=plan.branch)Stop("different schedules");
        }
        return schedule;
    }
    Id ListReply(Id list,const boss_infected::Room& proof,bool current,bool unlocked,Id now){
        if(list==PendingList)return list;
        if(!current||!Matches(proof)||closed)return list?(LocalOnly|list):0;
        // A host threshold may establish the schedule before the first list.
        // A signed choice may also have arrived during the room checks.
        if(host)Choose(unlocked,now);
        if(!list)list=schedule;
        if(!list)return Unknown;
        return schedule==list&&Ready(now)?list:(LocalOnly|list);
    }
    Id SelectList(const boss_infected::Room& here,bool current,bool unlocked,Id now,bool first=false){
        return ListReply(ListForAttempt(here,unlocked,now,first),here,current,unlocked,now);
    }
    Id BeginWave(const boss_infected::Room& here,bool current,Id wave,Id mode,Id selected,Id now){
        if(!SameAttempt(here)||closed)return 0;
        // A host can already have started its first local wave in the gap
        // before Link retires the old scope. Keep that fallback on recovery.
        if(!Matches(here)){
            if(host&&!wave&&mode==4&&schedule&&!local.branch&&
               (selected==schedule||selected==(LocalOnly|schedule)))Stop("host started during connection change");
            return 0;
        }
        // An unpaired guest start cannot supply a successful occurrence.
        // Keep its places refused so a later matching host can prove other
        // sources, but can never bind a repeat to the wrong life.
        if(chosenBy==Choice::GuestSave&&!fallback&&mode==4&&wave<=2&&
           (!current||!Ready(now)||selected==(LocalOnly|schedule))){
            local.branch=schedule;
            for(auto m=local.Next();m.source&&m.wave==wave;m=local.Next())
                Complete(m,"wave ran locally");
            return 0;
        }
        if(!current){
            // A zero token bypasses both member callbacks. Keep the stop
            // across a temporary Link() gap so the next host update carries it.
            if(host&&wave<=2)Stop("host started without current room");
            return 0;
        }
        if(mode!=4||wave>2){Stop("invalid mode or branch");return 0;}
        // The script carries the exact Select reply used to choose its array.
        // A later receipt cannot promote a stock or conflicting list to tracked.
        if(wave<2&&(!selected||selected!=plan.branch)){Stop("unconfirmed list");return 0;}
        return Start(unsigned(wave),now);
    }
    Id Start(unsigned wave,Id now){
        if(!Ready(now)||!schedule||wave>2){Stop("missing branch or agreement");return 0;}
        if(!local.branch)local.branch=plan.branch;
        if(local.branch!=plan.branch){Stop("different branch");return 0;}
        return scope;
    }
    // Only consume successful ordinals. A failed source stays local for
    // the rest of this encounter, even if a later return reuses its ID.
    void Complete(Member member,const char* failure){
        if(failure){Refuse(member.source,failure);member.id=0;}
        if(!local.Push(member)){Stop("member order");return;}
        if(host)plan=local;
        armed={};waiting=0;
    }
    Action Prepare(Id token,unsigned wave,unsigned index,Id source,unsigned ordinal,Witness witness,Id now){
        if(!token||token!=scope||!local.branch||fallback)return Stock;
        if(local.Find(wave,index))return Skip;
        const auto m=local.Next();
        if(!m.source||m.wave!=wave||m.index!=index||m.source!=source||armed.source){
            Refuse(m.source,"unexpected member");Refuse(source,"unexpected member");Stop("unexpected member");return Stock;
        }
        auto reject=[&](const char* why){Complete(m,why);return Stock;};
        if(!Ready(now))return reject("lost agreement");
        if(const auto* why=refused[Source(source)])return reject(why);
        if(ordinal!=m.occurrence)return reject("local occurrence");
        if(!host){
            const auto* peer=plan.Find(wave,index);
            if(peer&&*peer!=m)return reject("host return refused");
            if(witness==Witness::Terminal)return reject("host life differs or ended");
            if(!peer||witness!=Witness::Live){
                if(!waiting)waiting=now;
                if(now>=waiting&&now-waiting<2500)return Wait;
                return reject("missing host result or live witness");
            }
        }
        armed=m;waiting=0;return Track;
    }
    template<class Register> bool Finish(Id token,Member m,Id returned,bool appended,Id now,Register enroll){
        if(!token||token!=scope||!m.source||armed!=m)return false;
        const char* failure=!Ready(now)?"lost agreement":returned!=m.id?"wrong or missing return":
            !appended?"list append failed":enroll(m);
        Complete(m,failure);
        return !failure&&!fallback;
    }
};
class Channel {
    mutable std::mutex lock_;
    State state_{};
public:
    template<class F> auto With(F f){std::lock_guard guard(lock_);return f(state_);}
    void ProcessedThrough(Id tick){
        std::lock_guard guard(lock_);
        if(tick>state_.processedThrough)state_.processedThrough=tick;
    }
    void Link(Room room={},Id scope=0,Id attempt=0,bool host=false,Id until=0,bool closed=false){
        std::lock_guard guard(lock_);auto& s=state_;
        if(!room||!scope||!attempt){s.until=0;return;}
        if(s.room!=room||s.attempt!=attempt||s.host!=host){
            // Socket progress belongs to the worker, not to either player.
            const auto through=s.processedThrough;
            s={};s.processedThrough=through;
            s.room=room;s.scope=scope;s.attempt=attempt;s.host=host;
        }else if(s.scope!=scope){
            // A reconnect changes the receipt scope, not the fight. Discard
            // every old receipt, reservation and result. Never restart a
            // partially executed list under a new pairing token.
            State next{};
            next.room=room;next.scope=scope;next.attempt=attempt;next.host=host;
            next.closed=s.closed;next.firstTrigger=s.firstTrigger;next.processedThrough=s.processedThrough;
            next.Commit(s.schedule,s.chosenBy);
            if(host)next.plan.branch=next.schedule;
            if(s.fallback||s.local.branch)next.Stop(s.fallback?s.reason:"connection changed during schedule");
            s=next;
        }
        s.closed|=closed;s.until=until;
    }
    template<class Signer,class Send> void SendDue(const Signer& signer,Id now,Send send){
        Update u{};
        {
            std::lock_guard guard(lock_);auto& s=state_;
            if(!s.Active(now)||(s.lastSent&&now-s.lastSent<100))return;
            s.lastSent=now;u={s.room,++s.serial,s.host,s.host&&s.peerAt&&s.fallback,
                s.host&&s.peerAt?s.plan:Plan{},{s.scope,s.attempt},s.peerEpoch};
        }
        send(Encode(signer,u));
    }
    template<class Signer> bool Receive(const Signer& signer,std::span<const std::uint8_t> bytes,Id now){
        return Receive(signer,bytes,now,now,With([](const State& s){return s.scope;}));
    }
    template<class Signer> bool Receive(const Signer& signer,std::span<const std::uint8_t> bytes,Id now,Id readAt,Id connection){
        if(!Marker(bytes))return false;
        Update u{};
        if(Decode(signer,bytes,u))With([&](State& s){
            if(s.scope==connection)s.Receive(u,now,readAt);
        });
        return true;
    }
    void Json(std::ostream& out)const{
        State s;{std::lock_guard guard(lock_);s=state_;}
        const auto census=boss_infected::census.Copy();
        out<<",\"arcadeArrivals\":{\"sub\":"<<boss_rooms::Arcade<<",\"scope\":"<<s.scope
           <<",\"run\":"<<s.room.run<<",\"encounter\":"<<s.room.encounter<<",\"attempt\":"<<s.attempt
           <<",\"branch\":"<<s.plan.branch<<",\"schedule\":"<<s.schedule
           <<",\"scheduleSource\":\""<<ChosenBy(s.chosenBy)<<"\",\"peerTick\":"<<s.peerAt<<",\"refused\":\""<<s.reason<<"\",\"rows\":[";
        for(unsigned i=0;i<s.local.count;++i){
            const auto& m=s.local.rows[i];
            bool paired=false;
            if(m.id&&census.room.scope==s.scope&&census.room.sub==boss_rooms::Arcade&&
               census.room.attempt==s.attempt)for(unsigned j=0;j<census.count;++j){
                const auto& r=census.rows[j];
                if(r.spawner==m.source&&r.occurrence==m.occurrence&&r.body.id==m.id&&r.peer==m.id&&r.paired)paired=true;
            }
            if(i)out<<',';
            out<<"{\"wave\":"<<m.wave<<",\"index\":"<<m.index<<",\"role\":\""<<boss_rooms::arcade[Source(m.source)].name
               <<"\",\"source\":"<<m.source<<",\"occurrence\":"<<m.occurrence<<",\"id\":"<<m.id
               <<",\"paired\":"<<paired<<",\"refused\":\""<<(m.id?"":s.refused[Source(m.source)])<<"\"}";
        }
        out<<"],\"quarantine\":[";
        bool comma=false;
        for(unsigned i=1;i<Max;++i)if(s.refused[i]){
            if(comma)out<<',';
            comma=true;
            out<<"{\"source\":"<<boss_rooms::arcade[i].source<<",\"reason\":\""<<s.refused[i]<<"\"}";
        }
        out<<"]}";
    }
};
inline Channel arrivals;
}
