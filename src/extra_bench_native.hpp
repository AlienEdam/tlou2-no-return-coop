#pragma once
#include "extra_bench_landing.hpp"
#include "partner_bench_native.hpp"

namespace standalone::bench::extra {
namespace api=retail::extra_bench;
struct Stock {
    Game& game;
    bool Live(Token t)const{return t&&ident::Resolve(t)&&game.Lookup(t.id)==ident::Resolve(t);}
    bool Gone(Token t)const{
        Id present{};
        return !Live(t)&&game.Invoke(pin::Exists,{t.id},present)&&!present;
    }
    bool State(Id id,Id& value)const{return game.Invoke(api::State,{id},value)&&value;}
    bool Read(const pin_match::Pin& call,std::initializer_list<Id> args,Pose& value)const{
        Id ptr{};
        if(!game.Invoke(call,args,ptr)||!ptr)return false;
        // Stock returns a temporary BoundFrame. Copy before any other VM call.
        Frame frame(Pose{});
        if(!mem::Read(ptr,frame)||frame.parent||!native_join::ValidBody(frame.world))return false;
        value=frame.world;
        return true;
    }
    bool Snapshot(Id id,const Binding& b,std::array<Pose,Binding::Count>& p)const{
        return Live(b.bench)&&Live(b.tools)&&Live(b.lights)&&
            Read(api::ReadSpawner,{id,1},p[Binding::Spawner])&&
            Read(api::ReadSaved,{Sid("approach-point-loc"),id},p[Binding::Saved])&&
            Read(api::ReadObject,{id},p[Binding::Interaction])&&
            Read(api::ReadObject,{b.toolId},p[Binding::Tools])&&
            Read(api::ReadObject,{b.lightId},p[Binding::Lights]);
    }
    bool Bind(const Layout& p,Binding& b)const{
        Id state{};
        b={};b.bench=ident::BodyOf(game.Lookup(p.bench));
        if(!Live(b.bench)||!State(p.bench,state)||(state!=Sid("wait-for-player")&&state!=Sid("unavailable"))||
           !game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},b.toolId)||!b.toolId||
           !game.Invoke(api::Tag,{Sid("lights-parent"),p.bench},b.lightId)||b.lightId!=Sid("workbench-light-parent-1"))return false;
        b.tools=ident::BodyOf(game.Lookup(b.toolId));b.lights=ident::BodyOf(game.Lookup(b.lightId));
        return b.bench!=b.tools&&b.bench!=b.lights&&b.tools!=b.lights&&Snapshot(p.bench,b,b.original)&&
            Distance(p.original,b.original[Binding::Saved])<.015f&&Distance(p.original,b.original[Binding::Spawner])<.015f&&
            Distance(p.original,b.original[Binding::Interaction])<.2f&&
            equipment::Packages{}.Loaded("t2r-hub-workbench");
    }
    Id Spawn(const Pose& pose)const{
        Id id{};Frame frame(pose);
        if(!game.Invoke(api::Spawn,{Sid("t2r-hub-workbench"),Sid("SimpleObject"),reinterpret_cast<Id>(&frame),
            reinterpret_cast<Id>("coop-extra-workbench"),1,0,0,0,0},id))return 0;
        return id;
    }
    Outcome Check(Id id,Token& token,const Pose& pose,Pose& read)const{
        Id present{};
        if(!game.Invoke(pin::Exists,{id},present))return Outcome::Waiting;
        if(!present)return Outcome::Refused;
        const auto ptr=game.Lookup(id);
        if(!ptr)return Outcome::Waiting;
        const auto current=ident::BodyOf(ptr);
        if(!current||current.id!=id||(token&&current!=token))return Outcome::Refused;
        token=current;
        bool visible{};
        if(!Read(api::ReadObject,{id},read)||!equipment::PropVisible(ptr,visible))return Outcome::Waiting;
        return visible&&Same(read,pose)&&Live(token)?Outcome::Done:Outcome::Refused;
    }
    bool Remove(Id id,Token token)const{
        Id present{};
        if(!game.Invoke(pin::Exists,{id},present))return false;
        if(!present)return true;
        if(!token)token=ident::BodyOf(game.Lookup(id));
        if(!token||token.id!=id||!Live(token))return false;
        Id accepted{};
        return game.Invoke(pin::Kill,{id},accepted)&&accepted==1&&
            game.Invoke(pin::Exists,{id},present)&&!present;
    }
    Outcome RestorePart(const Layout& p,const Binding& b,Binding::Part part)const{
        const Token token=part==Binding::Tools?b.tools:part==Binding::Lights?b.lights:b.bench;
        const Id id=part==Binding::Tools?b.toolId:part==Binding::Lights?b.lightId:p.bench;
        const auto current=ident::BodyOf(game.Lookup(id));
        // Never write through a name into a replacement lifetime. A failed
        // lookup alone is not proof that the original was destroyed.
        if(!Live(token)){
            if(Gone(token)||(current&&current!=token&&!ident::Resolve(token)))return Outcome::Refused;
            return Outcome::Waiting;
        }
        if(current!=token)return Outcome::Waiting;
        const auto& original=b.original[part];
        Frame frame(original);Pose after{};Id result{};
        const auto address=reinterpret_cast<Id>(&frame);
        bool read=false;
        if(part==Binding::Spawner){
            game.Invoke(api::WriteSpawner,{id,address},result);
            read=Read(api::ReadSpawner,{id,1},after);
        }else if(part==Binding::Saved){
            game.Invoke(api::WriteSaved,{Sid("approach-point-loc"),address,id},result);
            read=Read(api::ReadSaved,{Sid("approach-point-loc"),id},after);
        }else{
            game.Place(id,original);
            read=Read(api::ReadObject,{id},after);
        }
        return read&&Same(after,original)&&Live(token)&&game.Lookup(id)==ident::Resolve(token)?
            Outcome::Done:Outcome::Waiting;
    }
    bool Move(const Layout& p,const Binding& b)const{
        Id value{},before{},after{},tool{},light{};
        if(!Live(b.bench)||!Live(b.tools)||!Live(b.lights)||
           game.Lookup(p.bench)!=ident::Resolve(b.bench)||game.Lookup(b.lightId)!=ident::Resolve(b.lights)||
           !game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},tool)||tool!=b.toolId||
           !game.Invoke(api::Tag,{Sid("lights-parent"),p.bench},light)||light!=b.lightId||
           !game.Invoke(api::Prompt,{p.bench},before)||before>1)return false;
        auto desired=b.original;
        for(auto& point:desired)point=Shift(point,b.original[Binding::Saved],p.approach);
        Frame spawner(desired[Binding::Spawner]),saved(desired[Binding::Saved]);
        if(!game.Invoke(api::WriteSpawner,{p.bench,reinterpret_cast<Id>(&spawner)},value)||
           !game.Invoke(api::WriteSaved,{Sid("approach-point-loc"),reinterpret_cast<Id>(&saved),p.bench},value)||
           !game.Place(p.bench,desired[Binding::Interaction])||
           !Live(b.tools)||!game.Place(b.toolId,desired[Binding::Tools])||
           !Live(b.lights)||!game.Place(b.lightId,desired[Binding::Lights]))return false;
        std::array<Pose,Binding::Count> check{};
        if(!Snapshot(p.bench,b,check)||!game.Invoke(api::Prompt,{p.bench},after)||after!=before)return false;
        for(unsigned i=0;i<Binding::Count;++i)if(!Same(check[i],desired[i]))return false;
        return true;
    }
};
struct Floor {
    Game& game;
    encounter_spawn::Game physics;
    inline static encounter_spawn::Game::RescuePath path{};
    inline static enemy_ping_hud::CastTicket ground{};
    inline static bool testingBody{};
    float Width(mem::Handle h)const{
        if(!encounter_spawn::available||!partner_collision::native::installed)return 0;
        const auto actor=mem::Resolve(h);
        if(!actor||mem::Seat(0)!=h)return 0;
        const auto width=partner_collision::native::OwnerWidth(actor,h);
        return partner_collision::HasWidth(width)?partner_collision::Metres(width):0;
    }
    bool Project(const Pose& sample,Pose& out)const{
        encounter_spawn::Point nav{};
        if(!physics.Project(encounter_spawn::Boss,{sample.v[0],sample.v[1],sample.v[2]},nav)||
           std::abs(nav.y-sample.v[1])>.25f||std::abs(nav.x-sample.v[0])>.025f||
           std::abs(nav.z-sample.v[2])>.025f)return false;
        out=sample;out.v[0]=nav.x;out.v[1]=nav.y;out.v[2]=nav.z;
        return true;
    }
    bool Probe(const Pose& p){
        const encounter_spawn::Point at{p.v[0],p.v[1],p.v[2]};
        testingBody=false;
        return physics.CastGround({at.x,at.y+.35f,at.z},{at.x,at.y-.45f,at.z},Sid("player"),ground);
    }
    Outcome Poll(Pose& p){
        if(testingBody){
            const auto body=physics.PollRescue(path);
            if(body==encounter_spawn::Clearance::Pending)return Outcome::Waiting;
            return body==encounter_spawn::Clearance::Clear?Outcome::Done:Outcome::Refused;
        }
        float fraction{};Id object{};
        const auto result=physics.GroundHit(ground,fraction,object);
        if(result==enemy_ping_hud::PhysicsPhase::Waiting)return Outcome::Waiting;
        if(result!=enemy_ping_hud::PhysicsPhase::Previous)return Outcome::Refused;
        const float offset=.35f-.80f*fraction;
        if(std::abs(offset)>.18f)return Outcome::Refused;
        p.v[1]+=offset;
        const encounter_spawn::Point at{p.v[0],p.v[1],p.v[2]};
        testingBody=physics.ProbeRescue(at,at,path);
        return testingBody?Outcome::Waiting:Outcome::Refused;
    }
    bool Relocate(mem::Handle h,const Pose& goal)const{
        const auto actor=mem::Resolve(h);
        const auto token=ident::BodyOf(actor);
        if(!token||mem::Seat(0)!=h||h==mem::Seat(1)||owner.Busy()||mem::Paused()||
           !partner_collision::native::Unattached(actor)||game.Lookup(token.id)!=actor||
           mem::Resolve(h)!=actor||!game.Place(token.id,goal))return false;
        Pose read{};
        return mem::Seat(0)==h&&mem::Resolve(h)==actor&&partner_backpack::ReadBoundWorld(actor,read)&&Same(read,goal);
    }
};
inline Table Tick(const SceneState& scene,bool connected,bool fresh,bool travel,Id ticket,Id session,mem::Handle local,
                  mem::Handle partner,const Pose& body,const native_join::Presence& peer,Id now,void* vm){
    if((!enabled&&control.Drained())||!vm||!r15_context::OwnsIdleFrame())return {};
    Game game{vm,now};Stock stock{game};
    Scene s{};
    s.now=now;s.ticket=ticket;s.session=session;s.local=local;s.player=body;s.peer=peer.body;
    s.travel=travel;s.leaving=scene.Left(control.hub);s.active=connected;s.busy=owner.Busy();
    s.room=native_join::IdentifyHub(scene.place.node,scene.place.sub);
    s.hub=scene.Hub()?scene.place.sub:control.hub;
    s.localReady=scene.Hub()&&local==mem::Seat(0)&&mem::Resolve(local)&&native_join::ValidBody(body);
    if(connected&&fresh&&s.localReady&&peer.bodyReady&&local!=partner&&partner==mem::Seat(1)){
        const auto ptr=mem::Resolve(partner);
        s.ready=ptr&&partner_backpack::ReadBoundWorld(ptr,s.copy)&&
            mem::Resolve(partner)==ptr&&mem::Seat(0)==local&&mem::Seat(1)==partner;
        s.remote=peer.table;s.guest=!peer.client;
    }
    static Landing landing;
    Floor floor{game,encounter_spawn::Game(vm)};
    if(!connected||travel||s.leaving||!enabled)landing={};
    else if(s.localReady&&session&&ticket&&control.Drained()){
        if(landing.Step(s,Plan(s.room),floor))s.ready=false;
    }
    control.Step(s,stock);
    if(!enabled||!connected||travel||!s.localReady||control.session!=session||control.hub!=s.hub)return {};
    auto signal=control.offer;signal.until=now+native_join::ReplicaReportMs;
    return signal;
}
}
