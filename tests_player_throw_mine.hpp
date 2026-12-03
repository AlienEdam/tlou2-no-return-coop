#pragma once
#include "src/player_throw_mine.hpp"
#include "tests_player_shot_visual.hpp"
namespace player_throw_mine_tests {
inline void Run(){
    namespace m=standalone::player_throw_mine;
    namespace s=standalone::player_shots;
    namespace t=standalone::player_throw_native;
    namespace f=player_shot_visual_tests;
    for(const bool host:{true,false}){
        f::Scene scene;f::Body mine(96,13);const auto now=GetTickCount64();
        f::Start(scene,host,now);
        m::Local local{t::Source(scene.local.p(),now,s::TrapMineItem),t::ident::BodyOf(scene.gun.p())};
        m::Local remote{t::Source(scene.peer.p(),now,s::TrapMineItem),local.gun};
        const s::Vec contact{4,2,3},normal{0,.8f,.6f};
        const m::Pose before{{3,3,4,1,0,.70710677f,0,.70710677f}};
        m::Pose target{{4,2.04f,3.03f,1,0,0,0,1}};
        unsigned binds{},events{};s::Event recent;
        const auto bind=[&](const s::Context& scope,m::Id number,m::Ptr p,m::Ptr owner,bool own,m::Id,m::Id cue){
            ++binds;return scope.link.host==host&&number&&p==mine.p()&&owner==scene.local.p()&&own&&cue==s::TrapMineItem;
        };
        const auto publish=[&](const s::Context&,const s::Event& e,m::Id){recent=e;++events;return true;};
        auto complete=[&](const m::Local& source,m::Ptr p,m::Id bullet){
            return m::Complete(source,p,before,target,contact,normal,.2f,bullet,now,bind,publish);
        };
        f::Need(!complete(local,0,m::Standard)&&!complete(remote,mine.p(),m::Standard)&&!complete(local,mine.p(),6)&&!events,
            "equipped, map-owned and mismatched mines cannot masquerade as genuinely deployed owner objects");
        f::Need(complete(local,mine.p(),m::Standard)&&recent.style==0&&s::ReadyForWire(recent)&&
            recent.start==contact&&recent.direction==normal&&recent.distance==.2f&&recent.destination==s::Vec{3,3,4}&&
            recent.rotation==std::array<float,4>{0,0,0,1}&&recent.surfaceRotation==std::array<float,4>{0,.70710677f,0,.70710677f},
            "settled standard mine retains the slope, authored origin, incoming hand transform and duration");
        const auto first=recent.objectId;
        f::Need(complete(local,mine.p(),m::Upgraded)&&recent.style==1&&recent.objectId!=first&&binds==2&&events==2,
            "accepted upgraded native settings remain distinct from a regular mine");
        unsigned probes{};m::Support support{};
        s::Vec hit=contact,axis=normal;m::Ptr rigid{};
        auto probe=[&](m::Ptr actor,const s::Vec& hand,s::Vec& spot,s::Vec& up,m::Ptr& body){
            ++probes;spot=hit;up=axis;body=rigid;return actor==scene.peer.p()&&hand==recent.destination;
        };
        auto retain=[&](m::Ptr body,m::Support& handle){if(body!=rigid||!rigid)return false;handle={19,4};return true;};
        f::Need(m::Ground(recent,scene.peer.p(),support,probe,retain)&&probes==0&&support==m::Support{},
            "unparented mine uses the stock world frame without inventing a rigid body");
        recent.origin=1;
        f::Need(!m::Ground(recent,scene.peer.p(),support,probe,retain),"missing observer support defers allocation");
        rigid=mine.p();hit[0]+=.21f;
        f::Need(!m::Ground(recent,scene.peer.p(),support,probe,retain),"a nearby but different collision plane cannot attach the mine");
        hit=contact;axis={0,1,0};
        f::Need(!m::Ground(recent,scene.peer.p(),support,probe,retain),"an intersecting plane with a different normal cannot attach the mine");
        axis=normal;
        f::Need(m::Ground(recent,scene.peer.p(),support,probe,retain)&&support==m::Support{19,4},
            "matching local surface and orientation retain the local rigid body's generation");
        target.v[0]+=1;
        f::Need(!complete(local,mine.p(),m::Standard)&&binds==2&&events==2,"failed native deploy transform cannot publish");
        f::Need(m::SameRotation({0,0,0,-1},{0,0,0,1})&&!m::SameRotation({0,1,0,0},{0,0,0,1}),"quaternion sign equivalence preserves floor heading");
        using Object=standalone::player_throw_impact::Object;
        Object planted;planted.ctx=local.capture.ctx;planted.projectile=t::ident::BodyOf(mine.p());planted.owner=local.capture.shooter;
        planted.item=s::TrapMineItem;planted.number=recent.objectId;planted.local=true;planted.born=now;
        std::array<m::Ptr,8> component{};
        static constexpr m::Ptr table=0x467000;
        component[0]=table;mine.Bind(f::At(component),0x10);f::Set(mine.p(),0x4a8,f::At(component));
        f::Need(m::ControlBody(f::At(component),table)==planted.projectile&&!m::ControlBody(f::At(component),table+8),
            "only the stock controller with the matching owner's back-reference identifies a planted item");
        bool claimed=false;
        const auto take=[&](const Object& row,m::Id){if(claimed||row.projectile!=planted.projectile)return false;claimed=true;return true;};
        auto foreign=planted;foreign.local=false;
        auto missing=planted;missing.item=s::SmokeBombItem;
        f::Need(!m::OnRetrieval(foreign,planted.projectile,now,take,publish)&&!m::OnRetrieval(missing,planted.projectile,now,take,publish)&&
            !m::OnRetrieval(planted,t::ident::BodyOf(scene.gun.p()),now,take,publish)&&!claimed,"other actors, similar items or an unrelated native retirement never send mine pickup");
        f::Need(m::OnRetrieval(planted,planted.projectile,now,take,publish)&&!m::OnRetrieval(planted,planted.projectile,now,take,publish)&&
            recent.kind==s::Kind::MineRemove&&recent.objectId==planted.number&&s::ReadyForWire(recent),"one completed owner pickup sends exactly one removal for its placed number");
        f::Set(mine.p(),0x94,14u);
        f::Need(!m::ControlBody(f::At(component),table),"recycled pickup process generations cannot remove a previous mine");
        s::channel.SetContext({},now);
    }
}
}
