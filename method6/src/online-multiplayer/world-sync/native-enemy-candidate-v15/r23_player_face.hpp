#pragma once
#include "r23_face_catalog.hpp"
#include "../../action-follow/look_catalog.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace nr_player_face {
using nr_face_catalog::Bank;
using nr_face_catalog::Variant;
inline constexpr std::uintptr_t ItemName=0x18,ItemSource=0x50;

struct Track {
    const Variant* first{};
    const Variant* last{};
    explicit operator bool() const {return first!=last;}
};

inline Track FindTrack(std::uint64_t sid){
    struct Entry {std::uint64_t sid{};Track track;};
    // Jobs repeat the same handful of clips. Cache immutable catalog ranges only.
    static thread_local std::array<Entry,64> cache{};
    auto& entry=cache[(sid^(sid>>32))%cache.size()];
    if(entry.sid==sid)return entry.track;
    const auto* end=std::end(nr_face_catalog::Variants);
    const auto* first=std::lower_bound(std::begin(nr_face_catalog::Variants),end,sid,
        [](const Variant& row,std::uint64_t value){return row.sid<value;});
    auto* last=first;
    while(last!=end&&last->sid==sid)++last;
    entry={sid,{first,last}};
    return entry.track;
}

inline const Bank* Receiver(std::uint64_t look,std::uint32_t skeleton,std::uint32_t hierarchy){
    struct Binding {std::uint64_t look{};std::uint32_t skeleton{},hierarchy{};const Bank* bank{};};
    static thread_local Binding last{};
    if(last.look==look&&last.skeleton==skeleton&&last.hierarchy==hierarchy)return last.bank;
    const Bank* bank=nullptr;
    if(const auto* entry=nr::FindLook(look)){
        const std::string_view outfit=entry->name;
        const auto family=outfit.substr(0,outfit.find('-'));
        for(const auto& b:nr_face_catalog::Banks)if(b.family==family&&b.skeleton==skeleton&&b.hierarchy==hierarchy){
            bank=&b;break;
        }
    }
    last={look,skeleton,hierarchy,bank};
    return bank;
}

struct Asset {
    std::uint64_t sid{};
    std::uint32_t source{},hierarchy{};
    std::uint16_t frames{};
};
// The archived native Tommy player job uses this nine-frame additive eye set
// from the registered shared-Abby -> playable-Tommy retarget pair. A loaded
// copy is eligible only when the signed source requested this exact input.
inline bool ObservedRetarget(const Bank& receiver,std::uint32_t requested,const Asset& asset){
    return receiver.family=="tommy"&&receiver.skeleton==0x8f4dda62u&&receiver.hierarchy==0xd246f7b5u&&
           requested==0x4f0cc758u&&asset.source==requested&&asset.sid==0x45ae60e281f552cfULL&&
           asset.hierarchy==0xc1cca4f4u&&asset.frames==9;
}
struct Result {
    std::uintptr_t pointer{};
    float phase{};
    bool remapped{},clamped{};
};

// d1 is the namespace of the owner's ArtItemAnim. A shared key with multiple
// lengths needs a matching owner rig, or a unique length across audited donors.
inline unsigned SourceFrames(Track track,const Bank* receiver,std::uint32_t source){
    unsigned local{},all{};bool localAmbiguous{},anyAmbiguous{};
    for(auto* row=track.first;row!=track.last;++row)if(row->source==source){
        anyAmbiguous|=all&&all!=row->frames;
        all=row->frames;
        if(&nr_face_catalog::Banks[row->bank]==receiver){
            localAmbiguous|=local&&local!=row->frames;
            local=row->frames;
        }
    }
    if(local)return localAmbiguous?0:local;
    return anyAmbiguous?0:all;
}

template<class Lookup,class Describe,class ActorTables>
Result Resolve(Track track,const Bank* receiver,std::uint32_t source,float phase,
               const float* preceding,Lookup&& lookup,Describe&& describe,ActorTables&& tables){
    if(!track||!receiver||!std::isfinite(phase)||phase<0)return {};
    const auto sourceFrames=SourceFrames(track,receiver,source);
    if(!sourceFrames)return {};
    const float last=static_cast<float>(sourceFrames-1);
    if(preceding&&(!std::isfinite(*preceding)||*preceding<0||*preceding>last))return {};
    const bool clamped=phase>last;
    if(clamped&&!preceding)return {};
    const auto at=(std::min)(phase,last);
    const auto sid=track.first->sid;
    Result result;
    const auto accept=[&](std::uintptr_t pointer){
        Asset asset;
        if(!pointer||!describe(pointer,asset)||asset.sid!=sid||!asset.frames)return false;
        if(ObservedRetarget(*receiver,source,asset)){
            result={pointer,at,false,clamped};return true;
        }
        for(auto* row=track.first;row!=track.last;++row){
            if(&nr_face_catalog::Banks[row->bank]!=receiver||row->source!=asset.source||
               row->hierarchy!=asset.hierarchy||row->frames!=asset.frames)continue;
            const auto mapped=asset.frames==sourceFrames?at:
                last>0.f?at/last*static_cast<float>(asset.frames-1):0.f;
            result={pointer,mapped,asset.source!=source||asset.frames!=sourceFrames,clamped};
            return true;
        }
        return false;
    };
    if(accept(lookup(source,sid)))return result;
    // Globals are keyed by source namespace. A loaded foreign bank can share
    // this SID with the actor's registered playable or segmented face variant.
    for(auto* row=track.first;row!=track.last;++row)
        if(&nr_face_catalog::Banks[row->bank]==receiver&&row->source!=source&&accept(lookup(row->source,sid)))return result;
    tables(accept);
    return result;
}
} // namespace nr_player_face
