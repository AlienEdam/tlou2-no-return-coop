#pragma once
#include "hostage.hpp"
#include "stage_priority.hpp"
#include "pair_alignment.hpp"

namespace standalone::carry {
using hostage::Life;
using hostage::Lease;
using hostage::Bytes;
constexpr std::uint64_t WinLease=100;
using U=std::uint64_t;
using Pose=nr_enemy::Pose;
using Winner=stage_priority::Winner;
inline U Local(Life l,bool host){return host?l.host:l.guest;}
inline hits::Target Target(Life l){return {l.spawner,static_cast<std::uint16_t>(l.ordinal),l.guest,l.host};}
inline bool Valid(Life l){return l.ordinal<=UINT16_MAX&&l.spawner&&l.host&&l.guest;}
struct Start {
    Life life{};
    U episode{},wire{},move{},born{},holderGen{},npcGen{},actionGen{};
    bool operator==(const Start&)const=default;
    bool Valid()const{
        return carry::Valid(life)&&episode&&wire>=episode&&move&&born&&holderGen&&npcGen&&actionGen&&
            holderGen<=UINT32_MAX&&npcGen<=UINT32_MAX&&actionGen<=UINT32_MAX;
    }
    bool Matches(const stage_priority::Verdict& v)const{
        return Valid()&&v.target==Target(life)&&v.partnerEpisode==episode&&v.wire==wire&&
            (!v.partnerGeneration||v.partnerGeneration==actionGen);
    }
};
struct Attack {
    Life life{};
    U episode{},move{},born{},generation{};
};
struct Hold {
    Start start{};
    U sample{},end{};
    Pose relative{},world{};
    bool Active(U tick,U budget=Lease)const{
        return !end&&start.Valid()&&(sample?tick-sample<budget:tick-start.born<2500);
    }
};
struct Ruling {
    Start start{};
    U reserved[2]{},winner{}; // Keep the packet layout. Lease clocks are local.
    Winner For(const Start& s)const{return s.wire&&start==s?static_cast<Winner>(winner):Winner::Unknown;}
};
struct Frame {
    U tick{};
    Hold hold{};
    Ruling ruling{}; // Host only, for a guest entry. Host entries carry their own outcome.
    U localWinner{},settled{};
    std::array<Attack,8> attacks{};
    Attack Against(Life life)const{
        for(const auto& a:attacks)if(a.episode&&a.life==life)return a;
        return {};
    }
};
struct Received {
    Frame frame{};
    U until{},origin{},winUntil{},reportUntil{UINT64_MAX};
    Start win{};
    U Until(const Start& s)const{return win==s?winUntil:0;}
    void Grant(const Ruling& r,U now){
        if(r.winner==U(Winner::Partner)){win=r.start;winUntil=now+WinLease;}
        else if(r.winner&&r.start==win)winUntil=0;
    }
    bool Fresh(U now)const{return until>now&&frame.tick;}
    bool Holding(U now)const{
        const auto& h=frame.hold;
        return Fresh(now)&&h.sample&&h.Active(frame.tick,until-now);
    }
};
inline U MapStart(U birth,U tick,U origin){
    return birth&&birth<=tick&&origin>tick-birth?origin-(tick-birth):0;
}
inline Winner Decide(const Start& s,const Attack& attack,U localGrab,U localAttack,const stage_priority::Verdict& v){
    if(!s.Valid())return Winner::Unknown;
    if(s.Matches(v)&&v.winner()!=Winner::Unknown)return v.winner();
    if(!attack.episode||attack.life!=s.life)return Winner::Partner;
    return stage_priority::First(localGrab,localAttack);
}
inline pair_alignment::Pose Full(const Pose& p){return {{p.position[0],p.position[1],p.position[2],1.f},p.rotation};}
inline Pose Compact(const pair_alignment::Pose& p){return {{p.position[0],p.position[1],p.position[2]},p.rotation};}
inline float Gap(const Pose& a,const Pose& b){
    const auto& x=a.position;const auto& y=b.position;
    return std::hypot(x[0]-y[0],x[1]-y[1],x[2]-y[2]);
}
inline bool Formation(const Pose& p){return nr_enemy::Valid(p)&&Gap(p,{})<=1.5f;}
inline bool Valid(const Frame& f,bool host){
    const auto& h=f.hold;
    if(!f.tick||f.localWinner>2||f.ruling.winner>2||(!host&&(f.localWinner||f.ruling.winner||f.settled)))return false;
    if(f.ruling.winner&&!f.ruling.start.Valid())return false;
    if(h.start.wire&&(!h.start.Valid()||h.start.born>f.tick))return false;
    if(h.sample&&(!h.start.wire||h.sample<h.start.born||h.sample>f.tick||!Formation(h.relative)||!nr_enemy::Valid(h.world)))return false;
    if(h.end&&(!h.start.wire||h.end<h.sample||h.end>f.tick))return false;
    for(const auto& a:f.attacks)if(a.episode&&(!Valid(a.life)||!a.born||a.born>f.tick||!a.move||!a.generation||a.generation>UINT32_MAX))return false;
    return true;
}
struct Packet { // The heartbeat doubles as a challenge. Sample age includes time waiting to send.
    U magic{0x3143484e},hostBoot{},guestBoot{},run{},room{},host{},epoch{},sent{},echo{};
    Frame frame{};
};
static_assert(std::is_trivially_copyable_v<Packet>&&sizeof(Packet)+32<=1200);
constexpr auto EmptyBytes=offsetof(Packet,frame)+sizeof(U);
constexpr auto HeaderBytes=offsetof(Packet,frame)+offsetof(Frame,attacks);
inline bool Marker(Bytes bytes){
    const auto n=bytes.size();
    return (n==EmptyBytes+32||(n>=HeaderBytes+32&&n<=sizeof(Packet)+32&&(n-HeaderBytes-32)%sizeof(Attack)==0))&&
        !std::memcmp(bytes.data(),"NHC1",4);
}
class Channel {
    mutable std::mutex mutex_;
    U scope_{},epoch_{},sent_{},peerEpoch_{},echo_{},arrival_{},sequence_{},retired_{};
    Frame local_{};
    Received remote_{};
    static U Transit(){
        const auto ms=stage_priority::measuredTransitMs.load();
        return ms>0&&ms<=250?std::max<U>(1,U(ms+.5)):0;
    }
public:
    void Connect(U scope,U now){
        std::lock_guard lock(mutex_);
        if(scope==scope_)return;
        scope_=scope;epoch_=now;sent_=peerEpoch_=echo_=arrival_=sequence_=retired_=0;
        local_={};remote_={};
    }
    void Publish(U scope,const Frame& f){
        std::lock_guard lock(mutex_);
        if(scope&&scope_==scope&&f.tick>=epoch_&&f.tick>=local_.tick)local_=f;
    }
    Received Read(U scope)const{
        std::lock_guard lock(mutex_);
        return scope&&scope==scope_?remote_:Received{};
    }
    template<class Sign,class Tx> void Send(const nr_enemy::Link& link,U scope,U now,Sign sign,Tx tx){
        Packet p{};bool repeat{};
        {
            std::lock_guard lock(mutex_);
            if(!scope||scope_!=scope||!link.Fresh(now)||now<epoch_||now<sent_+hostage::Renew)return;
            p={Packet{}.magic,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,epoch_,now,echo_,local_};
            if(!local_.tick||now<local_.tick||now-local_.tick>=Lease)p.frame={now};
            if(auto& r=p.frame.ruling;r.winner==U(Winner::Partner)){
                if(!remote_.Holding(now)||remote_.frame.hold.start!=r.start)r={};
                else repeat=now>=remote_.Until(r.start);
            }
            sent_=now;
        }
        std::array<std::uint8_t,sizeof(Packet)+32> bytes{};
        auto n=EmptyBytes;
        if(p.frame.hold.start.wire||p.frame.ruling.winner||p.frame.localWinner||p.frame.settled)n=HeaderBytes;
        for(size_t i=0;i<p.frame.attacks.size();++i)if(p.frame.attacks[i].episode)n=HeaderBytes+(i+1)*sizeof(Attack);
        std::memcpy(bytes.data(),&p,n);
        const auto tag=sign(Bytes(bytes).first(n));
        std::copy(tag.begin(),tag.end(),bytes.begin()+n);
        if(!tx(Bytes(bytes).first(n+32))||!link.host)return;
        if(repeat)tx(Bytes(bytes).first(n+32)); // One lost first datagram must not cost a send interval.
        std::lock_guard lock(mutex_);
        if(scope_!=scope||epoch_!=p.epoch||sent_!=now)return;
        remote_.Grant(p.frame.ruling,now);
    }
    template<class Verify> bool Receive(Bytes bytes,const nr_enemy::Link& link,U scope,U now,Verify verify){
        if(!scope||!Marker(bytes)||!link.Fresh(now)||!verify(bytes.first(bytes.size()-32),bytes.last(32)))return false;
        Packet p{};std::memcpy(&p,bytes.data(),bytes.size()-32);
        const auto& f=p.frame;const auto& h=f.hold;
        if(p.magic!=Packet{}.magic||p.hostBoot!=link.hostBoot||p.guestBoot!=link.joinBoot||p.run!=link.run||
           p.room!=link.encounter||p.host!=U(!link.host)||!p.epoch||p.epoch>f.tick||p.sent<f.tick||p.echo>now||
           !Valid(f,!link.host))return false;
        std::lock_guard lock(mutex_);
        if(scope_!=scope||p.epoch<peerEpoch_||p.sent<echo_)return false;
        if(p.sent==echo_)return !link.host&&f.ruling.winner==U(Winner::Partner)&&remote_.win==f.ruling.start;
        // The echo covers a round trip. Reject an extra lease of delay between consecutive packets.
        const bool late=peerEpoch_==p.epoch&&now>=arrival_+(p.sent-echo_)+Lease;
        echo_=p.sent;arrival_=now;
        if(late||p.echo<epoch_||now-p.echo>=nr_enemy::LinkFreshMs||p.sent-f.tick>=Lease)return true;
        if(peerEpoch_!=p.epoch){peerEpoch_=p.epoch;remote_={};sequence_=retired_=0;}
        if(f.tick<remote_.frame.tick)return false;
        if(h.start.wire){
            const auto& prev=remote_.frame.hold;
            if(h.start.wire<sequence_||(!h.end&&h.start.wire<=retired_)||
               (h.start.wire==prev.start.wire&&(prev.start!=h.start||h.sample<prev.sample)))return false;
            sequence_=h.start.wire;
            if(h.end)retired_=sequence_;
        }
        const auto delay=Transit(),budget=Lease-(p.sent-f.tick);
        remote_.frame=f;remote_.until=now+budget;remote_.reportUntil=p.echo+budget;
        remote_.origin=delay&&now>delay+p.sent-f.tick?now-delay-(p.sent-f.tick):0;
        if(!link.host)remote_.Grant(f.ruling,now);
        return true;
    }
};
inline Channel channel;

// Workers match the roster and handle, never a saved body address.
struct Guard {
    Life life{};
    U scope{},book{},slot{},generation{},until{},wire{};
    bool Matches(U version,Life key,U binding,U handle,U gen,U now)const{
        return wire&&scope==version&&now<until&&life==key&&book==binding&&slot==handle&&generation==gen;
    }
};
inline std::atomic<Guard> own{},other{},returning{};
struct Receipt {
    Guard npc{};
    U holderSlot{},holderGeneration{},episode{},move{},sourceGeneration{},sourceHolder{},sourceAction{};
    bool Matches(const Start& s)const{
        return s.Valid()&&s.life==npc.life&&s.wire==npc.wire&&s.episode==episode&&s.move==move&&
            (!sourceGeneration||sourceGeneration==s.npcGen)&&(!sourceHolder||sourceHolder==s.holderGen)&&
            (!sourceAction||sourceAction==s.actionGen);
    }
};
struct Attempt {U scope{},tick{},player{},generation{},target{},targetGen{},move{},resultGen{},accepted{};};
inline std::atomic<Attempt> attempt{};
inline Receipt accepted{}; // serialized script callback, retained through the entry END
inline std::array<std::atomic<Receipt>,256> attacking{};
template<class Pair,class Move>
Receipt Record(U scope,const Pair& p,const Move& m,bool attack){
    const auto holder=attack?p.defender.handle:p.attacker.handle;
    const auto npc=attack?p.attacker.handle:p.defender.handle;
    return {{{m.spawner,m.ordinal,m.hostId,m.guestId},scope,p.enemy.book,npc.slot,npc.generation,0,m.serial},
        holder.slot,holder.generation,m.episode,m.name,
        m.partnerRelative?m.partnerRelative->infectedBodyGeneration:0u,
        m.partnerRelative?m.partnerRelative->playerBodyGeneration:0u,
        m.performers?m.performers->player.generation:0u};
}
inline void AttackReceipt(unsigned slot,U scope,U seen,const auto& p,const auto& m){
    if(slot>=attacking.size()||!m.npcAttacks)return;
    const auto old=attacking[slot].load();
    if(old.npc.scope==scope&&m.serial<old.npc.wire)return;
    auto r=Record(scope,p,m,true);
    if(!m.ended&&(!m.solo||m.solo->hasDefender))r.npc.until=seen+Lease;
    attacking[slot].store(r);
}
inline constexpr float MaxStep=.10f;
inline Pose Step(const Pose& from,const Pose& to){
    const float distance=Gap(from,to);
    const float t=distance>MaxStep?MaxStep/distance:1.f;
    auto p=from;
    for(unsigned i=0;i<3;++i)p.position[i]+=(to.position[i]-from.position[i])*t;
    p.rotation=player_math::BlendRotation(from.rotation,to.rotation,t);
    return p;
}
// Resume from the live body, including any movement while physics owned it.
// Repeated writers on one render frame share one correction budget.
struct Return {
    Pose shown{};
    U frame{},wire{};
    bool active{},reached{};
    bool operator==(const Return&)const=default;
    void Restart(){frame=0;active=true;reached=false;}
    void Set(U serial,const Pose& p){shown=p;wire=serial;Restart();}
    Pose Next(U current,const Pose& desired,const Pose& live){
        if(current&&frame==current)return live.position==desired.position?live:shown;
        if(!active)return desired;
        shown=frame?Step(live,desired):live;
        const bool close=Gap(shown,desired)<.001f;
        active=!(reached&&close);
        reached=close;frame=current;
        return shown;
    }
};
}
