#pragma once
// Method6 r10 (stage B0): observe-only record of animation state-layer requests for synced
// infected. Pure part: pins, params summary, aggregation and JSON. No native access here.
// Evidence: research/native-animation-state-20261112/method6-enemy-research-20261117/STAGE-B-COMMANDS.txt
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <Windows.h>

namespace nr_enemy::segmented::probe {
inline constexpr std::uintptr_t FadeRva=0x1602980,TransitionRva=0x16048d0,ResolvedRva=0x1604a20;
inline constexpr std::uint64_t FadeFnv40=0x946ac4b7dbc0edd4ULL,TransitionFnv40=0x38e7bb8ab45b06deULL,ResolvedFnv40=0xd6523bc838bdefd6ULL;
// State layer: SID +0x20, request records layer+RecordBase+i*RecordStride, count +0x614.
inline constexpr std::uintptr_t LayerSid=0x20,RequestCount=0x614,RecordStride=0x140,RecordParams=0x70,RecordSid=0x190,
    RecordId=0x1a0,RecordKind=0x1a4,Tracks=0x638,TrackCount=0x640,InstanceSid=0x108,InstanceFade=0x18c,InstancePhase=0x19c;
// Character anim container actor+0x1b8: registry count +0x20, records +0x28 (stride 0x20: SID, layer, enabled +0x14).
inline constexpr std::uintptr_t Container=0x1b8,RegistryCount=0x20,Registry=0x28,RegistryStride=0x20;
inline constexpr unsigned ParamsBytes=0x120;
// r30: the layer's first track's instances (as FollowSamples): up to four animation SIDs with fade and phase.
struct Top {std::uint16_t count{};std::array<std::uint64_t,4> sid{};std::array<float,4> fade{},phase{};};
template<class ReadFn> bool ReadTop(std::uintptr_t layer,Top& t,ReadFn&& read){
    std::uintptr_t tracks{},track{},instances{};t={};
    if(!layer||!read(layer+0x638,&tracks,8)||!tracks||!read(tracks,&track,8)||!track||!read(track,&instances,8)||!instances||!read(track+0x12,&t.count,2))return false;
    for(unsigned i=0;i<(t.count<4?t.count:4u);++i){std::uintptr_t inst{};
        if(read(instances+8ull*i,&inst,8)&&inst){read(inst+0x108,&t.sid[i],8);read(inst+0x18c,&t.fade[i],4);read(inst+0x19c,&t.phase[i],4);}}
    return true;
}
inline bool SehRead(std::uintptr_t at,void* out,std::size_t n){if(at<0x10000)return false;__try{std::memcpy(out,reinterpret_cast<const void*>(at),n);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
enum Kind : std::uint8_t {KindTransition=2,KindResolved=3,KindFade=4};
inline constexpr std::uint8_t RoleCopy=0,RoleHost=1,RoleRefused=2; // r12: refused = copy request blocked during replay
enum QClass : std::uint8_t {QZero=0,QPointer=1,QOther=2};
// Qwords +0x00..+0x48 (BoundFrame apRef) and +0xb0..+0xd8; words +0xe0..+0x100; bytes +0x104..+0x118;
// six vec4 +0x50..+0xb0.
inline constexpr unsigned BoundQwords=10,TailQwords=6,Qwords=BoundQwords+TailQwords,Words=9,Flags=21,Vectors=24;
struct Params {
    std::array<std::uint8_t,Qwords> cls{};std::array<std::uint64_t,Qwords> value{};
    std::array<std::uint32_t,Words> words{};std::array<std::uint8_t,Flags> flags{};std::array<float,Vectors> vectors{};
};
inline std::uintptr_t QwordOffset(unsigned i){return i<BoundQwords?i*8u:0xb0u+(i-BoundQwords)*8u;}
// Pointer values are never kept: only their class. isPointer decides committed, readable memory.
template<class IsPointer> Params Summarize(const std::uint8_t* p,IsPointer&& isPointer){
    Params out{};
    for(unsigned i=0;i<Qwords;++i){std::uint64_t v{};std::memcpy(&v,p+QwordOffset(i),8);
        if(!v)out.cls[i]=QZero;else if(isPointer(v))out.cls[i]=QPointer;else {out.cls[i]=QOther;out.value[i]=v;}}
    std::memcpy(out.words.data(),p+0xe0,sizeof out.words);std::memcpy(out.flags.data(),p+0x104,sizeof out.flags);
    std::memcpy(out.vectors.data(),p+0x50,sizeof out.vectors);return out;
}
struct Stat {std::uint8_t role{},kind{};std::uint32_t caller{};std::uint64_t layer{},sid{},count{};};
struct Sample {
    std::uint8_t role{},kind{};bool params{},queued{},followed{};std::uint32_t caller{},slot{};std::uint32_t thread{};
    std::uint64_t layer{},sid{},queuedSid{},at{};std::uintptr_t layerPtr{};Params p{};
    std::uint16_t instances{};std::array<std::uint64_t,4> instanceSid{};std::array<float,4> fade{},phase{};
};
struct LayerSeen {std::uint8_t role{},cls{},enabled{};std::uint64_t sid{};};
class Table {
public:
    static constexpr unsigned StatCapacity=128,SampleCapacity=96,SamplesPerRole=48,LayerCapacity=32;
    void Count(std::uint8_t role,std::uint8_t kind,std::uint32_t caller,std::uint64_t layer,std::uint64_t sid){
        for(auto& s:stats_)if(s.count&&s.role==role&&s.kind==kind&&s.caller==caller&&s.layer==layer&&s.sid==sid){++s.count;return;}
        for(auto& s:stats_)if(!s.count){s={role,kind,caller,layer,sid,1};return;}
        ++statOverflow_;
    }
    Sample* Take(std::uint8_t role){
        auto& taken=role?hostTaken_:copyTaken_;
        if(taken>=SamplesPerRole||used_>=SampleCapacity){++sampleSkipped_;return nullptr;}
        ++taken;auto* s=&samples_[used_++];*s={};s->role=role;return s;
    }
    void NoteLayer(std::uint8_t role,std::uint64_t sid,std::uint8_t cls,std::uint8_t enabled){
        for(unsigned i=0;i<layersUsed_;++i){const auto& l=layers_[i];if(l.sid==sid&&l.role==role&&l.cls==cls)return;}
        if(layersUsed_<LayerCapacity)layers_[layersUsed_++]={role,cls,enabled,sid};else ++layerOverflow_;
    }
    template<class F> void ForPending(F&& f){for(unsigned i=0;i<used_;++i)if(!samples_[i].followed)f(samples_[i]);}
    unsigned Samples()const{return used_;}
    std::uint64_t StatOverflow()const{return statOverflow_;}
    std::string Json()const{
        std::string o="\"layers\":[";bool first=true;
        for(unsigned i=0;i<layersUsed_;++i){const auto& l=layers_[i];if(!first)o+=',';first=false;
            o+="{\"role\":\""+Role(l.role)+"\",\"sid\":\""+Hex(l.sid)+"\",\"class\":"+std::to_string(l.cls)+",\"enabled\":"+std::to_string(l.enabled)+"}";}
        o+="],\"layerOverflow\":"+std::to_string(layerOverflow_)+",\"statOverflow\":"+std::to_string(statOverflow_)+",\"sampleSkipped\":"+std::to_string(sampleSkipped_)+",\"table\":[";
        std::array<const Stat*,StatCapacity> sorted{};unsigned n{};for(const auto& s:stats_)if(s.count)sorted[n++]=&s;
        std::sort(sorted.begin(),sorted.begin()+n,[](const Stat* a,const Stat* b){return a->count>b->count;});
        for(unsigned i=0;i<n;++i){const auto& s=*sorted[i];if(i)o+=',';
            o+="{\"role\":\""+Role(s.role)+"\",\"kind\":"+std::to_string(s.kind)+",\"layer\":\""+Hex(s.layer)+"\",\"sid\":\""+Hex(s.sid)
                +"\",\"caller\":\""+Hex(s.caller)+"\",\"count\":"+std::to_string(s.count)+"}";}
        o+="],\"samples\":[";
        for(unsigned i=0;i<used_;++i){const auto& s=samples_[i];if(i)o+=',';o+=SampleJson(s);}
        return o+"]";
    }
    static std::string Hex(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
    static std::string Role(std::uint8_t r){return r==RoleRefused?"refused":r?"host":"copy";}
    static std::string Float(float f){char b[32]{};std::snprintf(b,sizeof b,"%.4g",static_cast<double>(f));return b;}
    static std::string SampleJson(const Sample& s){
        std::string o="{\"role\":\""+Role(s.role)+"\",\"kind\":"+std::to_string(s.kind)+",\"layer\":\""+Hex(s.layer)+"\",\"sid\":\""+Hex(s.sid)
            +"\",\"caller\":\""+Hex(s.caller)+"\",\"slot\":"+std::to_string(s.slot)+",\"thread\":"+std::to_string(s.thread)+",\"atMs\":"+std::to_string(s.at)
            +",\"queued\":"+(s.queued?"true":"false")+",\"queuedSid\":\""+Hex(s.queuedSid)+"\",\"params\":"+(s.params?"true":"false");
        if(s.params){
            o+=",\"qwords\":[";for(unsigned i=0;i<Qwords;++i){if(i)o+=',';
                o+="{\"at\":\""+Hex(QwordOffset(i))+"\",\"class\":\""+(s.p.cls[i]==QZero?"zero":s.p.cls[i]==QPointer?"pointer":"other")+"\"";
                if(s.p.cls[i]==QOther)o+=",\"value\":\""+Hex(s.p.value[i])+"\"";o+="}";}
            o+="],\"words\":[";for(unsigned i=0;i<Words;++i){if(i)o+=',';o+="\""+Hex(s.p.words[i])+"\"";}
            o+="],\"flags\":\"";for(const auto b:s.p.flags){char h[4]{};std::snprintf(h,sizeof h,"%02x",b);o+=h;}
            o+="\",\"vectors\":[";for(unsigned i=0;i<Vectors;++i){if(i)o+=',';o+=Float(s.p.vectors[i]);}o+="]";
        }
        o+=",\"followed\":"+std::string(s.followed?"true":"false")+",\"instances\":"+std::to_string(s.instances)+",\"top\":[";
        for(unsigned i=0;i<(std::min<unsigned>)(s.instances,4);++i){if(i)o+=',';
            o+="{\"sid\":\""+Hex(s.instanceSid[i])+"\",\"fade\":"+Float(s.fade[i])+",\"phase\":"+Float(s.phase[i])+"}";}
        return o+"]}";
    }
private:
    std::array<Stat,StatCapacity> stats_{};std::uint64_t statOverflow_{};
    std::array<Sample,SampleCapacity> samples_{};unsigned used_{},hostTaken_{},copyTaken_{};std::uint64_t sampleSkipped_{};
    std::array<LayerSeen,LayerCapacity> layers_{};unsigned layersUsed_{};std::uint64_t layerOverflow_{};
};
}
