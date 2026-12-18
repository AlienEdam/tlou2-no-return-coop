#pragma once
#include "grapple_rescue_playback.hpp"
#include "bystander_lease.hpp"

namespace standalone::grapple_rescue {
struct Presentation {
    Attempt id{};Cast cast{};std::array<Id,3> clips{},ours{};
    Id seen{},lastPacket{};std::array<Id,3> adjusted{};unsigned previousMask{},marks{};
    RescueDraws lastDraw{};unsigned lastMeasured{};
    bool lease{};Family family{Family::Knife};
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
template<class Clock,class LocalView>
inline const char* SceneRefusal(const Message& m,Id scope,const nr_enemy::Link& link,
        const encounter_join::EnemyBook& book,nr_enemy::Channel& transport,Channel& replies,
        Clock clockNow,LocalView localView){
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
    if(const auto why=localView(tick))return why;
    if(const auto why=replies.PhaseRefusal(scope,m))return why;
    const auto finalTick=clockNow();
    if(!current.Fresh(finalTick))return "route expired during check";
    return m.Fresh(finalTick,OfferLife)?nullptr:"phase expired during check";
}
inline bool Placed(Id scope,const Presentation& p,const Message& m){
    const auto& c=p.cast;
    const auto l=bystander::Enemy(c.body[2]);
    return p.lease&&l&&l->scope==scope&&l->action==LeaseAction(p.id)&&l->wire==m.sequence&&
        l->stage.target==m.id.grab.target&&l->copy==c.body[1]&&l->playerHandle==c.actor[1].handle&&
        l->infectedHandle==c.actor[2].handle&&l->copyId==c.actor[1].id&&l->enemyId==c.actor[2].id&&
        bystander::Copy(c.body[1])&&bystander::drawing.load()==l;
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
    if(!c.Bound(false))return "cast changed during check";
    return submit(c.actor[2].id)?"target submitted":"target dispatch failed";
}
}
}
