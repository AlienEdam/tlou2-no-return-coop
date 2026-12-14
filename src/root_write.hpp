// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "freeze_telemetry.hpp"
#include <array>
#include <cmath>
#include <sstream>

namespace standalone::root_write {
enum class Writer : unsigned {
    PartnerLocator, EnemyLocator, PartnerCache, PartnerWorld, EnemyWorld,
    PlayerRig, EnemyRig, EnemySetter, ScriptLocator, Teleport, Movement, HostFrame, HostWorldPose, HostLocalPose,
    HostWorldRotation, HostLocalRotation, HostWorldPosition, HostLocalPosition, EnemyMatcherInput
};
inline constexpr std::array names{
    "partner-locator","enemy-locator","partner-cache","partner-world","enemy-world",
    "player-rig","enemy-rig","enemy-setter","script-locator","teleport","movement","host-bound-frame","host-world-pose","host-local-pose",
    "host-world-rotation","host-local-rotation","host-world-position","host-local-position","enemy-matcher-input"
};
enum class Reason : unsigned { InvalidTransform, ChangedBinding };
inline freeze::Ring<4,64> refusals;

inline bool Refuse(Writer writer,Reason reason,std::uintptr_t actor=0){
    refusals.Put({GetTickCount64(),static_cast<unsigned>(writer),static_cast<unsigned>(reason),actor});
    return false;
}
inline bool Pose(Writer writer,bool valid,std::uintptr_t actor=0){
    return valid||Refuse(writer,Reason::InvalidTransform,actor);
}
inline bool Current(Writer writer,bool current,std::uintptr_t actor){
    return current||Refuse(writer,Reason::ChangedBinding,actor);
}
inline std::string Status(){
    const auto end=refusals.next.load(std::memory_order_acquire);
    std::ostringstream out;
    out<<"{\"total\":"<<end<<",\"recent\":[";
    bool comma=false;
    const auto first=end>refusals.slots.size()?end-refusals.slots.size()+1:1;
    for(auto serial=first;serial<=end;++serial){
        const auto& slot=refusals.slots[(serial-1)%refusals.slots.size()];
        if(slot.tag.load(std::memory_order_acquire)!=2*serial)continue;
        std::array<freeze::Word,4> row{};
        for(unsigned i=0;i<row.size();++i)row[i]=slot.values[i].load(std::memory_order_relaxed);
        if(slot.tag.load(std::memory_order_acquire)!=2*serial||row[1]>=names.size())continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"tick\":"<<row[0]<<",\"writer\":\""<<names[row[1]]<<"\",\"reason\":\""
           <<(row[2]?"binding changed":"invalid transform")<<"\",\"receiver\":"<<row[3]<<'}';
    }
    out<<"]}";
    return out.str();
}
}
