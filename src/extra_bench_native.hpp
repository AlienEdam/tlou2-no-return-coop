#pragma once
#include "extra_bench_landing.hpp"
#include "session_evidence.hpp"
#include "partner_bench_native.hpp"
#include "bench_backpack.hpp"

namespace standalone::bench::extra {
namespace api=retail::extra_bench;
struct BindingFailure {
    Id at{},bench{},state{},tool{},light{},parent{};
    std::array<Id,3> resolved{};
    const char* check{};const char* part{};
    std::array<float,3> delta{-1,-1,-1};
    bool operator==(const BindingFailure&)const=default;
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"bench\":"<<bench<<",\"state\":"<<state<<",\"tools\":"<<tool<<",\"light\":"<<light
         <<",\"expectedLight\":"<<Sid("workbench-light-parent-1")<<",\"check\":\""<<check<<"\",\"part\":\""<<(part?part:"")
         <<"\",\"parent\":"<<parent<<",\"resolvedIds\":["<<resolved[0]<<','<<resolved[1]<<','<<resolved[2]
         <<"],\"spawnerSavedInteractionMetres\":["<<delta[0]<<','<<delta[1]<<','<<delta[2]<<"]}";
    }
};
inline evidence::History<BindingFailure,32> failures;
inline BindingFailure previousFailure{};
inline Lighting lighting;
inline bool lampAllowed{};
inline void SampleBackpack(const SceneState& scene,mem::Handle player,Id now,void* vm){
    backpack.Publish(ObserveBackpack(scene,player,now,[&](Id key,Id& value){
        const auto id=Plan(native_join::IdentifyHub(scene.place.node,scene.place.sub)).bench;
        Game game{vm,now};
        const auto object=id?game.Lookup(id):0;
        return object&&game.Invoke(api::LightState,{key,id},value)&&game.Lookup(id)==object;
    }));
}
inline Lamp SampleLamp(const SceneState& scene,Id now,void* vm){
    if(!enabled||!scene.Hub()||!owner.Busy())return Lamp::Unknown;
    const auto id=Plan(native_join::IdentifyHub(scene.place.node,scene.place.sub)).bench;
    Game game{vm,now};Id value{};
    if(!id||!game.Lookup(id)||!game.Invoke(api::LightState,{Sid("light-on?"),id},value)||value>1)return Lamp::Unknown;
    return value?Lamp::On:Lamp::Off;
}
// The stock tools are animated, so their temporary object locator is not
// a placement source. Leave them in place and switch the script reference.
struct Stock {
    Game& game;
    bool Live(Token t)const{
        const auto ptr=ident::Resolve(t);
        return ptr&&game.Lookup(t.id)==ptr&&ident::Resolve(t)==ptr;
    }
    bool Gone(Token t)const{
        Id present{};
        if(!t||Live(t)||!game.Invoke(pin::Exists,{t.id},present))return false;
        if(!present)return true;
        const auto current=ident::BodyOf(game.Lookup(t.id));
        return current.id==t.id&&current!=t&&Live(current)&&!ident::Resolve(t);
    }
    bool State(Id id,Id& value)const{return game.Invoke(api::State,{id},value)&&value;}
    bool Read(const pin_match::Pin& call,std::initializer_list<Id> args,Pose& value,BindingFailure* failure=nullptr)const{
        Id ptr{};
        auto fail=[&](const char* check){if(failure)failure->check=check;return false;};
        if(!game.Invoke(call,args,ptr)||!ptr)return fail("frame lookup");
        // Stock returns a temporary BoundFrame. Copy before any other VM call.
        Frame frame(Pose{});
        if(!mem::Read(ptr,frame))return fail("frame unreadable");
        if(failure)failure->parent=frame.parent;
        if(frame.parent)return fail("parented frame");
        if(!native_join::ValidBody(frame.world))return fail("invalid frame");
        value=frame.world;
        return true;
    }
    bool LampIdle(const Lighting& l)const{
        Id state{};
        return !owner.Busy()&&Live(l.bench)&&(!l.parent||Live(l.parent))&&State(l.bench.id,state)&&
            state==Sid("wait-for-player")&&!owner.Busy()&&Live(l.bench)&&(!l.parent||Live(l.parent));
    }
    bool LampEvent(const Lighting& l,bool on)const{
        Id array{},count{},result{};
        if((on&&!l.parent)||!game.Invoke(api::Tools,{Sid("lights-darray"),l.bench.id},array)||!array||
           !game.Invoke(api::LightCount,{array},count)||!count||count>32||!LampIdle(l)||
           !game.Invoke(api::LightEvent,{on?Sid("turn-on-light"):Sid("turn-off-light"),l.bench.id},result))return false;
        Count(on?counts.lampOn:counts.lampOff);return true;
    }
    bool LampState(const Lighting& l,Id& on)const{
        return game.Invoke(api::LightState,{Sid("light-on?"),l.bench.id},on)&&Live(l.bench);
    }
    bool RestoreLampPose(const Lighting& l)const{
        Pose after{};
        return l.parent&&LampIdle(l)&&game.Place(l.parent.id,l.home)&&Live(l.parent)&&
            Read(api::ReadObject,{l.parent.id},after)&&Same(after,l.home);
    }
    bool ReturnLamp()const{return lighting.Release(*this,game.now);}
    void Illuminate(bool wanted,bool extra)const{
        auto& l=lighting;
        if(l.bench&&(!wanted||l.extra!=extra||l.releasing||!Live(l.bench)||!Live(l.parent))){
            if(!ReturnLamp())Count(counts.lampWait);
            return;
        }
        if(!wanted||owner.Busy()||control.restoring||game.now<l.next)return;
        l.next=game.now+250;
        const auto& plan=control.plan;
        if(!l.bench){
            Lighting request{};Id id{},on{};
            request.bench=ident::BodyOf(game.Lookup(plan.bench));
            if(request.bench.id!=plan.bench||!Live(request.bench)||!game.Invoke(api::Tag,{Sid("lights-parent"),plan.bench},id)||
               id!=Sid("workbench-light-parent-1"))return;
            request.parent=ident::BodyOf(game.Lookup(id));
            if(request.parent.id!=id||!LampIdle(request)||!game.Invoke(api::LightState,{Sid("light-on?"),plan.bench},on)||on)return;
            request.extra=extra;request.next=l.next;
            // Stock entry places the light parent at the interaction, even
            // on first use when the authored parent can still be elsewhere.
            Pose goal{},after{};
            if(!Read(api::ReadObject,{id},request.home)||
               !Read(api::ReadObject,{plan.bench},goal))return;
            if(extra!=control.atExtra){
                if(extra){
                    Pose saved{};
                    if(!Read(api::ReadSaved,{Sid("approach-point-loc"),plan.bench},saved)||
                       !(Distance(saved,plan.original)<.015f)||!(Distance(goal,saved)<.2f))return;
                    goal=Shift(goal,saved,plan.locator);
                }else{
                    if(request.parent!=control.group.lights||request.bench!=control.group.bench)return;
                    goal=control.group.original[Binding::Interaction];
                }
            }
            if(!native_join::ValidBody(goal)||Distance(goal,extra?plan.locator:plan.original)>.22f)return;
            request.goal=goal;
            if(!Same(goal,request.home)){
                if(!LampIdle(request))return;
                request.shifted=true;l=request;
                if(!game.Place(id,goal)||!Live(l.parent)||!Read(api::ReadObject,{id},after)||!Same(goal,after)){
                    l.releasing=true;return;
                }
            }else l=request;
        }
        // Stock local entry may have moved this parent while the same
        // remote request was suppressed. Recheck before turning it back on.
        Pose actual{};
        if(!LampIdle(l)||!Read(api::ReadObject,{l.parent.id},actual))return;
        if(!Same(actual,l.goal)){
            if(!LampIdle(l))return;
            l.shifted=true;
            if(!game.Place(l.parent.id,l.goal)||!Live(l.parent)||
               !Read(api::ReadObject,{l.parent.id},actual)||!Same(actual,l.goal))return;
        }
        Id on{};
        if(!LampIdle(l)||!LampState(l,on)||on)return;
        if(LampEvent(l,true)){l.requested=true;l.next=game.now+750;}
        else {l.releasing=true;Count(counts.lampWait);}
    }
    bool ToolIs(const Binding& b,Token expected)const{
        Id current{};
        return Live(b.bench)&&Live(expected)&&game.Invoke(api::Tools,{Sid("tools-obj"),b.bench.id},current)&&
            current==expected.id&&Live(expected)&&Live(b.bench);
    }
    bool StockSelected(const Binding& b)const{
        if(!Live(b.bench))return Gone(b.bench);
        Id selected{};
        if(!game.Invoke(api::Tools,{Sid("tools-obj"),b.bench.id},selected)||
           !selected||selected==b.kit.id||selected==b.bench.id||selected==b.lightId||
           selected==control.table)return false;
        const auto current=ident::BodyOf(game.Lookup(selected));
        return current.id==selected&&ToolIs(b,current);
    }
    bool OriginalReady(const Layout& p,Id retiredId)const{
        Binding b{};
        b.bench=ident::BodyOf(game.Lookup(p.bench));
        b.kit.id=retiredId;b.lightId=Sid("workbench-light-parent-1");
        Pose interaction{};
        return b.bench.id==p.bench&&Live(b.bench)&&Read(api::ReadObject,{p.bench},interaction)&&
            Distance(interaction,p.original)<.2f&&StockSelected(b)&&Live(b.bench);
    }
    bool Link(const Layout& p,const Binding& b,bool restore)const{
        const auto target=restore?b.tools:b.kit;
        if(ToolIs(b,target))return true;
        Id current{},answer{};
        if(!Live(b.bench)||!game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},current)||
           current!=(restore?b.kit:b.tools).id||!Writable(p,b)||!Live(b.bench)||!Live(target)||
           !game.Invoke(api::WriteTools,{Sid("tools-obj"),target.id,p.bench},answer)||!ToolIs(b,target))return false;
        Count(counts.toolsLinked);return true;
    }
    bool Furnish(const Layout& p,Id& id,Token& kit)const{
        if(id){
            if(kit&&Live(kit)){
                bool visible{};
                return equipment::PropVisible(ident::Resolve(kit),visible)&&visible;
            }
            Id exists{};
            if(!game.Invoke(pin::Exists,{id},exists))return false;
            if(!exists){kit={};id=0;return false;}
            const auto current=ident::BodyOf(game.Lookup(id));
            bool visible{};
            if(!current||current.id!=id||(kit&&kit!=current)||!Live(current)||
               !equipment::PropVisible(ident::Resolve(current),visible)||!visible)return false;
            kit=current;return true;
        }
        const auto bench=ident::BodyOf(game.Lookup(p.bench));
        Id asset{},state{};
        if(bench.id!=p.bench||!Live(bench)||!State(p.bench,state)||(state!=Sid("wait-for-player")&&state!=Sid("unavailable"))||
           !game.Invoke(api::Tag,{Sid("tools"),p.bench},asset)||asset!=Sid("gun-tools-standard")||
           !Live(bench)||owner.Busy())return false;
        Frame frame(p.locator);
        if(game.Invoke(api::Spawn,{asset,Sid("SimpleObject"),reinterpret_cast<Id>(&frame),
            reinterpret_cast<Id>("coop-extra-tools"),1,0,0,0,0},id)&&id){
            Count(counts.toolsSpawned);
            const auto spawned=ident::BodyOf(game.Lookup(id));
            if(spawned.id==id&&Live(spawned))kit=spawned;
        }
        return false;
    }
    bool Snapshot(Id id,const Binding& b,std::array<Pose,Binding::Count>& p)const{
        return Live(b.bench)&&Live(b.tools)&&Live(b.lights)&&
            Read(api::ReadSpawner,{id,1},p[Binding::Spawner])&&
            Read(api::ReadSaved,{Sid("approach-point-loc"),id},p[Binding::Saved])&&
            Read(api::ReadObject,{id},p[Binding::Interaction])&&
            ToolIs(b,b.kit)&&
            Read(api::ReadObject,{b.lightId},p[Binding::Lights]);
    }
    bool Bind(const Layout& p,Binding& b,Id kitId)const{
        if(!ReturnLamp())return false;
        BindingFailure e{};e.bench=p.bench;
        auto fail=[&](const char* check){
            e.check=check;e.tool=b.toolId;e.light=b.lightId;e.resolved={b.bench.id,b.tools.id,b.lights.id};
            if(e!=previousFailure){previousFailure=e;e.at=GetTickCount64();failures.Add(e);}
            return false;
        };
        b={};b.bench=ident::BodyOf(game.Lookup(p.bench));
        if(b.bench.id!=p.bench||!Live(b.bench))return fail("bench identity");
        if(!State(p.bench,e.state))return fail("state read");
        if(e.state!=Sid("wait-for-player")&&e.state!=Sid("unavailable"))return fail("bench state");
        if(!game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},b.toolId)||!b.toolId)return fail("tools lookup");
        if(b.toolId==kitId)return fail("extra tools selected");
        if(!game.Invoke(api::Tag,{Sid("lights-parent"),p.bench},b.lightId)||b.lightId!=Sid("workbench-light-parent-1"))
            return fail("light parent");
        b.tools=ident::BodyOf(game.Lookup(b.toolId));b.lights=ident::BodyOf(game.Lookup(b.lightId));
        if(b.bench==b.tools||b.bench==b.lights||b.tools==b.lights)return fail("duplicate identity");
        if(!Live(b.bench))return fail("bench replaced");
        if(b.tools.id!=b.toolId||!Live(b.tools))return fail("tools identity");
        if(b.lights.id!=b.lightId||!Live(b.lights))return fail("light identity");
        auto frame=[&](unsigned i,const pin_match::Pin& call,std::initializer_list<Id> args){
            e.part=Parts[i];
            if(!Read(call,args,b.original[i],&e))return fail(e.check);
            if(i<3)e.delta[i]=Distance(p.original,b.original[i]);
            return true;
        };
        if(!frame(Binding::Spawner,api::ReadSpawner,{p.bench,1})||
           !frame(Binding::Saved,api::ReadSaved,{Sid("approach-point-loc"),p.bench})||
           !frame(Binding::Interaction,api::ReadObject,{p.bench})||
           !frame(Binding::Lights,api::ReadObject,{b.lightId}))return false;
        for(unsigned i:{1u,0u,2u})if(!(e.delta[i]<(i==2?.2f:.015f))){e.part=Parts[i];return fail("distance");}
        previousFailure={};return true;
    }
    bool Ready()const{
        return equipment::Packages{}.Loaded("t2r-hub-workbench");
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
        // Never adopt an unknown lifetime for deletion.
        if(!token||token.id!=id||!Live(token))return false;
        Id accepted{};
        return game.Invoke(pin::Kill,{id},accepted)&&accepted==1&&
            game.Invoke(pin::Exists,{id},present)&&!present;
    }
    bool RetireKit(const Layout& p,Id id,Token kit)const{
        Id present{},selected{},state{};
        if(!game.Invoke(pin::Exists,{id},present))return false;
        if(!present)return true;
        if(!kit||kit.id!=id||!Live(kit)||owner.Busy()||
           !game.Invoke(pin::Exists,{p.bench},present))return false;
        if(present){
            const auto bench=ident::BodyOf(game.Lookup(p.bench));
            if(bench.id!=p.bench||!Live(bench)||!State(p.bench,state)||
               (state!=Sid("wait-for-player")&&state!=Sid("unavailable"))||
               !game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},selected)||
               !selected||selected==id||!Live(bench))return false;
        }
        Id accepted{};
        return !owner.Busy()&&Live(kit)&&game.Invoke(pin::Kill,{id},accepted)&&accepted==1&&
            game.Invoke(pin::Exists,{id},present)&&!present;
    }
    // A stock VM call can run script synchronously. Recheck ownership
    // immediately before each setter, including rollback after a partial move.
    bool Writable(const Layout& p,const Binding& b,bool restoring=false)const{
        if(owner.Busy())return false;
        if(!Live(b.bench)){
            Id present{};
            return restoring&&game.Invoke(pin::Exists,{b.bench.id},present)&&!present&&!owner.Busy();
        }
        Id state{};
        return State(p.bench,state)&&(state==Sid("wait-for-player")||state==Sid("unavailable"))&&
            !owner.Busy()&&Live(b.bench);
    }
    Outcome RestorePart(const Layout& p,const Binding& b,Binding::Part part)const{
        if(part==Binding::Lights&&!ReturnLamp())return Outcome::Waiting;
        if(part==Binding::Tools){
            if(!Live(b.bench))return Gone(b.bench)?Outcome::Refused:Outcome::Waiting;
            // Never write a replacement lifetime into the script. Stock
            // may have selected its own replacement while we were waiting.
            if(StockSelected(b))return Outcome::Done;
            return Live(b.tools)&&Link(p,b,true)?Outcome::Done:Outcome::Waiting;
        }
        if(part==Binding::Lights&&!Live(b.bench)&&Gone(b.bench)){
            Id present{};
            if(!game.Invoke(pin::Exists,{b.bench.id},present))return Outcome::Waiting;
            if(present)return Outcome::Refused;
        }
        const Token token=part==Binding::Lights?b.lights:b.bench;
        const Id id=part==Binding::Lights?b.lightId:p.bench;
        const auto current=ident::BodyOf(game.Lookup(id));
        // Never write through a name into a replacement lifetime. A failed
        // lookup alone is not proof that the original was destroyed.
        if(!Live(token)){
            if(Gone(token))return Outcome::Refused;
            return Outcome::Waiting;
        }
        if(current!=token||!Writable(p,b,true)||!Live(token))return Outcome::Waiting;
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
        if(!Live(b.bench)||!Live(b.tools)||!Live(b.lights)||!Live(b.kit)||b.kit==b.tools||b.kit==b.bench||b.kit==b.lights||
           b.kit==control.model||
           game.Lookup(p.bench)!=ident::Resolve(b.bench)||game.Lookup(b.lightId)!=ident::Resolve(b.lights)||
           !game.Invoke(api::Tools,{Sid("tools-obj"),p.bench},tool)||tool!=b.toolId||
           !game.Invoke(api::Tag,{Sid("lights-parent"),p.bench},light)||light!=b.lightId||
           !game.Invoke(api::Prompt,{p.bench},before)||before>1)return false;
        auto desired=b.original;
        for(unsigned i=0;i<Binding::Count;++i)if(i!=Binding::Tools)desired[i]=Shift(desired[i],b.original[Binding::Saved],p.locator);
        Frame spawner(desired[Binding::Spawner]),saved(desired[Binding::Saved]);
        if(!Writable(p,b)||!game.Invoke(api::WriteSpawner,{p.bench,reinterpret_cast<Id>(&spawner)},value)||
           !Writable(p,b)||!game.Invoke(api::WriteSaved,{Sid("approach-point-loc"),reinterpret_cast<Id>(&saved),p.bench},value)||
           !Writable(p,b)||!game.Place(p.bench,desired[Binding::Interaction])||
           !Link(p,b,false)||
           !Writable(p,b)||!Live(b.lights)||!game.Place(b.lightId,desired[Binding::Lights]))return false;
        std::array<Pose,Binding::Count> check{};
        if(!Snapshot(p.bench,b,check)||!game.Invoke(api::Prompt,{p.bench},after)||after!=before)return false;
        for(unsigned i=0;i<Binding::Count;++i)if(i!=Binding::Tools&&!Same(check[i],desired[i]))return false;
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
        namespace collision=partner_collision::native;
        if(!collision::installed)return 0;
        const auto actor=mem::Resolve(h);
        std::uintptr_t controller{};float radius{};
        // Read the local stock radius directly, before network quantization.
        if(!actor||mem::Seat(0)!=h||!mem::Read(actor+0x50c0,controller)||
           !collision::Typed(controller,actor,h)||!collision::Width(controller,radius)||
           mem::Seat(0)!=h||mem::Resolve(h)!=actor)return 0;
        return radius;
    }
    bool Project(const Pose& sample,Pose& out)const{
        if(!encounter_spawn::available||!partner_collision::native::installed)return false;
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
inline bool Displayable(const native_join::Presence& peer,bool busy,Id now,bool& separate,Game& game){
    Stock stock{game};
    return control.Display(peer.place.sub,peer.body,peer.bench.state.pose,busy,now,separate,stock);
}
inline void Light(bool show,Lamp lamp,Game& game){
    if(!enabled||!control.hub||!game.vm||!r15_context::OwnsIdleFrame())return;
    Stock{game}.Illuminate(lampAllowed&&show&&lamp==Lamp::On&&!control.restoring,(control.target&1)!=0);
}
inline std::atomic<bool> travelRequested{};
inline void Tick(const SceneState& scene,bool travel,bool connected,mem::Handle local,const Pose& body,Id now,void* vm){
    if(!enabled||!vm||!r15_context::OwnsIdleFrame())return;
    Game game{vm,now};Stock stock{game};
    Scene s{};
    s.now=now;s.local=local;s.player=body;s.busy=owner.Busy();s.connected=connected;
    s.travel=travelRequested.exchange(false)||travel;
    s.leaving=scene.Left(control.hub);
    s.room=native_join::IdentifyHub(scene.place.node,scene.place.sub);
    s.hub=scene.place.sub;
    s.localReady=scene.Hub()&&local==mem::Seat(0)&&mem::Resolve(local)&&native_join::ValidBody(body);
    // CurrentScene reports Loading until seat zero resolves. Use only a
    // selected phase-two task for the diagnostic, never to authorize writes.
    if(!control.hub&&!s.hub&&!local.slot&&scene.scene==native_join::Scene::Loading){
        s.room=mem::LoadedHub();
        if(s.room==Hub::Theater)s.hub=native_join::TheaterTask;
        if(s.room==Hub::Aquarium)s.hub=native_join::AquariumTask;
    }
    static Landing landing;
    Floor floor{game,encounter_spawn::Game(vm)};
    if(s.localReady&&(!control.table||landing.armed||landing.entry||landing.Changed(s)||s.leaving))
        s.measured=floor.Width(local);
    landing.Step(s,Plan(s.room),floor);
    const auto previousHub=control.hub;
    control.Step(s,stock);
    static LampReturns returns;
    const bool ready=returns.Update(previousHub,control.hub,s,lighting,stock);
    lampAllowed=ready&&s.connected&&s.localReady&&!s.travel&&!s.leaving;
}
}
