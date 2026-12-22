// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_history.hpp"
#include "grapple_rescue.hpp"
#include "interaction_history.hpp"

namespace standalone::grapple_rescue {
// Snapshot the decision's existing inputs. Receipt and expiry belong to this
// machine. The press tick belongs to the helper and must not be subtracted.
struct GrantRecord {
    Id scope{},token{},press{},spawner{},sequence{},received{},pressTick{},requested{},observed{},current{},
       currentToken{},grantThrough{},admittedThrough{},offerSequence{},permissionSequence{};
    unsigned occurrence{},age{},generation{},currentGeneration{};
    Assist assist{};
    bool victimHost{},helper{},sprint{};
    const char* gate{};
    bool operator==(const GrantRecord&)const=default;
    explicit GrantRecord(Id room,const Message& m,bool physicalHelper=false){
        const auto& g=m.id.grab;
        scope=room;token=g.token;press=m.id.press;spawner=g.target.spawner;occurrence=g.target.occurrence;
        victimHost=g.victimHost;helper=physicalHelper;sequence=m.sequence;received=m.received;age=m.age;
        if(m.hostHold){
            const auto& h=*m.hostHold;
            pressTick=h.tick;requested=h.hold.episode;generation=h.hold.generation;assist=h.assist;sprint=h.sprint;
        }
    }
    GrantRecord()=default;
    void Save(Id now,const char* reason);
};
inline interaction_history::History<GrantRecord,std::nullptr_t,128> grantRecords;
inline void GrantRecord::Save(Id now,const char* reason){
    if(!history_log::On())return;
    gate=reason;
    grantRecords.Observe(now,*this,nullptr);
    history_log::Keep(history_log::Rescue,"grant decision",
        "scope grab press spawner ordinal victimHost helper sequence received age pressTick assist sprint requested generation "
        "liveGrab ownerEpisode current currentGeneration grantThrough admittedThrough offerSequence permissionSequence now",
        {scope,token,press,spawner,occurrence,victimHost,helper,sequence,received,age,pressTick,assist,sprint,requested,
         generation,currentToken,observed,current,currentGeneration,grantThrough,admittedThrough,offerSequence,permissionSequence,now},gate);
}
inline void WriteGrants(std::ostream& out){
    grantRecords.Write(out,[](auto& s,const GrantRecord& r,std::nullptr_t){
        s<<",\"scope\":"<<r.scope<<",\"grab\":"<<r.token<<",\"press\":"<<r.press<<",\"spawner\":"<<r.spawner
         <<",\"ordinal\":"<<r.occurrence<<",\"victimHost\":"<<r.victimHost<<",\"helper\":"<<r.helper
         <<",\"sequence\":"<<r.sequence<<",\"received\":"<<r.received<<",\"age\":"<<r.age<<",\"pressTick\":"<<r.pressTick
         <<",\"assist\":"<<unsigned(r.assist)<<",\"sprint\":"<<r.sprint<<",\"requested\":"<<r.requested
         <<",\"generation\":"<<r.generation<<",\"liveGrab\":"<<r.currentToken<<",\"ownerEpisode\":"<<r.observed
         <<",\"current\":"<<r.current<<",\"currentGeneration\":"<<r.currentGeneration<<",\"grantThrough\":"<<r.grantThrough
         <<",\"admittedThrough\":"<<r.admittedThrough<<",\"offerSequence\":"<<r.offerSequence
         <<",\"permissionSequence\":"<<r.permissionSequence<<",\"gate\":\""<<r.gate<<'"';
    });
}
} // namespace standalone::grapple_rescue