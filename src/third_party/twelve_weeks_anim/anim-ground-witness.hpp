#pragma once
#include "anim-effect-rows.hpp"
#include "../../ground_evidence.hpp"
#include "../../combat_observation.hpp"

namespace standalone::ground_witness {
struct Binding {
    std::uintptr_t actor{},context{},skeleton{},hierarchy{};
    unsigned rig{};r15_audio::identity::Body body{};std::uint64_t session{};
};
inline Binding Pin(std::uintptr_t actor,std::uintptr_t context){
    using effect_row_detail::Read;
    if(!actor||!context)return {};
    Binding b{actor,context};b.body=r15_audio::identity::BodyOf(actor);
    b.session=r15_ground_evidence::journal.PeerVersion(b.body);
    // Replay may use the local player's compatible lookup table. The observer
    // rig is the skeleton at the start of this actual animation job context.
    if(!b.session||!Read(context,0,b.skeleton)||!Read(b.skeleton,0x50,b.hierarchy)||!Read(b.hierarchy,4,b.rig)||!b.rig)return {};
    return b;
}
// Retail writes the original owner and row at record+0/+8 (0x161BF06..BF0A)
// before incrementing the sink count at 0x161BFA4. Observe only this native
// append. A later attached sound is recorded separately by the audio hook.
inline void Observe(std::uintptr_t ac,std::uintptr_t array,unsigned first,unsigned capacity,std::uint64_t clip,
                    const Binding& b,unsigned& budget){
    using effect_row_detail::Read;
    unsigned last{};std::uintptr_t records{};EffectTrackView track{};
    if(!budget||!b.session||!Read(ac,0xc,last)||last<=first||last>capacity||
       !Read(ac,0,records)||!records||!ReadEffectTrackView(array,track))return;
    const auto count=(std::min)(budget,last-first);budget-=count;
    for(unsigned i=0;i<count;++i){
        const auto record=48ull*(first+i);
        std::uint64_t owner{},joint{};std::uintptr_t row{};
        if(!Read(records,record,owner)||owner!=track.owner||!Read(records,record+8,row)||row<track.rows)continue;
        const auto offset=row-track.rows;
        if(offset%24||offset/24>=static_cast<unsigned>(track.count))continue;
        obs::Note(obs::Sound,"clip effect appended","actor generation bodyTag clip row rig controlTag",
            {b.body.id,b.body.generation,obs::Tag(b.actor),clip,offset/24,b.rig,obs::Tag(ac)});
        if(!ReadFootEffectJoint(track,static_cast<int>(offset/24),joint))continue;
        std::uintptr_t skeleton{},hierarchy{};unsigned rig{};float weight{};
        if(!Read(b.context,0,skeleton)||skeleton!=b.skeleton||!Read(skeleton,0x50,hierarchy)||hierarchy!=b.hierarchy||!Read(hierarchy,4,rig)||rig!=b.rig||
           r15_audio::identity::Resolve(b.body)!=b.actor||!Read(records,record+0x1c,weight)||!std::isfinite(weight))continue;
        r15_ground_evidence::journal.Add(r15_ground_evidence::Route::AnimationFoot,b.body,
            GetTickCount64(),clip,joint,0,0,0,0,0,0,rig,weight,0,-1,b.session);
    }
}
} // namespace standalone::ground_witness
