#pragma once
#include "encounter_spawn.hpp"
#include "enemy_ping_hud.hpp"
#include "partner_collision_native.hpp"
#include "retail_pins.hpp"

namespace standalone::encounter_spawn {
namespace physics=enemy_ping_hud;
namespace mem=native_join::native;
inline bool available{};
inline bool Verify(Id image){
    for(auto pin:{retail::spawn::spawnPosition,retail::spawn::spawnRotation,retail::spawn::spawnFrame,retail::spawn::spawnMesh,
                  retail::spawn::spawnProject,retail::spawn::spawnTagged,retail::spawn::spawnUnobstructed,retail::spawn::spawnHitFraction})
        if(!pin_match::Matches(image,pin))return false;
    for(auto pin:{encounter_join_pin::DarrayAt,encounter_join_pin::DarrayCount,encounter_join_pin::ObjectLocator,
                  encounter_join_pin::SpawnerLocator})
        if(!pin_match::Matches(image,{pin.name,pin.rva,pin.length,pin.fingerprint}))return false;
    for(auto n:{physics::retail::Vector,physics::retail::Cast,physics::retail::Frame,physics::retail::Hit})
        if(!tw_player_inputs::detail::Matches(image,physics::retail::Bindings[n].entry))return false;
    return true;
}
class Game {
    void* vm_;
    static constexpr Id Float(float f){return std::bit_cast<unsigned>(f);}
    bool Call(Id rva,std::initializer_list<Id> args,Id& result)const{
        alignas(16) Id out[2]{};
        const auto fn=reinterpret_cast<nr_enemy::Native>(mem::game+rva);
        if(!nr_enemy::GuardedNative(fn,out,args.size(),args.begin(),vm_))return false;
        result=out[0];return true;
    }
    Id Value(Id rva,std::initializer_list<Id> args)const{
        Id v{};Call(rva,args,v);return v;
    }
    bool Position(Id frame,Point& p)const{
        return frame&&mem::Read(Value(retail::spawn::spawnPosition.rva,{frame}),p)&&Valid(p);
    }
    Id Frame(Point point,Id rotation=0)const{
        const auto v=Value(physics::retail::Bindings[physics::retail::Vector].entry.rva,
                           {Float(point.x),Float(point.y),Float(point.z),Float(1),0});
        return v?Value(retail::spawn::spawnFrame.rva,{v,rotation,0,0,0}):0;
    }
    Id Locator(Id marker)const{
        return marker==Boss?Value(encounter_join_pin::ObjectLocator.rva,{Sid("player")}):
            Value(encounter_join_pin::SpawnerLocator.rva,{marker,1});
    }
    template<class Visit> bool Markers(Id group,Visit visit)const{
        Id count{};
        if(!group||!Call(encounter_join_pin::DarrayCount.rva,{group},count)||count>encounter_join::MaxSpawners)return false;
        for(unsigned i=0;i<count;++i){
            encounter_start::Box box{};
            if(!mem::Read(Value(encounter_join_pin::DarrayAt.rva,{group,i}),box)||
               (box.tag!=7&&box.tag!=5&&box.tag!=4)||!box.payload)return false;
            visit(box.payload);
        }
        return true;
    }
    bool Cast(unsigned pool,Id from,Id to,float radius,Id ignore,unsigned& ticket)const{
        physics::RayPool before{},after{};Id number{};
        if(!from||!to||!physics::Game::ReadPool(false,before)||before.current!=pool||before.count>=200||
           !Call(physics::retail::Bindings[physics::retail::Cast].entry.rva,
                 {from,to,Float(radius),ignore,0x107},number)||
           !physics::Game::ReadPool(false,after)||!physics::OwnsNewTicket(before,after,number))return false;
        ticket=static_cast<unsigned>(number);return true;
    }
public:
    explicit Game(void* vm):vm_(vm){}
    // Sample one vertical collision ray at the measured point. The pool flips
    // between submission and readback, and may be recycled two frames later.
    bool CastGround(Point top,Point bottom,Id ignore,physics::CastTicket& ticket)const{
        physics::RayPool pool{};
        if(!Call(physics::retail::Bindings[physics::retail::Frame].entry.rva,{},ticket.frame)||!physics::Game::ReadPool(false,pool))return false;
        ticket.pool=pool.current;
        return Cast(pool.current,Frame(top),Frame(bottom),0,ignore,ticket.number);
    }
    physics::PhysicsPhase GroundHit(const physics::CastTicket& ticket,float& fraction,Id& entity)const{
        physics::RayPool previous{};Id frame{},empty{},value{};
        if(!Call(physics::retail::Bindings[physics::retail::Frame].entry.rva,{},frame)||
           !physics::Game::ReadPool(true,previous))return physics::PhysicsPhase::Expired;
        const auto phase=physics::Phase(ticket,frame,previous.current);
        if(phase!=physics::PhysicsPhase::Previous)return phase;
        if(!nr_runner::RayInPreviousFrame(ticket.pool,previous.current,ticket.number,previous.first,previous.count)||
           !Call(retail::spawn::spawnUnobstructed.rva,{ticket.number},empty)||empty||
           !Call(physics::retail::Bindings[physics::retail::Hit].entry.rva,{ticket.number},entity)||
           !Call(retail::spawn::spawnHitFraction.rva,{ticket.number},value))return physics::PhysicsPhase::Expired;
        fraction=std::bit_cast<float>(static_cast<unsigned>(value));
        return std::isfinite(fraction)&&fraction>=0&&fraction<=1?phase:physics::PhysicsPhase::Expired;
    }
    mem::Handle Owner()const{return mem::Seat(0);}
    Id ObservationFrame(Point p)const{return Valid(p)?Frame(p):0;}
    bool PlayerPoint(Point& p)const{return Position(Locator(Boss),p);}
    bool MarkerPoint(Id marker,Point& p)const{return Position(Locator(marker),p);}
    template<class Match> Id FindMarker(Id group,Match match)const{
        Id selected{};
        const bool valid=Markers(group,[&](Id id){if(match(id))selected=id;});
        return valid?selected:0;
    }
    template<class Match> Id FindCheckpoint(Match match,Point& point)const{
        const auto list=Value(retail::spawn::spawnTagged.rva,{Sid("rogue-player-spawner"),0,0,0});
        Id selected{};
        const bool valid=Markers(list,[&](Id id){
            Point p{};
            if(!selected&&MarkerPoint(id,p)&&match(p)){selected=id;point=p;}
        });
        return valid?selected:0;
    }
    bool BuddyPoint(Id group,Point anchor,Point& best)const{
        if(group==Sid("player-spawn-points-defense"))return MarkerPoint(Sid("def-buddy-spawn-1"),best);
        if(group!=Boss)return false;
        const auto list=Value(retail::spawn::spawnTagged.rva,{Sid("buddy-spawner"),0,0,0});
        bool found=false;
        return Markers(list,[&](Id id){
            Point p{};
            if(MarkerPoint(id,p)&&Beside(anchor,p)&&(!found||Flat(anchor,p)<Flat(anchor,best))){found=true;best=p;}
        })&&found;
    }
    Id Project(Id marker,Point desired,Point& floor)const{
        const auto anchor=Locator(marker);
        const auto rotation=anchor?Value(retail::spawn::spawnRotation.rva,{anchor}):0;
        const auto mesh=Value(retail::spawn::spawnMesh.rva,{});
        if(!rotation||!mesh)return 0;
        const auto frame=Frame(desired,rotation);
        // Retail buddy query, with the failure flag set. A missed polygon returns null.
        const auto nav=frame?Value(retail::spawn::spawnProject.rva,{frame,Float(1),Float(2),Float(1),1,mesh}):0;
        return Position(nav,floor)?nav:0;
    }
    struct RescuePath {
        physics::CastTicket ticket{};
        std::array<unsigned,4> rays{};
        const char* refusal{};
    };
    // Sweep the rescuer's width from feet to shoulders and test the whole
    // standing volume at the destination. Every hit blocks this move.
    bool ProbeRescue(Point from,Point to,RescuePath& path,Id ignore=Sid("player"))const{
        namespace collision=partner_collision::native;
        const auto seat=Owner();const auto actor=mem::Resolve(seat);
        Id controller{};float width{};
        physics::RayPool pool{};
        if(!available||!Valid(from)||!Valid(to)||!collision::installed||!actor||
           !mem::Read(actor+0x50c0,controller)||!collision::Typed(controller,actor,seat)||
           !collision::Width(controller,width)||!physics::Game::ReadPool(false,pool)||pool.count>196||
           !Call(physics::retail::Bindings[physics::retail::Frame].entry.rva,{},path.ticket.frame))return false;
        path.ticket.pool=pool.current;
        const float radius=(std::max)(width+.03f,.48f);
        const float low=radius+.035f, high=(std::max)(2.05f-radius,low+.01f);
        const auto at=[&](Point p,float h){p.y+=h;return Frame(p);};
        if(!Cast(pool.current,at(to,low),at(to,high),radius,ignore,path.rays[0]))return false;
        for(unsigned i=0;i<3;++i){
            const float h=std::lerp(low,high,.5f*i);
            if(!Cast(pool.current,at(from,h),at(to,h+.001f),radius,ignore,path.rays[i+1]))return false;
        }
        return true;
    }
    Clearance PollRescue(RescuePath& path)const{
        const auto blocked=[&](const char* reason){path.refusal=reason;return Clearance::Blocked;};
        path.refusal=nullptr;
        physics::RayPool previous{};Id frame{};
        if(!Call(physics::retail::Bindings[physics::retail::Frame].entry.rva,{},frame)||
           !physics::Game::ReadPool(true,previous))return blocked("rescue physics frame or pool unavailable");
        const auto phase=physics::Phase(path.ticket,frame,previous.current);
        if(phase==physics::PhysicsPhase::Waiting)return Clearance::Pending;
        if(phase!=physics::PhysicsPhase::Previous)return blocked("rescue path probe frame expired");
        for(unsigned i=0;i<path.rays.size();++i){
            const auto n=path.rays[i];
            Id empty{};
            if(!nr_runner::RayInPreviousFrame(path.ticket.pool,previous.current,n,previous.first,previous.count))
                return blocked("rescue path probe outside previous pool");
            if(!Call(retail::spawn::spawnUnobstructed.rva,{n},empty)||empty>1)
                return blocked("rescue path probe result unavailable");
            if(!empty)return blocked(i?"rescue helper sweep obstructed":"rescue destination obstructed");
        }
        return Clearance::Clear;
    }
    bool Probe(Point anchor,Point floor,Casts& c)const{
        namespace collision=partner_collision::native;
        const auto owner=Owner();const auto actor=mem::Resolve(owner);
        Id controller{};float width{};
        if(!collision::installed||!actor||!mem::Read(actor+0x50c0,controller)||!collision::Typed(controller,actor,owner)||
           !collision::Width(controller,width))return false;
        const float radius=(std::max)(.48f,width+.02f);
        if(Flat(anchor,floor)<(radius+.55f)*(radius+.55f))return false;
        physics::RayPool pool{};
        if(!Call(physics::retail::Bindings[physics::retail::Frame].entry.rva,{},c.frame)||
           !physics::Game::ReadPool(false,pool)||pool.count>198)return false;
        c.pool=pool.current;
        const Id bodyFrom=Frame({floor.x,floor.y+radius+.03f,floor.z});
        const Id bodyTo=Frame({floor.x,floor.y+(std::max)(2.05f-radius,radius+.04f),floor.z});
        if(!Cast(c.pool,bodyFrom,bodyTo,radius,Sid("player"),c.body))return false;
        return Cast(c.pool,Frame({floor.x,floor.y+.95f,floor.z}),Frame({anchor.x,anchor.y+.95f,anchor.z}),
                    .12f,Sid("player"),c.path);
    }
    Clearance Poll(Casts c,Point floor,Point anchor)const{
        physics::RayPool previous{};Id frame{};
        if(!Call(physics::retail::Bindings[physics::retail::Frame].entry.rva,{},frame)||
           !physics::Game::ReadPool(true,previous))return Clearance::Blocked;
        const auto phase=physics::Phase({c.frame,c.pool},frame,previous.current);
        if(phase==physics::PhysicsPhase::Waiting)return Clearance::Pending;
        if(phase!=physics::PhysicsPhase::Previous)return Clearance::Blocked;
        for(auto n:{c.body,c.path}){
            Id empty{};
            if(!nr_runner::RayInPreviousFrame(c.pool,previous.current,n,previous.first,previous.count)||
               !Call(retail::spawn::spawnUnobstructed.rva,{n},empty))return Clearance::Blocked;
            if(empty==1)continue;
            if(n==c.body||empty)return Clearance::Blocked;
            const auto lease=animation::publishedBinding.load();
            const auto seat=mem::Seat(1);const auto actor=mem::Resolve(seat);
            Id hit{},replica{},fraction{};Point at{};
            if(!lease||lease->partner!=seat||lease->local!=Owner()||!actor||!mem::Read(actor+0xc0,replica)||
               !Call(physics::retail::Bindings[physics::retail::Hit].entry.rva,{n},hit)||!hit||hit!=replica||
               !Position(Value(encounter_join_pin::ObjectLocator.rva,{hit}),at)||
               !Call(retail::spawn::spawnHitFraction.rva,{n},fraction)||mem::Resolve(seat)!=actor||
               !AnchorContact(floor,anchor,at,std::bit_cast<float>(static_cast<unsigned>(fraction))))return Clearance::Blocked;
        }
        return Clearance::Clear;
    }
};
inline bool Event(Id* out,std::span<const Id> args,void* vm){
    const Id cmd=args[0];
    if(cmd!=Begin&&cmd!=Anchor&&cmd!=Landing)return false;
    *out=0;
    if(!available||!native_join::shared.actorAllowed||native_join::practiceProfile)return true;
    const auto place=actors::CurrentPlace(native_join::Scene::Encounter);
    const auto now=GetTickCount64();
    std::lock_guard guard(mutex);
    if(!place.start||place.start!=state.scope.seq||!place.node||!place.sub)return true;
    Game game(vm);const Place p{place.node,place.sub};
    if(cmd==Begin){
        if(args.size()==3&&(args[1]==Boss||encounter_join::IsSpawnGroup(args[1])))
            *out=state.Open(now,p,args[1],args[2],game);
    }else if(args.size()==2&&state.Current(args[1],p,now,game))
        *out=cmd==Anchor?state.Resolve(game):state.PlaceGuest(game);
    return true;
}
inline Id Sync(const encounter_join::Session& session,bool admitted,Id now){
    std::lock_guard guard(mutex);
    return state.Sync(session,admitted,now);
}
}
