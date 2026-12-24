#pragma once
#include "coop_time_inputs.hpp"
#include "nhp_wire.hpp"
#include <atomic>
#include "lib/enemy/pose_wire.hpp"
#include "lib/enemy/types.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"
#include <mutex>

namespace standalone::hunted_prep {
using Id=std::uint64_t;
using nhp_wire::Bytes;
inline constexpr unsigned BodyBytes=nhp_wire::PreparationBody;
inline bool Marker(Bytes b){return nhp_wire::Classify(b)==nhp_wire::Kind::Preparation;}
using Link=nr_enemy::Link;
using coop_time::Inputs;
using encounter_start::Sid;
inline bool enabled=true;
constexpr Id Mode=Sid("t2r-survival"),State=Sid("survival-preparation");
constexpr Id Retry=125,Refresh=1000,Lease=2500,SampleLease=500;
constexpr unsigned Limit=3600000;
enum class Reading { Present, Missing, Left };
struct Room {
    Id host{},guest{},map{};
    std::uint32_t start{},encounter{};
    bool operator==(const Room&)const=default;
    bool Paired()const{return host&&guest&&host!=guest&&start&&encounter;}
    explicit operator bool()const{return Paired()&&map;}
    bool ChangedSession(const Room& other)const{
        const auto changed=[](Id a,Id b){return a&&b&&a!=b;};
        return changed(host,other.host)||changed(guest,other.guest)||
               changed(start,other.start)||changed(encounter,other.encounter);
    }
    bool Matches(const Link& l)const{
        return *this&&host==l.hostBoot&&guest==l.joinBoot&&start==l.run&&encounter==l.encounter;
    }
};
// Loading includes a failed player lookup. Only positive transition evidence
// or a complete, different task can turn a local observation into a cut.
struct Observation {
    bool pairing{},run{},encounter{},left{};
    Id node{};
    std::uint32_t start{};
    Reading Read(const Room& room)const{
        if(left)return Reading::Left;
        const Inputs inputs{.room=pairing&&run&&encounter&&node&&start&&bool(room)};
        if(!inputs.Valid())return Reading::Missing;
        return node==Mode&&start==room.start?Reading::Present:Reading::Left;
    }
};
struct Times {
    unsigned hunt{},allowance{}; // Game milliseconds, never a local wall-clock deadline.
    bool held{},done{};
    bool operator==(const Times&)const=default;
    void Advance(unsigned delta){
        if(done)return;
        if(held){
            const unsigned used=(std::min)(delta,allowance);
            allowance-=used;delta-=used;
            if(!allowance)held=false;
        }
        hunt-= (std::min)(delta,hunt);
        done=!hunt;
    }
};
struct Packet {
    Room room{};
    Id period{},echo{},serial{},revision{},ack{};
    bool host{},open{},request{};
    Times times{};
};
inline auto Encode(const Packet& p){
    nr_enemy::pose::Out o;
    o.Put(0x3150484e,4);o.Put(p.room.host,8);o.Put(p.room.guest,8);o.Put(p.room.map,8);
    o.Put(p.room.start,4);o.Put(p.room.encounter,4);
    for(auto v:{p.period,p.echo,p.serial,p.revision,p.ack})o.Put(v,8);
    o.Put(unsigned(p.host)|(p.open<<1)|(p.request<<2)|(p.times.held<<3)|(p.times.done<<4),1);
    o.Put(p.times.hunt,4);o.Put(p.times.allowance,4);
    return o.bytes;
}
inline bool Decode(Bytes b,Packet& p){
    if(b.size()!=BodyBytes||!nhp_wire::Label(b))return false;
    nr_enemy::pose::In in{b};in.Get(4);
    p.room={in.Get(8),in.Get(8),in.Get(8),std::uint32_t(in.Get(4)),std::uint32_t(in.Get(4))};
    p.period=in.Get(8);p.echo=in.Get(8);p.serial=in.Get(8);p.revision=in.Get(8);p.ack=in.Get(8);
    const auto f=in.Get(1);
    p.host=(f&1)!=0;p.open=(f&2)!=0;p.request=(f&4)!=0;
    p.times={unsigned(in.Get(4)),unsigned(in.Get(4)),(f&8)!=0,(f&16)!=0};
    if(!in.ok||!p.room||!p.period||!p.revision||!p.serial||f>31||(!p.echo&&p.ack))return false;
    if(!p.host)return p.times==Times{};
    return !p.open&&p.times.hunt<=Limit&&p.times.allowance<=Limit&&
        (p.times.done==(p.times.hunt==0))&&(!p.times.held||(!p.times.done&&p.times.allowance));
}
inline Id Age(Id now,Id at){return now>=at?now-at:0;}
inline unsigned Seconds(unsigned ms){return (ms+999)/1000;}
struct View {
    Times times{};
    bool controlled{},publish{},guest{};
    Id period{},revision{};
    bool local{},retryStock{};
};
// Only the host spends either budget or declares completion. It publishes
// both clocks under one revision, retrying the latest full state until ACK.
// The guest applies newer revisions only. One publication drives both the
// manager and HUD. A failed read delays local application, never the host
// decision. Only a verified change of authority/room or an explicit end
// retires an action. Keep terminal state and receipts through the final wait.
class Channel {
    struct Round {
        Room room{};
        bool host{},local{},peer{},needAck{},finished{},ended{};
        Id period{},other{},seq{1},heard{},confirmed{},received{},lastRx{},lastSend{},lastFrame{},applied{};
        Times times{},snapshot{};
        unsigned elapsed{};
        Id clockAt{},decisionAt{};
    } r;
    View release_{};
    unsigned elapsed_{};
    bool sampled_{};
    Id period_{},serial_{};
    mutable std::mutex mutex_;
    bool ready_{},observed_{},connected_{};
    Room route_{};
    bool host_{};
    std::atomic<Id> received_{},applied_{},activeWaves_{};
    std::atomic<bool> awaitingWave_{};
    static bool Recent(Id now,Id at,Id limit){return at&&Age(now,at)<limit;}
    // One exit for either role, even if a new pairing arrives before the
    // script polls again. Retain only this local action's clock and input.
    void Retire(){
        awaitingWave_=false;
        if(r.period&&!r.finished&&!r.ended){
            release_={.times=r.host||!r.heard?r.times:r.snapshot,.guest=!r.host,.period=r.period,
                      .local=r.local};
            elapsed_=r.elapsed;
            sampled_=r.clockAt>=r.decisionAt;
        }
        r={};
    }
    View ResumeLocal(unsigned delta,bool clock){
        if(!release_.period||!clock)return release_;
        auto& t=release_.times;
        if(release_.guest){
            // A guest can finish the published interval. Missing decisions
            // during a long silence cannot spend any subsequent seconds.
            const unsigned left=(t.hunt+t.allowance)%1000;
            delta=(std::min)(left?left:1000u,elapsed_+(sampled_?delta:0u));
            release_.guest=false;
        }
        // Account for the interval up to this poll once. From here on even
        // a failed HUD commit must retry with only the local backpack.
        if(!t.done){
            t.Advance(delta);
            t.done=false; // Stock chooses the debit at zero unless already decided.
            t.held=release_.local&&t.allowance;
        }
        return release_;
    }
    void Changed(){++r.seq;r.lastSend=0;}
    void Publish(){
        r.times.held=!r.times.done&&r.times.allowance&&(r.local||r.peer);
        const auto& old=r.snapshot;
        const auto& t=r.times;
        if(old.held!=t.held||old.done!=t.done||Seconds(old.hunt)!=Seconds(t.hunt)||
           Seconds(old.allowance)!=Seconds(t.allowance)){
            r.snapshot=t;
            Changed();
        }
    }
public:
    struct Counts {Id received,applied,activeWaves;};
    Counts Status()const{return {received_.load(),applied_.load(),activeWaves_.load()};}
    // The active survival loop is separate from the last preparation update.
    void ActiveWave(){
        if(awaitingWave_.load(std::memory_order_relaxed)&&awaitingWave_.exchange(false))++activeWaves_;
    }
    void Route(Room room,bool host,bool capable,bool connected,Reading reading=Reading::Present){
        std::lock_guard lock(mutex_);
        // Session identity comes from the agreed start, independently of
        // local task availability. Never compare a partially read map.
        observed_=Inputs{.room=reading==Reading::Present&&bool(room)&&capable}.Valid();
        if(!observed_)room.map=0;
        if(reading==Reading::Left||host!=host_||r.room.ChangedSession(room)||
           (observed_&&r.room.map&&room.map!=r.room.map))Retire();
        route_=room;host_=host;
        ready_=reading!=Reading::Left&&capable;
        connected_=observed_&&ready_&&connected;
        if(!r.period)return;
        if(!observed_){
            // Preserve the claim's original expiry, outstanding receipts and
            // even an acknowledged completion awaiting its first script poll.
            r.lastSend=0;
            r.applied=0;
            return;
        }
        if(!r.room)r.room=room; // Begin ran before the first complete observation.
        if(!connected_){r.peer=false;r.lastRx=0;r.lastSend=0;}
    }
    bool Edge(bool open,Id){
        std::lock_guard lock(mutex_);
        // The sample lease limits transmission, never ownership of a stock
        // callback. Both close actions must stay suppressed through End.
        if(!r.period||r.ended){
            if(release_.period)release_.local=open;
            return false;
        }
        if(r.finished)return true;
        if(r.local!=open){r.local=open;if(!r.host)Changed();}
        return true;
    }
    // Called by the preparation action only. The pair of boot IDs, board start,
    // trial and map select the room. A new action also needs a new round trip.
    View Poll(bool begin,unsigned hunt,unsigned allowance,unsigned delta,int inventory,Id now,Inputs inputs,
              bool replay=false,bool retryStock=false){
        std::lock_guard lock(mutex_);
        if(begin){
            awaitingWave_=false;
            // While the original pair negotiates support, stock can check
            // again at its next tick. A cut also retires this invitation.
            if(retryStock&&(!r.room.Paired()||!hunt))return {};
            release_={};
            // Presence gates transmission only. A missed first check must
            // not select the local loop for the rest of the preparation.
            if(!ready_){
                r={};
                r.room=route_;
                return {.retryStock=r.room.Paired()};
            }
            const Inputs start{.manager=inputs.manager&&hunt&&hunt<=Limit&&allowance<=Limit,
                               .script=inputs.script,.clock=inputs.clock};
            if(!start.Valid())
                return {{},true,false,!host_};
            r={};
            r.room=route_;r.host=host_;r.period=++period_;
            r.times={hunt,allowance,!r.host&&allowance&&inputs.player&&inventory==1};
            if(r.host)r.snapshot=r.times;
        }
        if(!r.period)return ResumeLocal(delta,inputs.clock);
        if(r.finished)return {};
        if(inputs.player&&inventory>=0&&r.local!=(inventory==1)){r.local=inventory==1;if(!r.host)Changed();}
        if(inputs.player&&inputs.script)r.lastFrame=now;
        if(r.host&&inputs.clock){
            r.times.Advance(delta);
            if(!Recent(now,r.lastRx,Lease))r.peer=false;
            Publish();
        }
        // For local continuation only. Never advance a guest's shared clocks.
        if(!r.host&&inputs.clock){
            if(r.clockAt>=r.decisionAt)r.elapsed=(std::min)(1000u,r.elapsed+delta);
            r.clockAt=now;
        }
        const Id revision=r.host?r.seq:r.heard;
        inputs.room=inputs.room&&observed_;
        if(!inputs.Valid()||replay)r.applied=0;
        const bool publish=inputs.Valid()&&revision>r.applied;
        return {r.host&&!publish?r.times:r.snapshot,true,publish,!r.host,r.period,revision};
    }
    // The VM gathers all five values, the HUD path and all boxes before
    // writing anything. Recheck the route and revision after those reads.
    bool Commit(const View& v,Inputs inputs){
        std::lock_guard lock(mutex_);
        if(!v.controlled){
            if(!inputs.Valid()||!v.publish||!v.period||v.period!=release_.period||v.local!=release_.local)return false;
            release_={};
            return true;
        }
        inputs.room=inputs.room&&observed_&&v.period==r.period;
        if(!inputs.Valid()||!v.publish||r.finished||v.revision<=r.applied||
           v.revision!=(r.host?r.seq:r.heard))return false;
        r.applied=v.revision;
        r.finished=r.snapshot.done;
        ++applied_;
        if(r.finished)awaitingWave_=true;
        return true;
    }
    void End(){
        std::lock_guard lock(mutex_);
        release_={};
        if(r.finished)r.ended=true;
        else if(r.host)r={};
    }
    template<class Sign,class Send> bool SendDue(const Link& l,Id now,Sign sign,Send send){
        Packet p{};
        {
            std::lock_guard lock(mutex_);
            if(!connected_||!r.period||!r.room.Matches(l)||r.host!=l.host||!l.Fresh(now)||
               (!r.host&&!r.finished&&!Recent(now,r.lastFrame,SampleLease)))return false;
            // Once the host finishes there is no guest claim left to renew.
            const bool unconfirmed=(r.host||!r.finished)&&r.confirmed<r.seq;
            if(!r.needAck&&r.lastSend&&Age(now,r.lastSend)<(unconfirmed?Retry:Refresh))return false;
            const bool done=r.host?r.snapshot.done:r.finished;
            if(done&&!r.needAck&&!unconfirmed)return false;
            p={r.room,r.period,r.other,++serial_,r.seq,r.heard,r.host,!r.host&&!r.finished&&r.local,
               unconfirmed,r.host?r.snapshot:Times{}};
            r.lastSend=now;r.needAck=false;
        }
        auto body=Encode(p);const auto tag=sign(Bytes(body));
        body.insert(body.end(),tag.begin(),tag.end());return send(Bytes(body));
    }
    template<class Verify> bool Receive(Bytes bytes,const Link& l,Id now,Verify verify){
        if(!Marker(bytes)||!l.Fresh(now))return false;
        Packet p{};const auto body=bytes.first(BodyBytes);
        if(!verify(body,bytes.last(nhp_wire::TagBytes))||!Decode(body,p)||p.host==l.host||!p.room.Matches(l))return false;
        std::lock_guard lock(mutex_);
        if(!connected_||!r.period||r.room!=p.room||r.host!=l.host||p.serial<=r.received||
           (p.echo&&p.echo!=r.period)||p.period<r.other||p.ack>r.seq)return false;
        // Once both actions have exchanged state, neither an early restart
        // nor a delayed introduction can re-address this action's terminal
        // message to a different preparation on the same board slot.
        if(r.heard&&p.period!=r.other)return false;
        if(!p.echo){
            // An introduction advertises a period, never a backpack or timer decision.
            if(r.other&&p.period==r.other&&r.lastRx)return false;
            r.other=p.period;r.received=p.serial;r.needAck=true;++received_;return true;
        }
        if(p.period!=r.other){
            if(r.other&&r.lastRx)return false;
            r.other=p.period;r.heard=0;r.confirmed=0;
        }
        if(p.revision<r.heard)return false;
        if(!r.host){
            // A retransmission may carry a newer ACK, never a new value for
            // an old revision. A terminal state cannot be withdrawn.
            if(p.revision==r.heard&&p.times!=r.snapshot)return false;
            if(p.revision>r.heard){
                if(r.snapshot.done)return false;
                // An initial echo of the starting values doesn't restart
                // their interval. Never charge time before a new decision.
                const auto& old=r.heard?r.snapshot:r.times;
                if(old.hunt!=p.times.hunt||old.allowance!=p.times.allowance){
                    r.elapsed=0;r.decisionAt=now;
                }
                r.snapshot=p.times;
            }
        }
        r.received=p.serial;r.lastRx=now;r.heard=p.revision;
        r.confirmed=(std::max)(r.confirmed,p.ack);
        r.needAck|=p.request;
        if(r.host&&!r.finished)r.peer=p.open;
        ++received_;
        return true;
    }
};
inline Channel channel;
} // namespace standalone::hunted_prep
