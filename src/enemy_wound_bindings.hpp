#pragma once
#include "enemy_wound_wire.hpp"
#include "enemy_wound_pins.hpp"
#include "enemies.hpp"
#include "guest_combat.hpp"

namespace standalone::enemy_wounds {
namespace mem=native_join::native;
namespace identity=r15_audio::identity;
inline Verdict CurrentBody(Pins& registry,const nr_enemy::View& row,Id epoch,Body& body,const auto& find){
    body=registry.Lookup(row.key,epoch);
    if(body.refused)return {Decision::Refused,"occurrence handle or generation changed"};
    if(!body.handle){
        // A physical fight can leave the animation source list. Resolve the live roster
        // occurrence on the script thread. A corpse must already have a recorded identity.
        if(!row.alive&&!body)return {Decision::Pending,"no original corpse binding"};
        const auto fresh=find(row.key.id);
        if(!fresh)return {Decision::Pending,"local occurrence body unavailable"};
        const auto live=identity::BodyOf(fresh.actor);
        if(!live)return {Decision::Pending,"local actor identity unreadable"};
        if(live.id!=row.key.id||live.generation!=fresh.generation||!row.AdmitsBody(live.id,live.entry,live.generation))return {Decision::Refused,"resolved actor identity differs"};
        body=registry.Bind(row.key,live,epoch);
        if(body.refused)return {Decision::Refused,"resolved generation or handle recycled"};
    }
    if(!body.handle)return {Decision::Pending,"canonical enemy handle unavailable"};
    if(!row.AdmitsBody(row.key.id,body.handle,body.generation))return {Decision::Refused,"different enrolled enemy"};
    const identity::Body original{body.handle,row.key.id,body.generation};
    body.actor=identity::Resolve(original);
    if(!body.actor){
        std::uintptr_t occupant{};
        if(identity::Read(body.handle+8,occupant)&&occupant){
            const auto current=identity::BodyOf(occupant);
            if(current&&current!=original)return {Decision::Refused,"enemy handle now belongs to another generation"};
        }
        return {Decision::Pending,"original enemy body unavailable"};
    }
    return Decision::Presented;
}
inline CaptureResult RouteCapture(std::uintptr_t shooter,std::uintptr_t victim,const Outcome& outcome,Id now,Id trace){
    const auto epoch=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    if(!enemies::worldActive||!native_join::shared.actorAllowed||!link.Fresh(now))return {0,"combat room unavailable"};
    if(mem::Player(0)!=shooter)return {0,"shooter is not the physical player"};
    const auto actor=identity::BodyOf(victim);
    if(!actor||victim==mem::Player(1))return {0,"victim is unavailable or a player"};
    const auto row=enemies::FindLocal(actor.id);
    if(!row.AdmitsBody(actor.id,actor.entry,actor.generation))return {0,"different enrolled enemy"};
    const auto* source=enemy_wound_surface::Current();
    const auto ticket=source&&source->shooter==shooter&&source->victim==victim?source->pellet:0;
    if(auto captured=hit_visuals::owner.Stock(trace,ticket,identity::BodyOf(shooter),actor,hit_visuals::Captured(outcome),now))return *captured;
    if(hit_visuals::channel.Enabled(Scope(link),now))return {0,"stock effect lacks its measured hit"};
    const auto target=Target(row,link.host);
    const auto check=BindContact(pins,row,link,actor,epoch);
    if(check!=Decision::Presented){
        if(check==Decision::Refused||!trace)return {0,check.reason};
        return gunshot_trace::journal.AwaitMeasured(trace,Scope(link),identity::BodyOf(shooter),actor,outcome,now);
    }
    if(identity::Resolve(actor)!=victim)return {0,"capture body changed"};
    if(enemies::book.TrialView(row.key.spawner,row.key.occurrence).key!=row.key||
       epoch!=enemies::scopeVersion.load()||mem::Player(0)!=shooter)return {0,"capture room or shooter changed"};
    return channel.QueueEffect(Scope(link),target,outcome,now,actor.generation,now,trace!=0);
}
inline void EnableCapture(unsigned mask=3){routeCapture.store(RouteCapture,std::memory_order_release);channel.SetLocalFeatures(mask);}
inline int PresentationLife(const Body& body,std::uintptr_t image=mem::game){
    const auto actor=identity::Resolve({body.handle,body.key.id,body.generation});
    const auto who=guest_combat::Identify(actor);
    std::uintptr_t component{};float hp{};
    return actor&&who.id==body.key.id&&who.handle.generation==body.generation&&
        guest_combat::ReadHealth(image,who,actor,0,component,hp)?(hp>0?1:0):-1;
}
struct WoundFrame {
    struct Applied {Header h;Body body;Id epoch;};
    std::array<Applied,12> living{};
    unsigned count{};
    void Remember(const Header& h,const Body& body,Id epoch){
        if(count<living.size())living[count++]={h,body,epoch};
    }
    template<class Life,class Note> void Finish(Life life,Note note){
        for(unsigned i=0;i<count;++i)if(life(living[i])==0)note(living[i]);
        count=0;
    }
};
template<class Current> Verdict ResolveVisual(void* context,const Header& h,Id epoch,Id now,Body& body,std::uintptr_t& actor,Current current){
    const auto link=enemies::CurrentLink();
    if(!link.Fresh(now)||epoch!=enemies::scopeVersion.load()||Scope(link)!=h.scope)return {Decision::Pending,"observer room unavailable"};
    const auto row=enemies::book.TrialView(h.target.spawner,h.target.occurrence);
    const auto verdict=CheckRow(row,link,h.target);
    if(verdict!=Decision::Presented)return verdict;
    const auto bound=CurrentBody(pins,row,epoch,body,[&](Id id){return nr_enemy::Adapter(enemies::base,context).IdentityBinding(id);});
    if(bound!=Decision::Presented)return bound;
    if(!current()||epoch!=enemies::scopeVersion.load())return {Decision::Pending,"observer room changed"};
    const auto final=enemies::book.TrialView(h.target.spawner,h.target.occurrence);
    if(final.key!=row.key)return {Decision::Refused,"observer roster key changed"};
    const auto ready=CheckRow(final,link,h.target);
    if(ready!=Decision::Presented)return ready;
    actor=identity::Resolve({body.handle,row.key.id,body.generation});
    if(!actor)return {Decision::Pending,"observer body moved during presentation"};
    if(actor==mem::Player(0)||actor==mem::Player(1))return {Decision::Refused,"wound target resolved to a player"};
    return Decision::Presented;
}
template<class Show> void Present(void* context,Id now,WoundFrame& frame,Show&& show){
    if(!context||!enemies::worldActive||!native_join::shared.actorAllowed)return;
    channel.Drain(now,[&](const Header& h,const Outcome& fields,Id epoch,std::uint32_t& generation)->Verdict{
        Body body{};std::uintptr_t actor{};
        const auto bound=ResolveVisual(context,h,epoch,now,body,actor,[&]{return channel.Current(h,epoch,GetTickCount64());});
        generation=body.generation;if(bound!=Decision::Presented)return bound;
        const int before=PresentationLife(body);
        const Presenting replay;const Verdict result=show(actor,fields);
        if(result!=Decision::Presented||result.reason)return result;
        const int after=PresentationLife(body);
        if(before==1&&after==1)frame.Remember(h,body,epoch);
        if(before<0||after<0)return {Decision::Presented,"stock presentation, native HP unavailable",result.nativeResult};
        return {Decision::Presented,before==0?"stock presentation after native zero HP":
            after==0?"native zero HP during stock presentation":"stock presentation on living body",result.nativeResult};
    });
}
}
