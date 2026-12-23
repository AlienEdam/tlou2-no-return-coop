#pragma once
#include "coop_profile.hpp"
#include "human_clip_residency.hpp"
#include "lib/method6/enemy/human_replay.hpp"
#include <Windows.h>
#include <algorithm>
#include <cmath>

namespace standalone::human_clip {
using Rig=nr_replay::human::Rig;
inline std::atomic<bool> stockMode{};
inline std::atomic<Id> retargetImage{};
inline void ReadLookupOption(const wchar_t* ini){
    wchar_t word[16]{};
    GetPrivateProfileStringW(coop_profile::Section(ini),L"HumanClipLookup",L"strict",word,16,ini);
    stockMode.store(_wcsicmp(word,L"stock")==0);
}
inline void ConfigureRetarget(Id image){
    for(const auto& p:retail::human_clip::RetargetPins)if(!pin_match::Matches(image,p)){retargetImage=0;return;}
    retargetImage=image;
}
enum class Decision : unsigned {
    Same, Mapped, Strict, NoTableAsset, WrongSid, WrongSource, Data, Unproven, Disabled, SourceRig,
    Layout, Mask, Map, Scale, Count
};
inline constexpr std::array decisionNames{"same hierarchy","stock ordered map","strict hierarchy","no bound table asset",
    "wrong SID","wrong source","unreadable or invalid clip","unproven rig pair","retarget disabled","source rig unavailable",
    "pose dimensions","segment masks","joint map","translation scale"};
static_assert(decisionNames.size()==static_cast<unsigned>(Decision::Count));

// These are the two read-only lookups used by ordinary op 7. Only use a source handle
// which is already resolved. Neither getter creates a package want or retains a resource.
inline Id OrderedRow(Id image,unsigned source,unsigned target){
    using Fn=Id(__fastcall*)(unsigned,unsigned);
    __try{return reinterpret_cast<Fn>(image+retail::human_clip::OrderedRow)(source,target);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline Id ResidentSkeleton(Id image,unsigned source){
    using Fn=void*(__fastcall*)(void*,unsigned);
    alignas(16) std::array<Id,4> result{};
    __try{reinterpret_cast<Fn>(image+retail::human_clip::ResidentSkeleton)(result.data(),source);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
    return result[2];
}
struct StockTables {
    decltype(&OrderedRow) row{OrderedRow};
    decltype(&ResidentSkeleton) skeleton{ResidentSkeleton};
};
struct Layout {
    std::uint16_t joints{},poseJoints{},floats{};
    std::uint8_t segments{},pad{};
    std::uint16_t masks{};
    bool Bounded()const{
        return joints&&joints<=1024&&poseJoints&&poseJoints<=1024&&floats<=4096&&segments&&segments<=16&&masks&&masks<=1024;
    }
};
static_assert(sizeof(Layout)==10);
struct Pair {
    unsigned source{},authored{};
    Rig body{};
    bool operator==(const Pair&)const=default;
};
template<class Read,class Row,class Source>
Decision CheckPair(const Pair& pair,Id target,Id image,Read read,Row rowFor,Source sourceFor){
    if(!image||!pair.body||!pair.source||!pair.authored||pair.source==pair.body.skeleton)return Decision::Unproven;
    std::uint8_t enabled{};
    if(!read(image+retail::human_clip::RetargetEnabled,enabled)||!enabled)return Decision::Disabled;
    const auto row=rowFor(image,pair.source,pair.body.skeleton);
    unsigned from{},to{};std::uint16_t flags{};
    if(!row||!read(row+8,from)||!read(row+12,to)||from!=pair.source||to!=pair.body.skeleton||
       !read(row+0x38,flags)||flags)return Decision::Unproven;
    const auto source=sourceFor(image,pair.source);
    unsigned sourceId{},sourceHierarchy{},sourceJoints{},targetId{},targetJoints{};Id sh{},th{};
    if(!source||!read(source+0x34,sourceId)||sourceId!=pair.source||!read(source+0x38,sourceHierarchy)||
       sourceHierarchy!=pair.authored||!read(source+0x50,sh)||!sh||!read(sh+4,sourceHierarchy)||
       sourceHierarchy!=pair.authored)return Decision::SourceRig;
    if(!read(target+0x34,targetId)||targetId!=pair.body.skeleton||!read(target+0x48,targetJoints)||
       targetJoints!=pair.body.joints||!read(target+0x50,th)||!th||!read(th+4,targetId)||targetId!=pair.body.hierarchy)
        return Decision::Layout;
    Layout donor{},receiver{};unsigned poseBytes{};Id pose{};std::uint8_t byte{};
    if(!read(sh+0x10,donor)||!donor.Bounded()||!read(th+0x10,receiver)||!receiver.Bounded()||
       !read(source+0x48,sourceJoints)||!sourceJoints||sourceJoints>512||
       !read(source+0x94,poseBytes)||!poseBytes||poseBytes>1024*1024||!read(source+0x78,pose)||!pose||
       !read(pose,byte)||!read(pose+poseBytes-1,byte))return Decision::Layout;
    float scale{};Id map{},segments{};
    if(!read(row+0x3c,scale)||!std::isfinite(scale)||scale<=0)return Decision::Scale;
    if(!read(row+0x18,map)||!map||!read(map,byte))return Decision::Map;
    if(!read(row+0x40,segments)||!segments)return Decision::Mask;
    bool mapped=false;
    for(unsigned i=0;i<receiver.segments;++i){
        const auto segment=segments+32ull*i;
        Id data{},bits{},first{},last{};unsigned words{};
        if(!read(segment,data)||!data||!read(segment+8,bits)||!bits||bits>512||
           !read(segment+0x18,words)||words!=(bits+63)/64||!read(data,first)||!read(data+8ull*(words-1),last))
            return Decision::Mask;
        const auto meaningful=(std::min)(static_cast<unsigned>(bits),static_cast<unsigned>(donor.segments));
        mapped|=(first&((Id{1}<<meaningful)-1))!=0;
    }
    return mapped?Decision::Mapped:Decision::Mask;
}
// Reuse one ordered row across adjacent clips in this builder call. No game pointer
// or authorization survives a job. A different source, hierarchy or body gets a new check.
struct JobPairs {
    Pair last{};Decision result{Decision::Unproven};bool known{};
    template<class Check> Decision Get(const Pair& p,Check check){
        if(!known||p!=last){result=check(p);last=p;known=true;}
        return result;
    }
};
template<class Read> bool ClipFits(Id asset,unsigned authored,float phase,Read read){
    Id data{};unsigned hierarchy{},bytes{},groupsAt{};std::uint16_t groups{},frames{};std::uint8_t tail{};
    return read(asset+0x38,data)&&data&&read(data+4,hierarchy)&&hierarchy==authored&&
        read(data+8,bytes)&&bytes>=0x30&&bytes<=64u*1024*1024&&read(data+0xc,groups)&&groups&&
        read(data+0x14,groupsAt)&&groupsAt>=0x30&&groupsAt<=bytes&&groups<=(bytes-groupsAt)/16&&
        read(data+bytes-1,tail)&&read(data+0x22,frames)&&frames&&std::isfinite(phase)&&phase>=0&&phase<=float(frames-1);
}
}
