#pragma once
#include "lib/run-join/encounter-start/pins.hpp"
#include "lib/enemy/types.hpp"
#include "lib/enemy/pose_wire.hpp"
#include "perception_native.hpp"
#include "exposure_cue.hpp"
#include "awareness_state.hpp"
#include "enemy_stun.hpp"
#include <deque>
#include <mutex>
#include <string>
#include <sstream>
#include <utility>

namespace standalone::r15_awareness {
using Id=std::uint64_t;
inline constexpr std::array<encounter_start_pin::Target,22> Pins{{
    {"npc-is-aware-of?",0x63eb30,40,0xf1ef71147d9ff1b8ULL},
    {"npc-in-combat?",0x63dfe0,40,0x951ef7eb33032bcfULL},
    {"npc-make-aware-of",0x641130,40,0x94b1b5289d006c74ULL},
    r17_perception::CanSee,r17_perception::Prefer,r17_perception::ClearPreference,r17_perception::InFinisher,
    r17_perception::UnsyncedAttack,r17_perception::JointLocator,r17_perception::LocatorPosition,r17_perception::RayKick,
    r17_perception::RayEmpty,r17_perception::RayObject,r17_perception::ImpactJoint,
    r17_perception::ProcessPins[0],r17_perception::ProcessPins[1],r17_perception::ProcessPins[2],
    r17_perception::ProcessPins[3],r17_perception::ProcessPins[4],
    exposure_cue::Play,exposure_cue::Register,exposure_cue::Natural
}};
using Target=r20_awareness::Target;
inline Target Paired(const nr_enemy::View& v,const nr_enemy::Link& link){
    if(!v.key||v.key.run!=link.run||v.key.encounter!=link.encounter||!v.paired||!v.alive||!v.peerAlive||v.killed||v.friendly)return {};
    return {v.key.spawner,link.host?v.key.id:v.peerId,link.host?v.peerId:v.key.id,v.key.occurrence};
}

inline constexpr Id LifetimeMs=2000, RetryMs=75;
struct Timed {Target target{};Id at{};};
struct Batch {
    Id serial{};
    unsigned count{};
    std::array<Timed,8> members{};
};
class Channel {
    std::mutex mutex_;
    Id scope_{},next_{},received_{},ack_{},sentAt_{};
    std::deque<Timed> outgoing_,incoming_;
    Batch flight_{};
    static bool Expired(Id at,Id now){return LocalObservationAge(now,at)>=LifetimeMs;}
    static void Expire(std::deque<Timed>& q,Id now){
        std::erase_if(q,[&](const Timed& t){return Expired(t.at,now);});
    }
    bool Select(Id scope){
        if(!scope||scope<scope_)return false;
        if(scope!=scope_){
            scope_=scope;received_=ack_=sentAt_=0;flight_={};
            outgoing_.clear();incoming_.clear();
        }
        return true;
    }
public:
    r20_awareness::Authority authority;
    static bool Marker(std::span<const std::uint8_t> bytes){
        return r20_awareness::Authority::Marker(bytes)||(bytes.size()>=4&&std::memcmp(bytes.data(),"NRA5",4)==0);
    }
    bool Publish(Id scope,Id now,const Target& t){
        if(!t)return false;
        std::lock_guard guard(mutex_);
        if(!Select(scope))return false;
        Expire(outgoing_,now);
        if(std::any_of(outgoing_.begin(),outgoing_.end(),[&](const Timed& q){return q.target==t;}))return true;
        for(unsigned i=0;i<flight_.count;++i)if(flight_.members[i].target==t&&!Expired(flight_.members[i].at,now))return true;
        if(outgoing_.size()>=128)return false;
        outgoing_.push_back({t,now});return true;
    }
    bool Take(Id scope,Id now,const Target& t){
        std::lock_guard guard(mutex_);
        if(!Select(scope))return false;
        Expire(incoming_,now);
        const auto it=std::find_if(incoming_.begin(),incoming_.end(),[&](const Timed& q){return q.target==t;});
        if(it==incoming_.end())return false;
        incoming_.erase(it);return true;
    }
    template<class Sign,class Tx>
    void Send(const nr_enemy::Link& link,Id scope,Id now,Sign& sign,Tx& tx){
        if(!link.Fresh(now))return;
        authority.Send(link,scope,now,sign,tx);
        Batch send{};Id receipt{};
        {
            std::lock_guard guard(mutex_);
            if(!Select(scope))return;
            receipt=std::exchange(ack_,0);Expire(outgoing_,now);
            if(flight_.count&&Expired(flight_.members[0].at,now)){flight_={};sentAt_=0;}
            if(!flight_.count&&!outgoing_.empty()){
                flight_.serial=++next_;
                while(flight_.count<flight_.members.size()&&!outgoing_.empty()){
                    flight_.members[flight_.count++]=outgoing_.front();outgoing_.pop_front();
                }
            }
            if(flight_.count&&(!sentAt_||now<sentAt_||now-sentAt_>=RetryMs)){send=flight_;sentAt_=now;}
        }
        auto emit=[&](const Batch& batch){
            nr_enemy::pose::Out w;w.bytes.reserve(72+batch.count*28);
            w.Put(0x3541524e,4);w.Put(1,1);w.Put(link.host,1);w.Put(batch.count,1);w.Put(0,1);
            w.Put(link.hostBoot,8);w.Put(link.joinBoot,8);w.Put(link.run,4);w.Put(link.encounter,4);w.Put(batch.serial,8);
            for(unsigned i=0;i<batch.count;++i){
                const auto& member=batch.members[i];const auto& t=member.target;
                w.Put(t.spawner,8);w.Put(t.ordinal,2);w.Put(t.hostId,8);w.Put(t.guestId,8);w.Put(LocalObservationAge(now,member.at),2);
            }
            const auto mac=sign(std::span<const std::uint8_t>(w.bytes));w.bytes.insert(w.bytes.end(),mac.begin(),mac.end());
            tx(std::span<const std::uint8_t>(w.bytes));
        };
        if(receipt){Batch ack;ack.serial=receipt;emit(ack);}
        if(send.count)emit(send);
    }
    template<class Verify>
    bool Receive(std::span<const std::uint8_t> bytes,const nr_enemy::Link& link,Id scope,Id now,Verify& verify){
        if(r20_awareness::Authority::Marker(bytes))return authority.Receive(bytes,link,scope,now,verify);
        if(!Marker(bytes))return false;
        constexpr std::size_t emptySize=72,recordSize=28;
        if(!link.Fresh(now)||bytes.size()<emptySize||bytes.size()>emptySize+8*recordSize)return true;
        const auto payload=bytes.first(bytes.size()-32);
        if(!verify(payload,bytes.last(32)))return true;
        nr_enemy::pose::In r{payload};r.Get(4);
        if(r.Get(1)!=1||r.Get(1)!=static_cast<unsigned>(!link.host))return true;
        Batch batch;batch.count=static_cast<unsigned>(r.Get(1));
        if(batch.count>8||bytes.size()!=emptySize+recordSize*batch.count||r.Get(1)||
           r.Get(8)!=link.hostBoot||r.Get(8)!=link.joinBoot||r.Get(4)!=link.run||r.Get(4)!=link.encounter)return true;
        batch.serial=r.Get(8);if(!batch.serial)return true;
        for(unsigned i=0;i<batch.count;++i){
            auto& m=batch.members[i];auto& t=m.target;
            t.spawner=r.Get(8);t.ordinal=static_cast<std::uint16_t>(r.Get(2));t.hostId=r.Get(8);t.guestId=r.Get(8);
            const Id age=r.Get(2);
            if(!t||age>=LifetimeMs||age>now)return true;
            m.at=now-age;
            for(unsigned j=0;j<i;++j)if(batch.members[j].target==t)return true;
        }
        if(!r.ok||r.at!=payload.size())return true;
        std::lock_guard guard(mutex_);
        if(!Select(scope))return true;
        if(!batch.count){
            if(flight_.serial==batch.serial){flight_={};sentAt_=0;}
            return true;
        }
        if(batch.serial==received_){ack_=batch.serial;return true;}
        if(batch.serial<received_)return true;
        Expire(incoming_,now);
        unsigned missing{};
        const auto queued=[&](const Target& t){
            return std::any_of(incoming_.begin(),incoming_.end(),[&](const Timed& q){return q.target==t;});
        };
        for(unsigned i=0;i<batch.count;++i)if(!queued(batch.members[i].target))++missing;
        if(incoming_.size()+missing>128)return true;
        for(unsigned i=0;i<batch.count;++i)if(!queued(batch.members[i].target))incoming_.push_back(batch.members[i]);
        received_=ack_=batch.serial;return true;
    }
};
inline Channel channel;

template<class Actor>
inline bool SeatOwns(std::uintptr_t body,std::uintptr_t resolved,const Actor& owner){
    // The seat-table slot can be an alias of the actor's canonical handle.
    return body&&body==resolved&&owner.Matches(body);
}
struct Observation {unsigned mask{};bool combat{},valid{};};
template<class Game>
inline Observation ReadAwareness(Game& game,Id enemy,const std::array<Id,2>& players){
    Observation r;
    for(unsigned seat=0;seat<2;++seat){
        const Id args[]{enemy,players[seat]};
        if(game.Call(Pins[0],2,args))r.mask|=1u<<seat;
        if(game.Faulted())return {};
    }
    // Combat can postpone rearming a quiet episode. It cannot originate exposure.
    if(!r.mask){r.combat=game.Call(Pins[1],1,&enemy)!=0;if(game.Faulted())return {};}
    r.valid=true;return r;
}
template<class Game>
inline bool MakeAware(Game& game,Id enemy,Id player){
    const Id args[]{enemy,player,3};
    game.Call(Pins[2],3,args);
    return !game.Faulted();
}
struct Decision {bool publish{},confirmed{};unsigned alert{};};
class Episode {
    bool active_{},complete_{},bothLast_{},remote_{},announced_{};
    Id started_{},quietSince_{};
    std::array<Id,2> last_{};
    std::array<unsigned,2> tries_{};
public:
    Decision Observe(Id now,unsigned aware,bool combat,bool peer){
        Decision result;
        if(aware>3)return result;
        if(active_&&!aware&&!combat&&!peer){
            if(!quietSince_)quietSince_=now;
            if(now>=quietSince_&&now-quietSince_>=800){*this={};return result;}
        }else quietSince_=0;
        if(!active_){
            if(!peer&&!aware)return result;
            active_=true;remote_=peer;started_=now;
        }else if(peer){remote_=true;}
        result.publish=!remote_&&!announced_&&aware!=0;
        if(aware==3){
            result.confirmed=!complete_;complete_=bothLast_=true;
            return result;
        }
        // A confirmed enemy can independently lose just one player. Repair that transition
        // within the original per-player attempt budget. When both hide, let native AI settle.
        if(bothLast_&&aware){started_=now;bothLast_=false;}
        if(!aware&&(complete_||(!remote_&&!combat)))return result;
        if(now<started_||now-started_>=1200)return result;
        for(unsigned seat=0;seat<2;++seat){
            if((aware&(1u<<seat))||tries_[seat]>=3)continue;
            if(tries_[seat]&&now>=last_[seat]&&now-last_[seat]<240)continue;
            result.alert|=1u<<seat;
        }
        return result;
    }
    void Published(){announced_=true;}
    void Attempt(unsigned seat,Id now){if(seat<2){last_[seat]=now;++tries_[seat];}}
};
inline std::atomic<Id> samples{},published{},accepted{},writes{},confirmed{},refused{},faults{};
struct SightNote {
    Target subject{};Id hostBoot{},guestBoot{},source{};std::uint32_t run{},encounter{};
    enemy_awareness::Sight owner{},before{},after{};unsigned raises{},calms{};bool host{};
    unsigned localPatientMask{};
    bool operator==(const SightNote&)const=default;
};
class SightJournal {
    struct TimedSight{SightNote change{};Id tick{};};
    std::mutex mutex_;std::array<TimedSight,64> rows_{};Id recorded_{};
public:
    void Put(const SightNote& row){std::lock_guard guard(mutex_);rows_[recorded_++%rows_.size()]={row,GetTickCount64()};}
    std::string Json(){
        decltype(rows_) rows{};Id end{};
        {std::lock_guard guard(mutex_);end=recorded_;rows=rows_;}
        std::ostringstream out;out<<"{\"total\":"<<end<<",\"history\":[";
        const Id first=end>(rows.size())?end-rows.size():0;
        const auto sight=[&](const enemy_awareness::Sight& s){
            out<<'['<<unsigned(s.player[0])<<','<<unsigned(s.player[1])<<','<<unsigned(s.target)<<']';
        };
        for(Id i=first;i<end;++i){
            const auto& sample=rows[i%rows.size()];const auto& r=sample.change;if(i!=first)out<<',';
            out<<"{\"tick\":"<<sample.tick<<",\"localPatientMask\":"<<r.localPatientMask<<",\"hostBoot\":"<<r.hostBoot<<",\"guestBoot\":"<<r.guestBoot<<",\"run\":"<<r.run<<",\"encounter\":"<<r.encounter
               <<",\"spawner\":"<<r.subject.spawner<<",\"occurrence\":"<<r.subject.ordinal<<",\"hostId\":"<<r.subject.hostId
               <<",\"guestId\":"<<r.subject.guestId<<",\"sourceRevision\":"<<r.source<<",\"host\":"<<(r.host?"true":"false")<<",\"owner\":";
            sight(r.owner);out<<",\"before\":";sight(r.before);out<<",\"after\":";sight(r.after);
            out<<",\"raisedMask\":"<<r.raises<<",\"calmedMask\":"<<r.calms<<'}';
        }
        return out.str()+"]}";
    }
};
inline SightJournal sightHistory;
inline void NoteSight(SightNote& previous,const nr_enemy::Link& link,const Target& t,Id revision,const enemy_awareness::Sight& owner,
                      const enemy_awareness::Sight& before,const enemy_awareness::Sight& after,unsigned raised,unsigned calmed,unsigned localPatientMask){
    if(!revision)return;
    const SightNote note{t,link.hostBoot,link.joinBoot,revision,link.run,link.encounter,owner,before,after,raised,calmed,link.host,localPatientMask};
    if(note!=previous||raised||calmed){previous=note;sightHistory.Put(note);}
}
inline std::string Status(){
    const auto a=channel.authority.Stats();
    return "{\"samples\":"+std::to_string(samples.load())+",\"published\":"+std::to_string(published.load())+
        ",\"received\":"+std::to_string(accepted.load())+",\"makeAware\":"+std::to_string(writes.load())+
        ",\"bothAware\":"+std::to_string(confirmed.load())+",\"bindingRefused\":"+std::to_string(refused.load())+
        ",\"nativeFaults\":"+std::to_string(faults.load())+",\"engagementRequests\":"+std::to_string(a.requests)+
        ",\"engagementSnapshots\":"+std::to_string(a.snapshots)+",\"engagementPositive\":"+std::to_string(a.positive)+
        ",\"engagementClear\":"+std::to_string(a.clear)+",\"engagementRefused\":"+std::to_string(a.rejected)+
        ",\"playerAwareness\":"+sightHistory.Json()+",\"exposedCue\":"+exposure_cue::tracker.Json()+",\"enemyStuns\":"+enemy_stun::journal.Json()+",\"hostTargeting\":"+r17_perception::Status()+"}";
}
}
