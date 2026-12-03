#pragma once
#include "src/player_throw_native.hpp"
#include "tests_player_shot_visual.hpp"
#include "tests_player_throw_launch_samples.hpp"
#include <stdexcept>

namespace player_throw_native_tests {
namespace t=standalone::player_throw_native;
namespace s=standalone::player_shots;
namespace fixture=player_shot_visual_tests;
#include "tests_player_throw_flight.inl"
inline void Run(){
    using fixture::Need;
    using Res=s::Presentation;
    using t::Ptr;
    for(bool host:{true,false}){
        fixture::Scene f;fixture::Body bottle(861,29);const auto now=GetTickCount64();
        const auto ctx=fixture::Start(f,host,now);
        // Two real Vestige owner vectors. The destination below is a fixture value;
        // the saved launch messages printed origin and velocity only.
        const auto& recorded=host?recorded_molotov_launches::Host:recorded_molotov_launches::Guest;
        const auto& origin=recorded.origin;
        const auto& vel=recorded.velocity;
        const s::Vec aim{origin[0]+2,origin[1],origin[2]+7};
        const s::Vec bodyOrigin{origin[0],origin[1]-.08f,origin[2]};
        const t::Pose pose{{bodyOrigin[0],bodyOrigin[1],bodyOrigin[2],1.f,0.f,.70710677f,0.f,.70710677f}};
        unsigned allocated{},bound{},sent{};s::Event launch;
        auto spawn=[&]{++allocated;return bottle.p();};
        auto bind=[&](const t::Capture& c,Ptr obj,t::Id){
            ++bound;return obj==bottle.p()&&t::ident::Resolve(c.shooter)==f.local.p();
        };
        auto world=[&](Ptr obj,t::Pose& out){out=pose;return obj==bottle.p();};
        auto publish=[&](const s::Context& scope,const s::Event& e,t::Id at){
            ++sent;launch=e;return s::channel.Publish(scope,e,at);
        };
        t::HandRelease hand{t::Source(f.local.p(),now),f.gun.p()};
        const auto notify=[&]{return t::CompleteHand(hand,f.local.p(),f.gun.p(),origin.data(),aim.data(),vel.data(),now,publish,world);};
        Need(!notify()&&!sent,"the buddy callback, aiming and equipped bottle alone cannot emit a launch");
        Need(!t::AllocateHand(hand,now,[]{return Ptr{};},bind)&&!notify()&&!bound,"failed native object creation cannot emit a throw");
        Need(t::AllocateHand(hand,now,spawn,bind)==bottle.p()&&bound==1,"actual local hand allocation is registered before launch physics");
        Need(notify()&&!notify()&&sent==1&&allocated==1&&launch.objectId&&launch.kind==s::Kind::Throw&&launch.cue==s::MolotovItem,
             "one physical bottle produces one owner event even when the buddy notice is repeated");
        const auto transmitted=fixture::Sent(now);
        Need(transmitted.size()==1&&transmitted.front()==launch&&launch.start==bodyOrigin&&launch.destination==aim&&launch.direction==vel&&
             launch.rotation==std::array<float,4>{0.f,.70710677f,0.f,.70710677f},"signed launch retains actual body, original aim, rotation and launch velocity in both roles");
        t::HandRelease peer{t::Source(f.peer.p(),now),f.gun.p()};
        Need(!t::AllocateHand(peer,now,spawn,bind)&&allocated==1&&bound==1,"remote animation's hand allocator does not create a second bottle");
        auto captured=t::BeforeFactory(t::Bottle,f.local.p(),origin.data(),aim.data(),vel.data(),s::MolotovItem,now);
        Need(captured&&captured.event.objectId!=launch.objectId&&captured.event.direction==vel,
             "distinct local generic throws get distinct identities irrespective of spatial overlap");
        Need(!t::Observed(captured,0,now,false,bind,publish,world)&&sent==1,"generic constructor must return a real body");
        Need(t::Observed(captured,bottle.p(),now,false,bind,publish,world)&&bound==2&&sent==2,"generic local path emits after physically allocating");
        auto remote=t::BeforeFactory(t::Bottle,f.peer.p(),origin.data(),aim.data(),vel.data(),s::MolotovItem,now);
        Need(remote&&remote.suppress,"ordinary remote factory cannot copy the animation launch");
        Need(!t::BeforeFactory(t::Bottle,f.peer.p(),nullptr,nullptr,nullptr,13,now),"unrelated item classes keep their native path");
        for(const auto item:{s::MolotovItem,s::SmokeBombItem,s::StunBombItem,s::PipeBombItem}){
            const auto source=t::BeforeFactory(t::Bottle,f.local.p(),origin.data(),aim.data(),vel.data(),item,now);
            const auto copy=t::BeforeFactory(t::Bottle,f.peer.p(),origin.data(),aim.data(),vel.data(),item,now);
            Need(source&&!source.suppress&&source.event.cue==item&&s::ReadyForWire(source.event)&&
                copy&&copy.suppress&&copy.event.cue==item,"owner and remote factory use the same verified item class in both roles");
        }
        remote.suppress=false;remote.network=true;remote.event=launch;
        t::receiver=&remote;
        const auto nested=t::BeforeFactory(t::Bottle,f.peer.p(),origin.data(),aim.data(),vel.data(),s::MolotovItem,now);
        t::receiver=nullptr;
        Need(nested.network&&!nested.suppress&&nested.event.objectId==launch.objectId,"only the matching signed receiver may enter the physical factory");
        unsigned attempts{},settings{};bool anchor=false,physics=false;
        auto ready=[&](Ptr owner,const s::Event& event){return anchor&&owner==f.peer.p()&&event==launch;};
        auto make=[&](const s::Event& event,Ptr owner,t::Capture& proof){
            ++attempts;return event==launch&&owner==f.peer.p()&&proof.network?bottle.p():Ptr{};
        };
        auto set=[&](Ptr obj,const s::Event& e){++settings;return physics&&obj==bottle.p()&&e==launch?Res::Played:Res::Pending;};
        s::SoundAttempt attempt{};
        Need(t::Submit(launch,remote,attempt,now,ready,make,set)==Res::Pending&&!attempts,"missing partner origin is retried before creating anything");
        anchor=true;
        Need(t::Submit(launch,remote,attempt,now,ready,make,set)==Res::Pending&&attempts==1&&settings==1,"absent physics retains the exact allocated projectile");
        physics=true;
        Need(t::Submit(launch,remote,attempt,now,ready,make,set)==Res::Played&&attempts==1&&settings==2,
             "late physics updates the same object without another spawn");
        Need(t::Submit(launch,remote,attempt,now,ready,make,set)==Res::Played&&settings==2&&attempts==1,"duplicate dispatch cannot reset flight");
        s::SoundAttempt failed{};unsigned rejected{};
        auto bad=[&](const auto&,Ptr,auto&){++rejected;return Ptr{};};
        Need(t::Submit(launch,remote,failed,now,ready,bad,set)==Res::Dropped&&t::Submit(launch,remote,failed,now,ready,bad,set)==Res::Dropped&&rejected==1,
             "an attempted factory with an unknown final allocation cannot be repeated");
        fixture::Set(bottle.p(),0x94,30u);
        Need(t::Submit(launch,remote,attempt,now,ready,make,set)==Res::Dropped&&settings==2&&attempts==1,"a reused body slot cannot receive an earlier impulse");
        auto changed=ctx;changed.place.sub++;s::channel.SetContext(changed,now);
        Need(t::Submit(launch,remote,attempt,now,ready,make,set)==Res::Dropped,"a different room drops the old bottle");
        s::channel.SetContext({},now);
    }
    Flight();
}
}
