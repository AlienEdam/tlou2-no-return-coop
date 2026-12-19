#pragma once
#include "rescue_alignment.hpp"
#include "rescue_turn.hpp"
#include "grapple_rescue.hpp"
#include "human_state_native.hpp"
#include "tw_player_paired.hpp"
#include "lib/method6/enemy/melee_align.hpp"
#include "lib/method6/enemy/command_probe.hpp"

namespace standalone::rescue_alignment::helper {
namespace mem=native_join::native;
namespace track=nr_enemy::segmented::probe;
namespace ap=nr_enemy::interaction::align;
using rescue_turn::Frame;
inline U Bits(float f){return std::bit_cast<unsigned>(f);}
inline bool HelperClip(U id){
    for(const auto& m:grapple_rescue::Moves)if(id==m.intro||id==m.clips[0])return true;
    return false;
}
// Read the same reference fields as infected_melee_frame::Measured. No parent
// resolution or world getter. Never interpret an unknown parent as the world.
inline void Reference(Row& r,U at){
    Frame a{},b{};
    if(!at||!mem::Read(at,a)||!mem::Read(at,b)||std::memcmp(&a,&b,sizeof a)||!rescue_turn::Finite(a.local))return;
    if(a.tags!=0x7fcccccc7fccccccULL){r.flags|=Local|Ambiguous;}
    else{
        r.parent=a.binding;
        if(a.binding||!rescue_turn::Finite(a.parent)||!ap::WorldParent(std::bit_cast<std::array<float,8>>(a.parent)))
            r.flags|=Local|Ambiguous;
    }
    r.Pose(a.local);
}
struct Layer {
    U clip{},instance{};
    float phase{-1},fade{-1};
    bool operator==(const Layer&)const=default;
};
using Layers=std::array<Layer,2>; // intro and main can overlap
inline Layers Playing(U body){
    U container{},records{};unsigned count{};Layers layers{};
    if(!mem::Read(body+track::Container,container)||!container||!mem::Read(container+track::RegistryCount,count)||
       count>32||!mem::Read(container+track::Registry,records)||!records)return {};
    for(unsigned i=0;i<count;++i){
        const U rec=records+i*track::RegistryStride;
        U layer{},tracks{},first{},instances{};unsigned kind{},n{};unsigned short size{};unsigned char on{};
        if(!mem::Read(rec+0x14,on)||!on||!mem::Read(rec+8,layer)||!layer||!mem::Read(layer+8,kind)||kind!=2||
           !mem::Read(layer+track::TrackCount,n)||n!=1||!mem::Read(layer+track::Tracks,tracks)||!tracks||
           !mem::Read(tracks,first)||!first||!mem::Read(first+0x12,size)||!size||size>4||
           !mem::Read(first,instances)||!instances)continue;
        for(unsigned j=0;j<size;++j){
            Layer l{};
            if(!mem::Read(instances+8ull*j,l.instance)||!l.instance||!mem::Read(l.instance+track::InstanceSid,l.clip)||
               !HelperClip(l.clip)||!mem::Read(l.instance+track::InstancePhase,l.phase)||!(l.phase>=0&&l.phase<=1)||
               !mem::Read(l.instance+track::InstanceFade,l.fade)||!(l.fade>=0&&l.fade<=1))continue;
            for(const auto& m:grapple_rescue::Moves)if(l.clip==m.intro||l.clip==m.clips[0]){
                auto& slot=layers[l.clip==m.intro?0:1];
                if(slot.clip)return {}; // duplicate or competing rescue instances
                slot=l;
            }
        }
    }
    return layers;
}
inline Row Sample(U body){
    Row r("helper root",0);r.flags=HelperOnly;
    const auto read=[&]{return tw_player_paired::detail::Observe(mem::game,body,true);};
    const auto a=read();const auto action=a.action.live;
    const auto name=action?human_state::native::CachedName(action):std::nullopt;
    if(name&&a.state!=tw_player_paired::State::Unverified&&a.rows[0].process.live==body){
        r.sequence=*name;r.age=a.action.generation;
        for(const auto& m:grapple_rescue::Moves)if(*name==m.entry||*name==m.sync)
            Reference(r,action+ap::ApRefPos-ap::FramePos);
    }
    const auto layers=Playing(body);
    if(a!=read()||(action&&human_state::native::CachedName(action)!=name)){
        r=Row("helper root",0,"changed action");r.flags=HelperOnly;
    }else if(!r.sequence)r.Text(r.reason,!action&&a.controller&&a.state==tw_player_paired::State::Ordinary&&
        !a.action.slot&&!a.action.generation?"empty":"unknown");
    // Reuse the fixed v2 payload. The reader joins the three draws by sample.
    if(layers==Playing(body)){
        r.clip=layers[0].clip;r.phase=layers[0].phase;r.caller=layers[1].clip;
        r.age|=Bits(layers[1].phase)<<32;r.detail=Bits(layers[0].fade)|(Bits(layers[1].fade)<<32);
    }
    return r;
}
// Rare call arguments have their own timestamps, independent of the next draw.
inline bool Physical(mem::Handle h){
    const auto seat=mem::Seat(0);
    return seat.slot&&seat.slot==h.slot&&seat.generation==h.generation;
}
inline void Begin(U row,U actor,U def,U trackInfo,U reference,float blend){
    if(!actor||actor!=journal.helper.load()||!journal.Open())return;
    ErrorGuard guard;const auto ticket=journal.Stamp();
    U action{},cached{},move{},clip{};unsigned gen{};mem::Handle h{};
    if(!row||!def||!trackInfo||!mem::Read(row+0x10,action)||!action||!mem::Read(action+0x94,gen)||!gen||
       !mem::Read(action+0xe90,cached)||cached!=def||!mem::Read(def,move)||!mem::Read(trackInfo+0x20,clip)||
       !HelperClip(clip)||!mem::Read(action+0x1108,h)||mem::Resolve(h)!=actor||!Physical(h))return;
    Row r("helper begin",0,reference?"supplied":"none");r.flags=HelperOnly;r.clip=clip;r.age=gen;
    r.sequence=move;r.detail=Bits(blend);Reference(r,reference);
    journal.Add(r,actor,false,false,0,ticket);
}
inline void Dispatch(U action,unsigned index,float current,float prior,float blend){
    if(!journal.helper.load()||!journal.Open())return;
    ErrorGuard guard;const auto ticket=journal.Stamp();
    unsigned gen{};mem::Handle h{};
    if(!mem::Read(action+0x94,gen)||!gen||!mem::Read(action+0x1108,h)||!Physical(h))return;
    const auto actor=mem::Resolve(h);if(!actor||actor!=journal.helper.load())return;
    Row r("helper dispatch",0);r.flags=HelperOnly;r.sequence=index+4;r.age=gen;
    r.phase=current;r.detail=Bits(blend)|(Bits(prior)<<32);journal.Add(r,actor,false,false,0,ticket);
}
}
