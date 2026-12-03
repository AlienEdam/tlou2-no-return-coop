#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nr_replay::human {
// Local epochs bind animation jobs and network queues to the lifetime on that PC.
// Only the body rig's portable IDs and joint count travel over the existing signed link.
struct Rig {
    std::uint32_t skeleton{},hierarchy{},joints{};
    bool operator==(const Rig&)const=default;
    explicit operator bool()const{return skeleton && hierarchy && joints && joints<=512;}
};
struct Tag {std::uint64_t epoch{};Rig rig{};};
inline constexpr std::uint8_t Frame=0x48, Native=0x49;
inline constexpr std::size_t HeaderBytes=13;
inline constexpr std::int64_t MaxHoldUs=150000;

inline void Wrap(std::vector<std::uint8_t>& payload,Rig rig){
    if(payload.empty()){payload.push_back(Native);return;}
    payload.insert(payload.begin(),HeaderBytes,0);
    payload[0]=Frame;std::size_t at=1;
    for(const auto value:{rig.skeleton,rig.hierarchy,rig.joints})
        for(unsigned shift=0;shift<32;shift+=8)payload[at++]=static_cast<std::uint8_t>(value>>shift);
}
inline bool Unwrap(const std::uint8_t*& payload,std::size_t& size,Rig& rig){
    rig={};
    if(size==1&&payload[0]==Native){++payload;size=0;return true;}
    if(size<=HeaderBytes||payload[0]!=Frame)return false;
    std::size_t at=1;
    for(auto* value:{&rig.skeleton,&rig.hierarchy,&rig.joints})
        for(unsigned shift=0;shift<32;shift+=8)*value|=std::uint32_t(payload[at++])<<shift;
    if(!rig)return false;
    payload+=HeaderBytes;size-=HeaderBytes;return true;
}
}
