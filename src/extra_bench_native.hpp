#pragma once
#include "extra_bench.hpp"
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
        value=frame.world;value.v[3]=1;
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
            Same(p.original,b.original[Binding::Saved])&&Same(p.original,b.original[Binding::Spawner])&&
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
    bool Move(const Layout& p,const Binding& b,bool toExtra)const{
        Id value{},before{},after{},tool{};
        if(!Live(b.bench)||!Live(b.tools)||!Live(b.lights)||
           game.Lookup(p.bench)!=ident::Resolve(b.bench)||game.Lookup(b.lightId)!=ident::Resolve(b.lights)||
           !game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},tool)||tool!=b.toolId||
           !game.Invoke(api::Prompt,{p.bench},before)||before>1)return false;
        auto desired=b.original;
        if(toExtra)desired.fill(p.approach);
        Frame spawner(desired[Binding::Spawner]),saved(desired[Binding::Saved]);
        if(!game.Invoke(api::WriteSpawner,{p.bench,reinterpret_cast<Id>(&spawner)},value)||
           !game.Invoke(api::WriteSaved,{Sid("approach-point-loc"),reinterpret_cast<Id>(&saved),p.bench},value)||
           !game.Place(p.bench,desired[Binding::Interaction])||
           !game.Place(b.toolId,desired[Binding::Tools])||
           !game.Place(b.lightId,desired[Binding::Lights]))return false;
        std::array<Pose,Binding::Count> check{};
        if(!Snapshot(p.bench,b,check)||!game.Invoke(api::Prompt,{p.bench},after)||after!=before)return false;
        for(unsigned i=0;i<Binding::Count;++i)if(!Same(check[i],desired[i]))return false;
        return true;
    }
};
inline void Tick(const SceneState& scene,bool connected,bool fresh,Id ticket,mem::Handle local,
                 mem::Handle partner,const Pose& body,const native_join::Presence& peer,Id now,void* vm){
    if((!enabled&&!control.table)||!vm||!r15_context::OwnsIdleFrame())return;
    const bool leaving=scene.Left(control.hub);
    if(!control.table&&(!connected||!scene.Hub()))return;
    Game game{vm,now};Stock stock{game};
    const auto room=native_join::IdentifyHub(scene.place.node,scene.place.sub);
    // Do not treat an unreadable scene sample as a new room.
    const Id hub=scene.Hub()?scene.place.sub:control.hub;
    Scene s{now,ticket,hub,local,partner,body,{},peer.body,connected,false,leaving,owner.Busy(),room,.60f};
    if(connected&&fresh&&scene.Hub()&&peer.bodyReady&&local!=partner&&local==mem::Seat(0)&&partner==mem::Seat(1)){
        const auto ptr=mem::Resolve(partner);
        s.ready=ptr&&mem::Resolve(local)&&partner_backpack::ReadBoundWorld(ptr,s.copy)&&
            mem::Resolve(partner)==ptr&&mem::Seat(0)==local&&mem::Seat(1)==partner;
    }
    control.Step(s,stock);
}
}
