// SPDX-License-Identifier: GPL-3.0-only
#include "coop_revive_track_render.hpp"
#include "coop_revive_track_data.hpp"
#include "coop_revive_track_pins.hpp"

namespace standalone::revive_tracks {
Catalogue Assets(){return {Clips,StageRoles};}
// Private immutable ArtItemAnim descriptors. They are never registered as the original cover clips.
struct alignas(16) Art {
    std::uint64_t prefix[3]{},name{},type{},reserved{};
    std::uint32_t version{7},flags{8};const std::uint8_t* data{};
    std::uint64_t unused[2]{};std::uint32_t source{};std::uint8_t tail[28]{};
};
static_assert(sizeof(Art)==0x70&&alignof(Art)==16&&offsetof(Art,name)==0x18&&offsetof(Art,version)==0x30&&
              offsetof(Art,flags)==0x34&&offsetof(Art,data)==0x38&&offsetof(Art,source)==0x50);
inline constexpr auto ArtItems=[]{
    std::array<Art,std::size(Clips)> out{};
    for(unsigned i=0;i<out.size();++i){out[i].name=Clips[i].sid;out[i].type=0x2a1d078b69588d90ULL;out[i].data=Clips[i].data;out[i].source=Clips[i].source;}
    return out;
}();
inline std::uintptr_t Retarget(std::uintptr_t image,unsigned source,unsigned target){
    using Get=std::uintptr_t(__fastcall*)(unsigned,unsigned);
    __try{return reinterpret_cast<Get>(image+Pins[0].rva)(source,target);}
    __except(NR_FREEZE_FILTER(27,EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
// Retail's source-skeleton registry contains handles to resources. Never cache one across jobs.
inline bool SourceReady(std::uintptr_t image,const Clip& clip){
    const auto manager=Rd<std::uintptr_t>(image+0x8f1c1d8);
    const auto table=Rd<std::uintptr_t>(manager+0xa0a0);const auto count=Rd<unsigned>(manager+0xa130);
    if(!San(manager)||!San(table)||!count||count>(1u<<20)||!(Rd<unsigned>(manager+0xa134)&0x80000000u))return false;
    unsigned hash=0x811c9dc5u;
    for(unsigned i=0;i<4;++i)hash=(hash^((clip.source>>(i*8))&255))*0x1000193u;
    const auto bucket=table+(hash%count)*sizeof(void*),sentinel=Rd<std::uintptr_t>(table+count*sizeof(void*));
    for(auto node=Rd<std::uintptr_t>(bucket),n=std::uintptr_t{};San(node)&&node!=sentinel&&n<128;++n){
        if(Rd<unsigned>(node+0x10)==clip.source){
            const auto record=Rd<std::uintptr_t>(node+0x18),rig=Rd<std::uintptr_t>(record);
            return San(rig)&&Rd<unsigned>(rig+0x34)==clip.source&&Rd<unsigned>(rig+0x38)==clip.hierarchy&&SkelHierId(rig)==clip.hierarchy;
        }
        node=Rd<std::uintptr_t>(node);
    }
    return false;
}
float PlacementScale(std::uintptr_t image,std::uintptr_t skeleton,const Clip& clip){
    if(!image||!San(skeleton))return 0.f;
    const auto target=Rd<unsigned>(skeleton+0x34),hierarchy=SkelHierId(skeleton);
    if(!target||!hierarchy)return 0.f;
    const bool direct=hierarchy==clip.hierarchy;
    if(target==clip.source)return direct?1.f:0.f;
    if(!direct&&!Rd<std::uint8_t>(image+0x84ecfd3))return 0.f;
    const auto row=Retarget(image,clip.source,target);
    if(!San(row)||Rd<unsigned>(row+8)!=clip.source||Rd<unsigned>(row+12)!=target||
       Rd<std::uint16_t>(row+0x38))return LocatorScale(direct,{});
    // Equal hierarchies sample directly, but distinct skeleton IDs still use their locator scale.
    if(!direct&&(!San(Rd<std::uintptr_t>(row+0x18))||!San(Rd<std::uintptr_t>(row+0x40))||!SourceReady(image,clip)))return 0.f;
    return LocatorScale(direct,Rd<float>(row+0x3c));
}
bool Renderable(std::uintptr_t image,std::uintptr_t skeleton,const Clip& clip){return PlacementScale(image,skeleton,clip)>0.f;}
bool ResidentDonor(std::uintptr_t image){return image&&SourceReady(image,Clips[0]);}
inline bool Append(std::uintptr_t list,std::uintptr_t header,unsigned before,const Program& program){
    const auto buffer=Rd<std::uintptr_t>(list);const auto after=Rd<unsigned>(list+12),capacity=Rd<unsigned>(list+8);
    if(!program.count||!San(buffer)||header!=buffer+4ull*(before+1ull)||after<before||after-before<4||
        capacity>0x100000||after>capacity||program.count>capacity-after||Rd<unsigned>(header-4)!=0x20003||
        Rd<unsigned>(buffer+4ull*(after-2))!=0x20004)return false;
    auto tail=program.words;
    tail[program.count]=0x20004;tail[program.count+1]=Rd<unsigned>(buffer+4ull*(after-1));
    if(!SafeRW(buffer+4ull*(after-2),tail.data(),sizeof(unsigned)*(program.count+2),true))return false;
    Wr<unsigned>(header,Rd<unsigned>(header)+program.extraSlots);Wr<unsigned>(list+12,after+program.count);
    return true;
}
}
