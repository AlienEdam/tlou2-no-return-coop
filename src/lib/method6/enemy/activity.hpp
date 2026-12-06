#pragma once
#include <bitset>
#include <span>
#include "contact_audio.hpp"
#include "bullet_impact.hpp"
// r3: small authenticated, session-bound events. Native pointers never enter the
// wire. The receive replay window survives queue drains and rejects old serials.
namespace nr_activity {
using Clock=std::uint64_t;
inline constexpr unsigned PayloadBytes=128,WireBytes=PayloadBytes+32,LifeMs=2000;
inline constexpr float MaxRangedHitAmount=5000.f;
enum class Kind:unsigned {Hit=1,Sound=2,Kill=3,Down=4,Hold=5,Molotov=6,WaveMarker=7,SporeCloud=8,Defeat=9,MeleeImpact=10,BulletImpact=11,ImpactSurvived=12};
inline bool HitRequest(Kind kind){return kind==Kind::Hit||kind==Kind::BulletImpact;}
using Point=std::array<float,3>;
inline bool BoundedPoint(const Point& point,float limit){
    return std::all_of(point.begin(),point.end(),[limit](float v){return std::isfinite(v)&&std::abs(v)<=limit;});
}
inline float DistanceSquared(const Point& a,const Point& b){
    float sum{};for(unsigned i=0;i<3;++i){const float d=a[i]-b[i];sum+=d*d;}return sum;
}
struct Event {
    Kind kind{Kind::Hit};bool host{};std::uint64_t hostBoot{},joinBoot{},serial{},spawner{},sound{},joint{};
    unsigned run{},encounter{},age{},mode{};std::uint16_t occurrence{};float amount{};Clock at{};std::uint64_t request{};
    Point origin{},target{},velocity{};
    float priorHealth{}; // Host gun deaths reuse the first unused origin coordinate in the signed payload.
    std::uint64_t hostVictim{}; // the host's enemy-book ID, compared to the paired peer record on P2
};
inline bool Valid(const Event& e){
    if(!e.hostBoot||!e.joinBoot||e.hostBoot==e.joinBoot||!e.run||!e.encounter||!e.serial||e.age>LifeMs)return false;
    const bool wholeImpact=e.amount>=1.f&&e.amount<=MaxRangedHitAmount&&std::floor(e.amount)==e.amount;
    if(e.kind==Kind::Kill&&nr_impact::HostKill(e.mode))
        return e.host&&e.hostVictim&&e.spawner&&e.request&&!e.sound&&!e.joint&&wholeImpact&&e.priorHealth>0&&e.priorHealth<=1000000.f&&e.origin==Point{}&&
            nr_impact::Local({e.target,e.velocity});
    if(e.hostVictim||e.priorHealth!=0.f)return false;
    const bool clean=!e.spawner&&!e.occurrence&&!e.sound&&!e.joint&&!e.request&&!e.amount;
    if(e.kind==Kind::Molotov)return clean&&!e.mode&&BoundedPoint(e.origin,100000.f)&&BoundedPoint(e.target,100000.f)&&
        DistanceSquared(e.origin,e.target)<=160000.f&&BoundedPoint(e.velocity,150.f);
    if(e.kind==Kind::BulletImpact)return !e.host&&e.spawner&&!e.request&&!e.sound&&!e.joint&&e.mode<=3&&
        std::isfinite(e.amount)&&e.amount>=1&&e.amount<=MaxRangedHitAmount&&e.origin==Point{}&&nr_impact::Local({e.target,e.velocity});
    if(e.target!=Point{}||e.velocity!=Point{})return false;
    if(e.kind==Kind::MeleeImpact)return nr_contact_audio::Known(e.sound)&&e.spawner&&!e.joint&&!e.request&&!e.mode&&!e.amount&&BoundedPoint(e.origin,100000.f);
    if(e.kind==Kind::WaveMarker)return clean&&e.host&&e.mode<=4&&BoundedPoint(e.origin,100000.f);
    if(e.kind==Kind::SporeCloud)return e.host&&clean&&e.mode<2&&BoundedPoint(e.origin,100000.f);
    if(e.origin!=Point{})return false;
    if(e.kind==Kind::Defeat)return clean&&!e.mode;
    if(e.kind==Kind::Kill)return e.host&&e.spawner&&e.request&&e.mode>=1&&e.mode<=nr_impact::DeathMode&&!e.sound&&!e.joint&&
        (e.mode==nr_impact::DeathMode?wholeImpact:e.amount==0);
    if(e.kind==Kind::ImpactSurvived)return e.host&&e.spawner&&e.request&&!e.mode&&!e.sound&&!e.joint&&wholeImpact;
    if(e.kind==Kind::Down)return !e.spawner&&!e.occurrence&&!e.sound&&!e.joint&&e.amount==0&&e.request&&e.mode<=2;
    if(e.kind==Kind::Hold)return !e.spawner&&!e.occurrence&&!e.sound&&e.joint&&e.request&&e.mode<=1&&std::isfinite(e.amount)&&e.amount>=0&&e.amount<=1&&(e.mode||e.amount==0);
    if(e.request)return false;
    if(e.kind==Kind::Hit)return !e.host&&e.spawner&&!e.sound&&!e.joint&&e.mode<=1&&std::isfinite(e.amount)&&e.amount>0&&e.amount<=MaxRangedHitAmount; // r29: headshots (r28 1020 refused)
    return e.kind==Kind::Sound&&!e.spawner&&!e.occurrence&&e.amount==0&&e.sound&&(e.mode==2||e.mode==3);
}
inline bool IsWire(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='R'&&w[2]=='A'&&w[3]=='8';}
inline std::array<std::uint8_t,PayloadBytes> Encode(const Event& e){
    std::array<std::uint8_t,PayloadBytes> b{};unsigned at{};
    const auto put=[&](std::uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)b[at++]=static_cast<std::uint8_t>(v>>(i*8));};
    put(0x3841524e,4);put(1,1);put(static_cast<unsigned>(e.kind),1);put(e.host?1:2,1);put(0,1);
    put(e.hostBoot,8);put(e.joinBoot,8);put(e.run,4);put(e.encounter,4);put(e.serial,8);put(e.spawner,8);
    put(e.occurrence,2);put(e.age,2);put(std::bit_cast<std::uint32_t>(e.amount),4);put(e.sound,8);put(e.joint,8);put(e.mode,4);put(e.request,8);
    const Point encodedOrigin=e.kind==Kind::Kill&&nr_impact::HostKill(e.mode)?Point{e.priorHealth,e.origin[1],e.origin[2]}:e.origin;
    for(const auto* point:{&encodedOrigin,&e.target,&e.velocity})for(float v:*point)put(std::bit_cast<std::uint32_t>(v),4);
    put(e.hostVictim,8);
    return b;
}
inline bool Decode(std::span<const std::uint8_t> b,Event& out){
    if(b.size()!=PayloadBytes||!IsWire(b))return false;unsigned at{};
    const auto get=[&](unsigned n){std::uint64_t v{};for(unsigned i=0;i<n;++i)v|=std::uint64_t(b[at++])<<(i*8);return v;};
    get(4);if(get(1)!=1)return false;Event e;e.kind=static_cast<Kind>(get(1));const auto role=get(1);if((role!=1&&role!=2)||get(1))return false;e.host=role==1;
    e.hostBoot=get(8);e.joinBoot=get(8);e.run=static_cast<unsigned>(get(4));e.encounter=static_cast<unsigned>(get(4));e.serial=get(8);e.spawner=get(8);
    e.occurrence=static_cast<std::uint16_t>(get(2));e.age=static_cast<unsigned>(get(2));e.amount=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    e.sound=get(8);e.joint=get(8);e.mode=static_cast<unsigned>(get(4));e.request=get(8);
    for(auto* point:{&e.origin,&e.target,&e.velocity})for(float& v:*point)v=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    if(e.kind==Kind::Kill&&nr_impact::HostKill(e.mode)){e.priorHealth=e.origin[0];e.origin[0]=0;}
    e.hostVictim=get(8);
    for(;at<b.size();++at)if(b[at])return false;
    if(!Valid(e))return false;out=e;return true;
}
class ReplayWindow {
    std::uint64_t top_{};std::bitset<1024> bits_{};
public:
    bool Seen(std::uint64_t id)const{return !id||(id<=top_&&(top_-id>=bits_.size()||bits_[static_cast<std::size_t>(top_-id)]));}
    void Mark(std::uint64_t id){if(id>top_){const auto gap=id-top_;if(gap>=bits_.size())bits_.reset();else bits_<<=static_cast<std::size_t>(gap);top_=id;}bits_.set(static_cast<std::size_t>(top_-id));}
};
class Channel {
    SRWLOCK lock_=SRWLOCK_INIT;nr_enemy::Link link_{};std::uint64_t serial_{};ReplayWindow seen_;
    std::array<Event,96> outgoing_{},incoming_{};unsigned count_{};
    bool Fits(const Event& e)const{return e.hostBoot==link_.hostBoot&&e.joinBoot==link_.joinBoot&&e.run==link_.run&&e.encounter==link_.encounter;}
public:
    std::atomic<std::uint64_t> queued{},sent{},received{},duplicate{},rejected{},full{};
    void Link(nr_enemy::Link link){AcquireSRWLockExclusive(&lock_);if(!link.Same(link_)||link.host!=link_.host){outgoing_={};count_=0;seen_={};}link_=link;ReleaseSRWLockExclusive(&lock_);}
    bool Queue(Event event,Clock now,const nr_enemy::Link* expected=nullptr,std::uint64_t* assigned=nullptr){
        if(!TryAcquireSRWLockExclusive(&lock_)){++full;return false;}
        event.host=link_.host;event.hostBoot=link_.hostBoot;event.joinBoot=link_.joinBoot;event.run=link_.run;event.encounter=link_.encounter;event.serial=serial_+1;event.at=now;
        bool ok=false;
        if(link_.Fresh(now)&&(!expected||(link_.Same(*expected)&&link_.host==expected->host))&&Valid(event)){
            Event* chosen=nullptr;
            for(auto& slot:outgoing_){
                if((event.kind==Kind::Hold||event.kind==Kind::Down)&&slot.kind==event.kind&&slot.request==event.request){chosen=&slot;break;}
                if((event.kind==Kind::WaveMarker||event.kind==Kind::Defeat)&&slot.kind==event.kind){chosen=&slot;break;}
                if(!chosen&&(!slot.serial||now<slot.at||now-slot.at>LifeMs))chosen=&slot;
            }
            if(chosen){*chosen=event;serial_=event.serial;if(assigned)*assigned=event.serial;ok=true;}
        }
        ReleaseSRWLockExclusive(&lock_);if(ok)++queued;else ++full;return ok;
    }
    template<class Mac,class Send> void SendAll(Clock now,Mac&& mac,Send&& send){
        std::array<Event,96> snapshot;nr_enemy::Link link;AcquireSRWLockShared(&lock_);snapshot=outgoing_;link=link_;ReleaseSRWLockShared(&lock_);
        if(!link.Fresh(now))return;
        for(auto& e:snapshot){if(!e.serial||now<e.at||now-e.at>LifeMs)continue;e.age=static_cast<unsigned>(now-e.at);const auto b=Encode(e);const auto sig=mac(b);
            std::array<std::uint8_t,WireBytes> wire{};std::copy(b.begin(),b.end(),wire.begin());std::copy(sig.begin(),sig.end(),wire.begin()+PayloadBytes);if(send(wire))++sent;}
    }
    bool Receive(const Event& event,Clock now){
        AcquireSRWLockExclusive(&lock_);bool ok=false;
        if(!Valid(event)||!Fits(event)||event.host==link_.host||!link_.Fresh(now))++rejected;
        else if(seen_.Seen(event.serial))++duplicate;
        else if(count_==incoming_.size())++full; // retry remains eligible
        else {incoming_[count_]=event;incoming_[count_++].at=now;seen_.Mark(event.serial);++received;ok=true;}
        ReleaseSRWLockExclusive(&lock_);return ok;
    }
    unsigned Drain(std::array<Event,96>& out){AcquireSRWLockExclusive(&lock_);const auto n=count_;std::copy_n(incoming_.begin(),n,out.begin());count_=0;ReleaseSRWLockExclusive(&lock_);return n;}
    bool Current(const Event& e,Clock now){AcquireSRWLockShared(&lock_);const bool ok=Fits(e)&&e.host!=link_.host&&link_.Fresh(now);ReleaseSRWLockShared(&lock_);return ok;}
    std::string Json()const{return "{\"queued\":"+std::to_string(queued.load())+",\"sent\":"+std::to_string(sent.load())+",\"received\":"+std::to_string(received.load())+",\"duplicates\":"+std::to_string(duplicate.load())+",\"rejected\":"+std::to_string(rejected.load())+",\"full\":"+std::to_string(full.load())+"}";}
};
inline Channel channel;
}
