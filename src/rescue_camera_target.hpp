#pragma once
#include "grapple_rescue_playback.hpp"
#include "rescue_continuity.hpp"
#include "bystander_lease.hpp"
#include "playback_options.hpp"

namespace standalone::grapple_rescue {
struct Presentation {
    Attempt id{};Cast cast{};std::array<Id,3> clips{},ours{};
    Id seen{},lastPacket{};std::array<Id,3> adjusted{};unsigned previousMask{},marks{};
    RescueDraws lastDraw{};unsigned lastMeasured{};
    bool lease{};Family family{Family::Knife};
    bool returnedPair{};PairDrift drift{};
};
inline Id LeaseAction(const Attempt& id){return (Id{1}<<63)|id.press;}

inline bool SameRescueLife(const nr_enemy::View& v,const nr_enemy::Link& link,const Target& target){
    return v.key&&v.paired&&v.alive&&v.peerAlive&&!v.friendly&&v.peerId&&
        !v.killed&&!v.peerKilled&&v.key.run==link.run&&v.key.encounter==link.encounter&&
        v.key.id==(link.host?target.host:target.guest)&&v.peerId==(link.host?target.guest:target.host);
}

namespace camera {
// Read only. The signed helper and grabber tracks identify the interval and
// target. Stock owns the settings override. No local action or cleanup job.
inline bool available{};
inline void Prepare(Id base){
    const auto exact=[&](pin_match::Pin p){
        return base&&pin_match::Strict(base+p.rva,p.size,p.expected);
    };
    available=exact(retail::rescue_camera::Registration)&&exact(retail::rescue_camera::Target);
}
// The optional camera must yield to writers even when both tracks are live.
template<class Clock,class LocalContext>
inline const char* SceneRefusal(const Message& m,Id scope,const nr_enemy::Link& link,
        const encounter_join::EnemyBook& book,nr_enemy::Channel& transport,Channel& replies,
        const Presentation& p,Clock clockNow,LocalContext localContext){
    const auto& target=m.id.grab.target;
    bool busy{};
    const auto v=book.TryTrialView(target.spawner,target.occurrence,&busy);
    if(busy)return "roster read busy";
    if(!SameRescueLife(v,link,target))return "infected life changed";
    const auto current=transport.TryContext(clockNow(),&busy);
    if(busy)return "link read busy";
    if(enemies::scopeVersion.load()!=scope)return "room changed";
    if(!enemies::worldActive.load())return "world inactive";
    if(!native_join::shared.actorAllowed.load())return "actors disabled";
    if(current.host!=link.host||!current.Same(link))return "route changed";
    const auto tick=clockNow();
    if(!current.Fresh(tick))return "route stale";
    if(!localContext())return "wrong script context";
    const bool reference=playback_options::reference.load();
    const auto& source=reference?bystander::referencePlacement:bystander::leasePlacement;
    bystander::CameraPlacement d{};
    const auto stamp=source.Read(d);
    if(!stamp&&source.stamp.load())return reference?"reference placement busy":"placement busy";
    if(!d.scope||(!reference&&!p.lease))return reference?"reference placement missing":"placement missing";
    if(d.scope!=scope||d.wire!=m.sequence)return reference?"reference phase changed":"placement phase changed";
    if(d.action!=LeaseAction(p.id)||d.target!=bystander::CameraPlacement::Key(target))
        return reference?"reference target changed":"placement target changed";
    const auto& c=p.cast;
    if(d.copy!=c.body[1]||d.infected!=c.body[2]||d.playerHandle!=c.actor[1].handle||
       d.infectedHandle!=c.actor[2].handle||d.copyId!=c.actor[1].id||d.enemyId!=c.actor[2].id)
        return reference?"reference pair changed":"placement pair changed";
    if(!reference&&(!bystander::scopeLive||!bystander::scopeLive(scope)||mem::Seat(1)!=d.playerHandle||
       bystander::leasedCopy.load()!=d.copy||bystander::leasedEnemy.load()!=d.infected||
       mem::Player(0)==d.copy||mem::Player(0)==d.infected||mem::Player(1)==d.infected))return "placement missing";
    if(const auto why=replies.PhaseRefusal(scope,m))return why;
    const auto finalTick=clockNow();
    if(!current.Fresh(finalTick))return "route expired during check";
    if(!m.Fresh(finalTick,OfferLife))return "phase expired during check";
    if(!c.Bound(false))return "cast changed during check";
    if(reference&&finalTick>d.through)return "reference placement expired";
    if(bystander::localConflict.load()==d.action)return reference?"reference placement contested":"placement contested";
    if(source.stamp.load()!=stamp||playback_options::reference.load()!=reference)
        return reference?"reference placement replaced":"placement replaced";
    return nullptr;
}
inline void Record(Id scope,Id now,Id frame,const Presentation& p,const Message& m,const char* reason){
    cameraSamples.Observe(now,{scope,m.id.grab.token,m.id.press,m.sequence,m.id.grab.target.guest,
        m.draws[0].clip,p.cast.actor[0].handle.generation,p.cast.actor[2].handle.generation,reason,frame},nullptr);
}
template<class ReadPhase,class Ready,class Submit>
inline const char* Frame(const Presentation& p,const Message& m,bool host,Id now,
                         ReadPhase readPhase,Ready ready,Submit submit){
    if(host)return "host seat";
    if(!m.id.grab.victimHost)return "guest victim seat";
    if(m.step!=Step::Phase)return "not a phase";
    if(!m.id.press||p.id!=m.id)return "press changed";
    if(p.family!=m.family)return "move family changed";
    if(!m.sequence||m.sequence!=p.lastPacket)return "phase not applied";
    if(!m.Fresh(now,OfferLife))return "phase stale";
    const auto& c=p.cast;
    const auto& move=m.id.grab.Stock(m.family);
    if(m.draws[0].clip!=move.clips[0])return "signed helper track missing";
    if(m.draws[2].clip!=move.clips[2])return "signed infected track missing";
    if(p.clips[0]!=move.clips[0])return "helper track not applied";
    if(!c.Bound(false))return "cast changed";
    if(c.actor[2].id!=m.id.grab.target.guest)return "target changed";
    for(unsigned i:{0u,2u}){
        const auto phase=readPhase(c.actor[i].id,move.clips[i]);
        if(!phase)return i?"infected track missing":"helper track missing";
        if(!(*phase>=0.f&&*phase<1.f))return i?"infected track ended":"helper track ended";
    }
    if(const auto why=ready())return why;
    return submit(c.actor[2].id)?"target submitted":"target dispatch failed";
}
}
}
