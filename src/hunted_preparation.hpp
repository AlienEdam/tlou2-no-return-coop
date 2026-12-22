#pragma once
#include "lib/enemy/pose_wire.hpp"
#include "lib/enemy/types.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"
#include <mutex>

namespace standalone::hunted_prep {
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
using Link=nr_enemy::Link;
using encounter_start::Sid;
inline bool enabled=true;
constexpr Id Mode=Sid("t2r-survival"),State=Sid("survival-preparation");
constexpr Id Retry=125,Refresh=1000,Lease=2500,SampleLease=500;
constexpr unsigned Limit=3600000;
struct Room {
    Id host{},guest{},map{};
    std::uint32_t start{},encounter{};
    bool operator==(const Room&)const=default;
    explicit operator bool()const{return host&&guest&&host!=guest&&map&&start&&encounter;}
    bool Matches(const Link& l)const{
        return *this&&host==l.hostBoot&&guest==l.joinBoot&&start==l.run&&encounter==l.encounter;
    }
};
struct Times {
    unsigned hunt{},allowance{}; // Game milliseconds, never a local wall-clock deadline.
    bool held{},done{};
    bool operator==(const Times&)const=default;
    void Advance(unsigned delta,bool owner){
        if(done)return;
        if(held){
            const unsigned used=(std::min)(delta,allowance);
            allowance-=used;delta-=used;
            if(!allowance)held=false;
        }
        hunt-= (std::min)(delta,hunt);
        // The guest can display the last instant, but cannot authorize the wave.
        if(!hunt){if(owner)done=true;else hunt=1;}
    }
};
struct Packet {
    Room room{};
    Id period{},echo{},serial{},revision{},ack{};
    bool host{},open{},request{};
    Times times{};
};
constexpr unsigned BodyBytes=4+32+5*8+1+8;
inline bool Marker(Bytes b){return b.size()>=4&&!std::memcmp(b.data(),"NHP1",4);}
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
    if(!Marker(b)||b.size()!=BodyBytes)return false;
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
struct View {
    Times times{};
    bool controlled{},sync{},input{};
};
class Channel {
    struct Round {
        Room room{};
        bool host{},local{},peer{},remoteKnown{},needAck{},sync{},lost{},finished{};
        Id period{},other{},seq{1},heard{},confirmed{},received{},lastRx{},lastSend{},lastFrame{},began{};
        Times times{},incoming{};
        bool pending{};
    } r;
    Id period_{},serial_{};
    mutable std::mutex mutex_;
    bool ready_{},connected_{};
    Room route_{};
    bool host_{};
    static bool Recent(Id now,Id at,Id limit){return at&&Age(now,at)<limit;}
    void Changed(){++r.seq;r.lastSend=0;}
    void SelectHold(){
        bool hold=!r.times.done&&r.times.allowance&&(r.local||r.peer);
        if(r.times.held!=hold){r.times.held=hold;Changed();}
    }
public:
    void Route(Room room,bool host,bool capable,bool connected){
        std::lock_guard lock(mutex_);
        if(!capable||room!=route_||host!=host_)r={};
        ready_=capable&&bool(room);connected_=ready_&&connected;route_=room;host_=host;
        if(!connected_&&r.period){
            r.peer=false;r.lastRx=0;r.lastSend=0;r.pending=false;
            if(r.host)SelectHold();
            else if(!r.times.done){r.lost=true;r.times.held=false;}
        }
    }
    bool Edge(bool open,Id now){
        std::lock_guard lock(mutex_);
        if(!r.period||!Recent(now,r.lastFrame,SampleLease))return false;
        if(r.finished)return true;
        if(r.local!=open){r.local=open;if(!r.host)Changed();}
        return true;
    }
    // Called by the preparation action only. The pair of boot IDs, board start,
    // trial and map select the room. A new action also needs a new round trip.
    View Frame(bool begin,unsigned hunt,unsigned allowance,unsigned delta,int inventory,Id now){
        std::lock_guard lock(mutex_);
        if(begin){
            r={};
            if(!ready_||!connected_||!hunt||hunt>Limit||allowance>Limit)return {};
            r.room=route_;r.host=host_;r.period=++period_;r.began=now;
            r.times={hunt,allowance};r.local=inventory==1;
        }
        if(!r.period||r.finished)return {};
        r.lastFrame=now;
        if(inventory>=0&&r.local!=(inventory==1)){r.local=inventory==1;if(!r.host)Changed();}
        const auto before=r.times;
        if(r.host){
            r.times.Advance(delta,true);
            if(before.held!=r.times.held)Changed();
            if(!Recent(now,r.lastRx,Lease))r.peer=false;
            SelectHold();
            if(!before.done&&r.times.done)Changed();
        }else{
            const bool stale=!connected_||Age(now,r.lastRx?r.lastRx:r.began)>=Lease;
            if(r.pending&&!stale){
                const auto predicted=r.times;
                r.times=r.incoming;r.pending=false;
                const auto apart=[](unsigned a,unsigned b){return (std::max)(a,b)-(std::min)(a,b)>100;};
                r.sync=r.lost||!r.remoteKnown||apart(r.times.hunt,predicted.hunt)||apart(r.times.allowance,predicted.allowance);
                r.remoteKnown=true;r.lost=false;
            }else{
                if(stale){r.lost=true;r.times.held=false;}
                // Until a first state arrives, wait at most the lease. A lost
                // close or a dead peer cannot extend either backpack clock.
                if(stale||r.remoteKnown)r.times.Advance(delta,stale);
            }
        }
        r.finished=r.times.done;
        const auto view=View{r.times,true,r.sync,r.local};
        r.sync=false;
        return view;
    }
    void End(){
        std::lock_guard lock(mutex_);
        if(r.finished)r.lastFrame=0;else r={}; // Keep a terminal receipt available after the VM returns.
    }
    template<class Sign,class Send> bool SendDue(const Link& l,Id now,Sign sign,Send send){
        Packet p{};
        {
            std::lock_guard lock(mutex_);
            if(!connected_||!r.period||!r.room.Matches(l)||r.host!=l.host||!l.Fresh(now)||
               (!r.finished&&!Recent(now,r.lastFrame,SampleLease)))return false;
            const bool unconfirmed=r.confirmed<r.seq;
            if(!r.needAck&&r.lastSend&&Age(now,r.lastSend)<(unconfirmed?Retry:Refresh))return false;
            if(r.finished&&!r.needAck&&!unconfirmed)return false;
            p={r.room,r.period,r.other,++serial_,r.seq,r.heard,r.host,!r.host&&!r.finished&&r.local,
               unconfirmed,r.host?r.times:Times{}};
            r.lastSend=now;r.needAck=false;
        }
        auto body=Encode(p);const auto tag=sign(Bytes(body));
        body.insert(body.end(),tag.begin(),tag.end());return send(Bytes(body));
    }
    template<class Verify> bool Receive(Bytes bytes,const Link& l,Id now,Verify verify){
        if(bytes.size()!=BodyBytes+32||!l.Fresh(now))return false;
        Packet p{};const auto body=bytes.first(BodyBytes);
        if(!verify(body,bytes.last(32))||!Decode(body,p)||p.host==l.host||!p.room.Matches(l))return false;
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
            r.other=p.period;r.received=p.serial;r.needAck=true;return true;
        }
        if(p.period!=r.other){
            if(r.other&&r.lastRx)return false;
            r.other=p.period;r.heard=0;r.confirmed=0;
        }
        if(p.revision<r.heard)return false;
        r.received=p.serial;r.lastRx=now;r.heard=p.revision;
        r.confirmed=(std::max)(r.confirmed,p.ack);
        r.needAck|=p.request;
        if(!r.finished){
            if(r.host)r.peer=p.open;
            else {r.incoming=p.times;r.pending=true;}
        }
        return true;
    }
};
inline Channel channel;
} // namespace standalone::hunted_prep
