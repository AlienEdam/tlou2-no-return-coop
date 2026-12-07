#pragma once
#include "../src/guest_combat.hpp"

namespace r31_bullet_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
constexpr std::uintptr_t Image=0x140000000ULL,Caller=standalone::retail::singleBulletDispatchCall+5;
constexpr std::uint64_t Weapon=0x226CDCF298320A8CULL;
struct Shot {
    float amount;std::uint64_t hostId;
    nr_impact::Point guestCenter,hostCenter,point,direction;
};
inline Shot Jackson(bool first){
    if(first)return {1020.f,31364,{-67.19f,.06f,109.57f},{-67.33f,.06f,109.84f},{-67.36f,1.48f,109.88f},{.35f,-.02f,-.94f}};
    return {900.f,58900,{-69.16f,.05f,135.14f},{-68.58f,.04f,136.37f},{-68.88f,1.45f,135.32f},{-1.f,-.01f,.03f}};
}
inline nr_impact::Root Root(const nr_impact::Point& center,bool turned=false){
    nr_impact::Root root;std::copy(center.begin(),center.end(),root.position.begin());
    if(turned)root.rotation={0,.70710678f,0,.70710678f};
    return root;
}
inline bool Near(float a,float b){return std::fabs(a-b)<.001f;}
struct Trigger {
    NavigationActor victim{2,88};
    alignas(16) std::array<std::uint8_t,0x88> hp{};
    h::Scope scope{};native::Handle seat{};h::Time tick{};float amount{};
    static inline thread_local Trigger* active{};
    static std::uint8_t __fastcall Stock(void*,void* target){
        auto& f=*active;
        const auto component=reinterpret_cast<std::uintptr_t>(f.hp.data());
        Check(f.victim.Address()==reinterpret_cast<std::uintptr_t>(target)&&gc::effectiveContact.Get()&&gc::effectiveContact.Get()->bulletSerial,
              "the guest's stock firearm reaction runs on the measured victim after the signed contact is queued");
        Check(!gc::CapturePrediction(f.scope,f.seat,component,f.amount,f.tick)&&!gc::CaptureDebit(f.scope,f.seat,component,f.amount,f.tick)&&
              !gc::CaptureSet(f.scope,f.seat,component,0,f.tick),"the local stock bullet retains health, hit reaction and death ownership");
        native::Write(component+0x40,0);return 73;
    }
    void Fire(const Shot& shot,gc::ProtectedCopies& copies,h::Channel& hits,h::Scope link,const NavigationActor& player,
              const nr_enemy::View& row,h::Time now){
        scope=link;seat=player.handle;tick=now;amount=shot.amount;
        const auto component=reinterpret_cast<std::uintptr_t>(hp.data());
        native::Write(victim.Address()+0xc0,row.key.id);native::Write(victim.Address()+0x610,component);
        native::Write(component,Image+gc::HealthVtable);native::Write(component+0x40,100);native::Write(component+0x4c,100);
        copies.Select(scope);copies.Remember(scope,row,gc::Identify(victim.Address()));
        alignas(16) std::array<std::uint8_t,0x140> data{};
        const auto event=reinterpret_cast<std::uintptr_t>(data.data());
        native::Write(event,Image+gc::HitEvent);native::Write(event+8,seat);native::Write(event+0x20,Weapon);
        native::Write(event+0x40,amount);native::Write(event+0x44,1u);
        native::Write(event+0x110,shot.point);native::Write(event+0x120,shot.direction);
        const auto root=[&](std::uintptr_t actor,nr_impact::Root& value){value=Root(shot.guestCenter);return actor==victim.Address();};
        const auto bullet=gc::GuestBullet(Image,Caller,event,victim.Address(),root);
        Check(bullet&&bullet.weapon==Weapon&&bullet.direction==shot.direction,"production guest sampling preserves the observed weapon and ray");
        const auto before=hits.queued.load();active=this;
        const auto answer=gc::RunContact(copies,hits,link,seat,Image,event,victim.Address(),now,Stock,false,bullet,gc::NoteBullet);
        active=nullptr;int after{};
        Check(answer==73&&native::Read(component+0x40,after)&&!after&&hits.queued==before+1,"one shot lets the native guest enemy die and produces one report");
    }
};
template<class Receive> bool Replay(const h::Event& event,const Shot& s,h::BulletApplication* observed,Receive&& receive){
    Check(event.cause==h::Cause::Bullet&&event.amount==s.amount&&event.bullet.weapon==Weapon&&event.bullet.direction==s.direction,
          "the raw firearm hit keeps its own weapon, amount and world direction over UDP");
    return h::ApplyBullet(event.bullet,Root(s.hostCenter,true),
        [](void* frame,const float* source){std::memcpy(static_cast<std::uint8_t*>(frame)+0x30,source,4*sizeof(float));return true;},
        [&](std::uintptr_t frame,const float* point){
            if(observed)observed->Geometry(frame,point);
            nr_impact::Point source{};Check(native::Read(frame+0x30,source),"the local locator contains the source of the measured ray");
            const nr_impact::Point expected{s.hostCenter[0]+s.point[2]-s.guestCenter[2],s.hostCenter[1]+s.point[1]-s.guestCenter[1],
                                            s.hostCenter[2]-s.point[0]+s.guestCenter[0]};
            for(unsigned i=0;i<3;++i)Check(Near(point[i],expected[i])&&Near(point[i]-source[i],s.direction[i]),
                "a translated, quarter-turned host enemy gets the corresponding surface point and the original world-space ray");
            const bool accepted=receive();
            if(observed)observed->returned=accepted;
            return accepted;
        });
}
inline bool Replay(const h::Event& event,const Shot& s){return Replay(event,s,nullptr,[]{return true;});}
inline void Units(){
    const auto s=Jackson(true);const auto root=Root(s.guestCenter);
    h::Event e{{1,2,3,4},7,{921,3,333,31364},s.amount,h::Cause::Bullet,0,h::CaptureBullet(Weapon,root,{s.point,s.direction})};
    Check(h::Valid(e)&&Replay(e,s),"Jackson firearm geometry and host locator agree");
    ej::Digest key{};key[5]=77;
    auto wire=h::Encode<h::BulletDatagram>(key,h::Kind::Request,e,37);
    h::Kind kind{};h::Event out{};unsigned age{};
    Check(h::Decode(key,wire,kind,out,age)&&out==e&&age==37,"the signed bullet extension binds all its measured fields");
    wire[104]^=1;
    Check(!h::Decode(key,wire,kind,out,age),"a modified direction cannot obtain a receipt");
    auto bad=e;bad.bullet.direction={0,0,0};Check(!h::Valid(bad),"a missing ray cannot infer a directional hit");
    bad=e;bad.bullet.localPoint[1]=20;Check(!h::Valid(bad),"a distant tracer endpoint cannot target this enemy");
    bad=e;bad.cause=h::Cause::Contact;Check(!h::Valid(bad),"normal damage cannot impersonate a bullet");
    bad=e;bad.bullet.weapon=0;Check(!h::Valid(bad),"an unattributed weapon cannot carry a bullet contact");
    alignas(16) std::array<std::uint8_t,0x140> data{};const auto at=reinterpret_cast<std::uintptr_t>(data.data());
    native::Write(at,Image+gc::HitEvent);native::Write(at+0x44,1u);native::Write(at+0x110,s.point);native::Write(at+0x120,s.direction);
    nr_impact::Contact c;
    Check(!gc::BulletContact(Image,Caller+1,at,c)&&gc::BulletContact(Image,Caller,at,c),"only the verified stock firearm caller supplies a bullet contact");
    native::Write(at+0x44,2u);Check(!gc::BulletContact(Image,Caller,at,c),"multi-contact events keep ordinary handling");
    unsigned calls{};
    Check(!h::ApplyBullet(e.bullet,root,[](void*,float*){return true;},[&](auto,const float*){++calls;return true;})&&!calls,
          "an uninitialized host locator cannot turn into a damage call");
}
}
