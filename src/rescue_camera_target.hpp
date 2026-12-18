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
inline bool FreeHelper(const std::optional<Action>& action){return action&&!action->instance;}
inline bool Placed(Id scope,const Presentation& p,const Message& m){
    const auto& c=p.cast;
    const auto l=bystander::Enemy(c.body[2]);
    return p.lease&&l&&l->scope==scope&&l->action==LeaseAction(p.id)&&l->wire==m.sequence&&
        l->stage.target==m.id.grab.target&&l->copy==c.body[1]&&l->playerHandle==c.actor[1].handle&&
        l->infectedHandle==c.actor[2].handle&&l->copyId==c.actor[1].id&&l->enemyId==c.actor[2].id&&
        bystander::Copy(c.body[1])&&bystander::drawing.load()==l;
}
template<class ReadPhase,class Ready,class Submit>
inline const char* Frame(const Presentation& p,const Message& m,bool host,Id now,
                         ReadPhase readPhase,Ready ready,Submit submit){
    if(host||!m.id.grab.victimHost||m.step!=Step::Phase||!m.id.press||p.id!=m.id||
       p.family!=m.family||!m.sequence||m.sequence!=p.lastPacket||!m.Fresh(now,OfferLife))
        return "no current guest helper phase";
    const auto& c=p.cast;
    const auto& move=m.id.grab.Stock(m.family);
    if(m.draws[0].clip!=move.clips[0]||m.draws[2].clip!=move.clips[2]||
       p.clips[0]!=move.clips[0])return "outside helper pair";
    if(!c.Bound(false)||c.actor[2].id!=m.id.grab.target.guest)return "cast changed";
    for(unsigned i:{0u,2u}){
        const auto phase=readPhase(c.actor[i].id,move.clips[i]);
        if(!phase||!(*phase>=0.f&&*phase<1.f))return "local track absent or ended";
    }
    if(!ready()||!c.Bound(false))return "local view unavailable";
    return submit(c.actor[2].id)?"target submitted":"target dispatch failed";
}
}
}
