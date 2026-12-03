// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

struct EffectTrackView {
    std::uintptr_t owner,rows;
    std::int32_t count;
    std::uint32_t padding;
};
static_assert(sizeof(EffectTrackView)==24&&offsetof(EffectTrackView,rows)==8&&offsetof(EffectTrackView,count)==0x10);

namespace effect_row_detail {
inline constexpr std::uint64_t footEffect=0x418f812b2f84b125ULL, jointKey=0x52e7fc8056bc65d7ULL;
struct Row {std::uint64_t type;float frame;std::uint32_t count;std::uintptr_t properties;};
struct Property {std::uint64_t key,value;};
struct NamedJoint {std::uint64_t name,other;};
struct Segment {
    std::uint16_t firstJoint,firstDescriptor,groupBase;
    std::uint8_t unused6[8],descriptors,unused15;
    std::uint16_t jointCount,activeCount;
    std::uint8_t unused20[12];
};
struct Descriptor {
    std::uint16_t joints,scalars;
    std::uint8_t unused4,groupOffset;
    std::uint16_t firstDense,unused8;
};
static_assert(sizeof(Row)==24&&offsetof(Row,properties)==0x10&&sizeof(Property)==16&&sizeof(NamedJoint)==16);
static_assert(sizeof(Segment)==32&&offsetof(Segment,descriptors)==0xe&&offsetof(Segment,activeCount)==0x12);
static_assert(sizeof(Descriptor)==10&&offsetof(Descriptor,groupOffset)==5&&offsetof(Descriptor,firstDense)==6);

inline bool Span(std::uintptr_t base,std::size_t offset,std::size_t n) noexcept {
    constexpr std::uintptr_t high=0x00007fffffffffffULL;
    if(!n||base<0x10000||base>high||offset>high-base)return false;
    return n-1<=high-base-offset;
}
inline bool ReadBytes(std::uintptr_t base,std::size_t offset,void* dest,std::size_t n) noexcept {
    if(!Span(base,offset,n))return false;
    __try {std::memcpy(dest,reinterpret_cast<const void*>(base+offset),n);return true;}
    __except(NR_FREEZE_FILTER(176, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class T> inline bool Read(std::uintptr_t base,std::size_t offset,T& out) noexcept {
    return ReadBytes(base,offset,&out,sizeof(out));
}
inline bool TrackShape(const EffectTrackView& view) noexcept {
    return view.owner&&view.count>0&&view.count<=4096&&!(view.rows&7)&&
           Span(view.rows,0,sizeof(Row)*static_cast<unsigned>(view.count));
}
inline bool JointIndex(std::uintptr_t names,unsigned count,std::uint64_t sid,unsigned& index) noexcept {
    // Retail 0x1610FB0 is a linear SID comparison on a 16-byte name table.
    // Check the end as well: ambiguous names must not suppress an audible row.
    std::array<NamedJoint,32> batch{};
    bool found=false;
    for(unsigned begin=0;begin<count;){
        const unsigned n=count-begin<batch.size()?count-begin:static_cast<unsigned>(batch.size());
        if(!ReadBytes(names,begin*sizeof(NamedJoint),batch.data(),n*sizeof(NamedJoint)))return false;
        for(unsigned i=0;i<n;++i)if(batch[i].name==sid){
            if(found)return false;
            found=true;index=begin+i;
        }
        begin+=n;
    }
    return found;
}
} // namespace effect_row_detail

// Retail scan 0x161B9B0 reads header +0, +8 and +0x10. It copies the owner and
// the address of the ORIGINAL 24-byte row into a 48-byte sink record (~0x161BF06).
inline bool ReadEffectTrackView(std::uintptr_t arr,EffectTrackView& out) noexcept {
    using namespace effect_row_detail;
    out={};EffectTrackView sample{};std::uint8_t end{};
    if((arr&7)||!Read(arr,0,sample)||!TrackShape(sample)||!Read(sample.rows,0,end)||
       !Read(sample.rows,sizeof(Row)*static_cast<unsigned>(sample.count)-1,end))return false;
    out=sample;return true;
}

// The retail forward worker (0x161BB50..0x161BE0E) may repeat a frame-end row
// across an interval. A separate authored key resets its previous frame to zero.
// The scanner itself decides both, along with the special frame-zero and -1 rows.
inline bool EffectRowMayFireForward(const EffectTrackView& track,int index,float start,float end,float length) noexcept {
    using namespace effect_row_detail;
    if(!std::isfinite(length)||!(start>=0.f&&end>start&&end<=length))return true;
    Row row{};
    if(!TrackShape(track)||index<0||index>=track.count||
       !Read(track.rows,sizeof(Row)*static_cast<unsigned>(index),row)||
       !std::isfinite(row.frame)||row.frame<=0.f)return true;
    if(row.frame>end)return false;
    if(row.frame>start)return true;
    if(!row.count)return false;
    if(row.count>32||(row.properties&7))return true;
    constexpr std::uint64_t frameEnd=0x1c5569b9180fa5f6ULL;
    constexpr std::uint64_t resetPreviousFrame=0xed36a1027bb6aeccULL;
    for(unsigned i=0;i<row.count;++i){
        std::uint64_t key{};
        if(!Read(row.properties,sizeof(Property)*i,key)||key==frameEnd||key==resetPreviousFrame)return true;
    }
    return false;
}

inline bool ReadFootEffectJoint(const EffectTrackView& track,int index,std::uint64_t& joint) noexcept {
    using namespace effect_row_detail;
    joint=0;Row row{};
    if(!TrackShape(track)||index<0||index>=track.count||!Read(track.rows,sizeof(Row)*static_cast<unsigned>(index),row)||
       row.type!=footEffect||!row.count||row.count>32||(row.properties&7))return false;
    std::uint64_t found{};
    for(unsigned i=0;i<row.count;++i){
        Property p{};
        if(!Read(row.properties,sizeof(Property)*i,p))return false;
        if(p.key!=jointKey)continue;
        if(found||!p.value||p.value==UINT64_MAX)return false;
        found=p.value;
    }
    joint=found;return found!=0;
}

// Translate the displayed skeleton's authored joint to the same group and lane
// populated by FeatherBlendTable (0x14F1780–18B6). All limits are inspection
// budgets. Unsupported metadata leaves the original row under native control.
inline bool ResolveFootEffectLane(std::uintptr_t skeleton,std::uint64_t jointSid,unsigned& group,unsigned& lane) noexcept {
    using namespace effect_row_detail;
    group=lane=0;
    std::uintptr_t names{},hierarchy{};std::uint32_t named{},hierarchyId{},segmentsOffset{},descriptorsOffset{};
    std::uint16_t raw{},groups{};std::uint8_t segmentCount{};
    if(!jointSid||jointSid==UINT64_MAX||(skeleton&7)||!Read(skeleton,0x44,named)||!named||named>4096||
       !Read(skeleton,0x68,names)||(names&7)||!Read(skeleton,0x50,hierarchy)||(hierarchy&3)||
       !Read(hierarchy,4,hierarchyId)||!hierarchyId||!Read(hierarchy,0x10,raw)||!raw||raw>4096||
       !Read(hierarchy,0x16,segmentCount)||!segmentCount||segmentCount>64||
       !Read(hierarchy,0x18,groups)||!groups||groups>1024||
       !Read(hierarchy,0x2c,segmentsOffset)||!Read(hierarchy,0x30,descriptorsOffset)||
       segmentsOffset<0x34||descriptorsOffset<0x34||(segmentsOffset&1)||(descriptorsOffset&1)||
       segmentsOffset>0x1000000||descriptorsOffset>0x1000000)return false;
    unsigned joint{};
    if(!JointIndex(names,named,jointSid,joint)||joint>=raw)return false;
    std::array<Segment,64> segments{};
    if(!ReadBytes(hierarchy,segmentsOffset,segments.data(),segmentCount*sizeof(Segment)))return false;
    unsigned active=0,descriptorCount=0,dense=0;
    bool mapped=false;
    for(unsigned i=0;i<segmentCount;++i){
        const auto& part=segments[i];
        if(part.firstJoint+part.jointCount>raw||part.activeCount>part.jointCount||part.groupBase>groups)return false;
        if(joint>=part.firstJoint&&joint<static_cast<unsigned>(part.firstJoint+part.jointCount)){
            const auto within=joint-part.firstJoint;
            if(mapped||within>=part.activeCount)return false;
            dense=active+within;mapped=true;
        }
        active+=part.activeCount;
        descriptorCount+=part.descriptors;
    }
    if(!mapped||active>raw||!descriptorCount||descriptorCount>512)return false;
    unsigned match=descriptorCount,channel=0,groupOffset=0;
    for(unsigned i=0;i<descriptorCount;++i){
        Descriptor d{};
        if(!Read(hierarchy,descriptorsOffset+sizeof(Descriptor)*i,d)||d.joints>128||
           static_cast<unsigned>(d.firstDense)+d.joints>active)return false;
        if(dense<d.firstDense||dense>=static_cast<unsigned>(d.firstDense+d.joints))continue;
        if(match!=descriptorCount)return false;
        match=i;channel=dense-d.firstDense;groupOffset=d.groupOffset;
    }
    if(match==descriptorCount)return false;
    unsigned target=groups;
    for(unsigned i=0;i<segmentCount;++i){
        const auto& part=segments[i];
        const unsigned limit=part.firstDescriptor+part.descriptors;
        if(part.descriptors&&limit>descriptorCount)return false;
        if(match<part.firstDescriptor||match>=limit)continue;
        if(target!=groups||part.groupBase+groupOffset>=groups)return false;
        target=part.groupBase+groupOffset;
    }
    if(target==groups)return false;
    group=target;lane=channel;return true;
}
