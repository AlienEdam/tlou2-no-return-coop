// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive.hpp"
#include <atomic>
#include <bit>
#include <optional>

namespace standalone::coop_death {
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
using Pose=nr_enemy::Pose;
using Cause=coop_revive::Cause;
struct Key {
    Id hostBoot{},guestBoot{};
    unsigned run{},encounter{};
    std::array<Id,2> bodies{},episodes{};
    Cause cause{};
    bool operator==(const Key&)const=default;
    bool Valid()const{return hostBoot&&guestBoot&&hostBoot!=guestBoot&&run&&encounter&&bodies[0]&&bodies[1]&&
        ((cause==Cause::HostOut&&episodes[0])||(cause==Cause::GuestOut&&episodes[1])||
         (cause==Cause::BothDown&&episodes[0]&&episodes[1]));}
    // A simultaneous team down always uses the host's camera on both machines.
    bool VictimHost()const{return cause!=Cause::GuestOut;}
};
inline Key From(const coop_revive::View& v){
    const auto& room=v.deathRoom;const auto& verdict=v.deathVerdict;
    return {room.link.hostBoot,room.link.joinBoot,room.link.run,room.link.encounter,room.bodies,verdict.episodes,verdict.cause};
}
struct ActorFrame {
    Pose pose{};Id clip{};float phase{},seconds{};
    bool Valid()const{return nr_enemy::Valid(pose)&&std::isfinite(phase)&&std::isfinite(seconds)&&
        (clip?(phase>=0&&phase<=1&&seconds>.05f&&seconds<90.f):phase==0&&seconds==0);}
};
struct Shot {Pose camera{};float fov{};bool Valid()const{return nr_enemy::Valid(camera)&&std::isfinite(fov)&&fov>5&&fov<175;}};
struct Frame {
    Shot shot{};ActorFrame victim{},infected{};
    Id spawner{},hostEnemy{},guestEnemy{};unsigned occurrence{};
    bool camera{},body{},attacker{};
    bool Valid()const{return (!camera||shot.Valid())&&(!body||victim.Valid())&&
        (!attacker||(body&&infected.Valid()&&spawner&&hostEnemy&&guestEnemy&&occurrence<128));}
};
enum class Kind:std::uint8_t {Sample=1,Displayed,Ack};
struct Message {Key key{};Kind kind{};Id serial{};unsigned elapsed{};Frame frame{};};
inline constexpr unsigned MaximumMs=12000,WaitForOwnerMs=6500,LeaseMs=900,SendMs=33;
inline constexpr std::size_t Payload=4+2+16+8+32+8+4+1+32+2*44+24+2,Size=Payload+32;
using Buffer=std::array<std::uint8_t,Size>;
inline bool Marker(Bytes b){return b.size()>=4&&b[0]=='N'&&b[1]=='D'&&b[2]=='C'&&b[3]=='1';}
template<class V,class F> void Fields(V& m,F&& f){
    f(m.kind,1);f(m.key.cause,1);f(m.key.hostBoot,8);f(m.key.guestBoot,8);f(m.key.run,4);f(m.key.encounter,4);
    for(auto& v:m.key.bodies)f(v,8);
    for(auto& v:m.key.episodes)f(v,8);
    f(m.serial,8);f(m.elapsed,4);
}
inline Buffer Encode(const Message& m){
    Buffer b{'N','D','C','1'};unsigned i=4;
    auto put=[&](auto v,unsigned n){for(unsigned j=0;j<n;++j)b[i++]=std::uint8_t(static_cast<Id>(v)>>(8*j));};
    auto real=[&](float val){put(std::bit_cast<unsigned>(val),4);};
    auto pose=[&](const Pose& p){for(auto v:p.position)real(v);for(auto v:p.rotation)real(v);};
    auto actor=[&](const ActorFrame& a){pose(a.pose);put(a.clip,8);real(a.phase);real(a.seconds);};
    Fields(m,put);const auto& x=m.frame;put(unsigned(x.camera)|(unsigned(x.body)<<1)|(unsigned(x.attacker)<<2),1);
    pose(x.shot.camera);real(x.shot.fov);actor(x.victim);actor(x.infected);
    put(x.spawner,8);put(x.hostEnemy,8);put(x.guestEnemy,8);put(x.occurrence,2);return b;
}
inline bool Decode(Bytes b,Message& out){
    if(b.size()!=Size||!Marker(b))return false;
    unsigned i=4;Message m;
    auto get=[&](unsigned n){Id v{};for(unsigned j=0;j<n;++j)v|=Id(b[i++])<<(8*j);return v;};
    auto read=[&](auto& v,unsigned n){v=static_cast<std::remove_reference_t<decltype(v)>>(get(n));};
    auto real=[&]{return std::bit_cast<float>(static_cast<unsigned>(get(4)));};
    auto pose=[&](Pose& p){for(auto& v:p.position)v=real();for(auto& v:p.rotation)v=real();};
    auto actor=[&](ActorFrame& a){pose(a.pose);a.clip=get(8);a.phase=real();a.seconds=real();};
    Fields(m,read);const auto flags=get(1);auto& x=m.frame;
    x.camera=(flags&1)!=0;x.body=(flags&2)!=0;x.attacker=(flags&4)!=0;
    pose(x.shot.camera);x.shot.fov=real();actor(x.victim);actor(x.infected);
    x.spawner=get(8);x.hostEnemy=get(8);x.guestEnemy=get(8);x.occurrence=static_cast<unsigned>(get(2));
    if(i!=Payload||flags>7||!m.key.Valid()||!m.serial||m.elapsed>MaximumMs||!x.Valid()||
       m.kind<Kind::Sample||m.kind>Kind::Ack||(m.kind==Kind::Ack&&flags))return false;
    out=m;return true;
}
enum class Mode {Idle,Owner,Observer};
struct Progress {Key key{};Mode mode{};Frame frame{};Id began{},received{},serial{};unsigned elapsed{};bool displayed{},posted{},peerDone{};
    Id postedAt{};bool awaitingRelease{};};
inline constexpr unsigned ReleaseLimitMs=200;
// A valid scene key is created only after the host commits the wipe. Drive the
// stock results locally if the victim remains at the health floor. Observers
// normally follow signed victim presentation. A lost presentation stream must
// not strand either PC after both have already authenticated the host verdict.
inline constexpr unsigned OwnerNotifyMs=1500,CommittedFallbackMs=OwnerNotifyMs+WaitForOwnerMs+1500;
enum class ResultStep { Wait, Notify, Finish };
inline ResultStep NextResult(const Progress& p,Id now){
    if(p.awaitingRelease||p.mode==Mode::Idle||!p.key.Valid()||p.displayed||now<p.began||now-p.began>=MaximumMs)return ResultStep::Wait;
    const bool fallback=now-p.began>=CommittedFallbackMs;
    if(!p.posted){
        const bool start=p.mode==Mode::Owner?now-p.began>=OwnerNotifyMs:p.peerDone||(p.frame.camera&&p.frame.body)||fallback;
        return start?ResultStep::Notify:ResultStep::Wait;
    }
    const bool finish=p.mode==Mode::Owner?now>=p.postedAt&&now-p.postedAt>=WaitForOwnerMs:(p.peerDone||fallback);
    return finish?ResultStep::Finish:ResultStep::Wait;
}
class Channel {
    mutable std::mutex mutex_;
    std::atomic<Mode> mode_{Mode::Idle};
    Progress p_{};
    Key retired_{};
    Id counter_{},lastSent_{},lastIssued_{},cameraAt_{},ackThrough_{};
    bool peerAck_{},disconnected_{},ownerReady_{};
    void ClearLocked(){if(p_.key.Valid())retired_=p_.key;mode_=Mode::Idle;p_={};lastSent_=lastIssued_=cameraAt_=ackThrough_=0;peerAck_=disconnected_=ownerReady_=false;}
public:
    Mode Active()const{return mode_.load(std::memory_order_acquire);}
    void Begin(const Key& key,bool localHost,Id now,bool protectPartner=false){
        if(!key.Valid())return;
        std::lock_guard g(mutex_);if(p_.key==key||retired_==key)return;
        ClearLocked();p_.key=key;p_.mode=localHost==key.VictimHost()?Mode::Owner:Mode::Observer;p_.began=now;
        p_.awaitingRelease=protectPartner&&(p_.mode==Mode::Observer||key.cause==Cause::BothDown);
        mode_=p_.mode;
    }
    // Queue signed samples normally while the VM restores the partner.
    // No native call or wait under the channel lock.
    template<class Restore,class Trace>
    bool Ready(const Progress& p,Id now,Restore restore,Trace trace){
        if(!p.awaitingRelease)return true;
        const bool ok=restore();
        if(!ok&&(now<p.began||now-p.began<ReleaseLimitMs)){trace(false);return false;}
        std::lock_guard g(mutex_);
        if(p_.key!=p.key||p_.began!=p.began)return false;
        if(!ok)trace(true);
        p_.awaitingRelease=false;
        return true;
    }
    Progress State()const{std::lock_guard g(mutex_);return p_;}
    void OwnerReady(){std::lock_guard g(mutex_);if(p_.mode==Mode::Owner)ownerReady_=true;}
    void Disconnect(){if(Active()==Mode::Idle)return;std::lock_guard g(mutex_);disconnected_=true;cameraAt_=0;}
    void Retire(){std::lock_guard g(mutex_);ClearLocked();}
    void StopRendering(){std::lock_guard g(mutex_);cameraAt_=0;disconnected_=true;}
    void ObserveBodies(const Key& key,const Frame& f,Id now){
        if(!f.Valid())return;
        std::lock_guard g(mutex_);if(p_.mode!=Mode::Owner||!ownerReady_||p_.key!=key||p_.displayed||now-p_.began>MaximumMs)return;
        const auto shot=p_.frame.shot;const bool camera=p_.frame.camera;
        p_.frame=f;p_.frame.shot=shot;p_.frame.camera=camera;
    }
    // The only caller owns the primary viewport render-camera builder. No game or transport calls under this lock.
    std::optional<Shot> Render(const Shot& actual,Id now,bool primary){
        if(Active()==Mode::Idle)return {};
        std::lock_guard g(mutex_);if(p_.awaitingRelease||disconnected_||now<p_.began||now-p_.began>=MaximumMs)return {};
        if(p_.mode==Mode::Owner&&ownerReady_&&primary&&!p_.displayed&&actual.Valid()){
            p_.frame.shot=actual;p_.frame.camera=true;cameraAt_=now;
        }
        if(p_.mode==Mode::Observer&&p_.frame.camera&&cameraAt_&&now>=cameraAt_&&now-cameraAt_<=LeaseMs&&!p_.displayed)return p_.frame.shot;
        return {};
    }
    // The observer may get the stock result callback earlier than the victim. The VM retries it at the real owner boundary.
    bool Display(Id now){
        if(Active()==Mode::Idle)return true;
        std::lock_guard g(mutex_);
        if(p_.awaitingRelease)return false;
        if(p_.mode==Mode::Observer&&!p_.peerDone&&
           (!p_.posted||NextResult(p_,now)!=ResultStep::Finish))return false;
        if(!p_.displayed){p_.displayed=true;lastSent_=0;ackThrough_=now+1500;}
        return true;
    }
    void Posted(const Key& key,Id now){
        std::lock_guard g(mutex_);
        if(p_.key==key&&!p_.posted){p_.posted=true;p_.postedAt=now;}
    }
    bool ProtectObserver(Id now)const{
        if(Active()!=Mode::Observer)return false;
        std::lock_guard g(mutex_);return p_.mode==Mode::Observer&&now>=p_.began&&now-p_.began<MaximumMs&&!p_.displayed;
    }
    void MarkRetry(Id now){std::lock_guard g(mutex_);lastIssued_=now;}
    bool CanRetry(Id now)const{std::lock_guard g(mutex_);return !lastIssued_||now-lastIssued_>=180;}
    template<class Verify> bool Receive(Bytes b,Id now,Verify verify){
        if(b.size()!=Size||!Marker(b)||!verify(b.first(Payload),b.last(32)))return false;
        Message m;if(!Decode(b,m))return false;
        std::lock_guard g(mutex_);if(p_.mode==Mode::Idle||p_.key!=m.key||now-p_.began>MaximumMs||disconnected_)return false;
        if(p_.mode==Mode::Owner){if(m.kind!=Kind::Ack||!p_.displayed)return false;peerAck_=true;return true;}
        if(m.kind==Kind::Ack)return false;
        if(m.serial<=p_.serial)return true;
        if(m.elapsed<p_.elapsed||p_.peerDone&&m.kind==Kind::Sample)return false;
        p_.serial=m.serial;p_.elapsed=m.elapsed;p_.received=now;p_.frame=m.frame;
        if(m.frame.camera)cameraAt_=now;
        if(m.kind==Kind::Displayed)p_.peerDone=true;
        return true;
    }
    template<class Sign,class Transmit> void Send(Id now,Sign sign,Transmit transmit){
        if(Active()==Mode::Idle)return;
        Message m;
        {std::lock_guard g(mutex_);
         if(p_.mode==Mode::Idle||now<p_.began||disconnected_)return;
         if(now-p_.began>MaximumMs||(p_.displayed&&ackThrough_&&now>ackThrough_&&(p_.mode==Mode::Observer||peerAck_))){ClearLocked();return;}
         const bool owner=p_.mode==Mode::Owner;
         if((!owner&&!p_.displayed)||(owner&&peerAck_)||(lastSent_&&now-lastSent_<(p_.displayed?100:SendMs)))return;
         m.key=p_.key;m.kind=owner?(p_.displayed?Kind::Displayed:Kind::Sample):Kind::Ack;
         m.serial=++counter_;m.elapsed=static_cast<unsigned>(now-p_.began);
         if(owner)m.frame=p_.frame;
         lastSent_=now;}
        auto b=Encode(m);const auto tag=sign(Bytes(b).first(Payload));std::copy_n(tag.begin(),32,b.begin()+Payload);transmit(Bytes(b));
    }
};
inline Channel channel;
}
