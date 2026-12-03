#pragma once
#include "assault_clock.hpp"
#include <bit>
#include "native-join-run/native_memory.hpp"
#include "run-join/native-encounter-start/pins.hpp"

namespace standalone::assault_clock::retail {
namespace mem=native_join::native;
constexpr Id TimerType=0x29338b6c39286b02ULL;
constexpr std::uintptr_t TickSite=0x1e221a0,SchemaSite=0x1574c00,ClockSite=0x1e1b020,SecondsScale=0x2af562c,ClockService=0x4250bb8;
constexpr std::array Pins{
    encounter_start_pin::Target{"script instance timer tick",TickSite,39,0x0cf6353a731c0a6cULL},
    encounter_start_pin::Target{"active timer descriptors",0x1e22280,36,0x4add12d0d212bffcULL},
    encounter_start_pin::Target{"timer float offset",0x1e2230d,40,0x65cc50c45929deb1ULL},
    encounter_start_pin::Target{"stock timer field update",0x1e2233d,68,0x321d7987d9c77f73ULL},
    encounter_start_pin::Target{"script asset resolver",SchemaSite,35,0x592f060f721a3b59ULL},
    encounter_start_pin::Target{"script clock resolver",ClockSite,40,0xe549326c2a977792ULL},
    encounter_start_pin::Target{"fixed-point clock seconds",SecondsScale,4,0xe522d3b33f9d7e7cULL},
    encounter_start_pin::Target{"script timer pause bits",0x1e222b7,46,0x126339dd7cf1cafULL}
};
inline bool Address(Id p,Id offset=0){return p>=0x10000&&p<=UINTPTR_MAX-offset;}
struct Description {
    Id name{},unused{},type{};std::int16_t offset{};std::uint8_t flags{};
};
static_assert(offsetof(Description,type)==0x10&&offsetof(Description,flags)==0x1a);
struct Field {Id descriptor{};std::uint16_t offset{};std::uint8_t ordinal{};};
struct Layout {Id schema{},entries{};unsigned count{};std::array<Field,3> fields{};};
inline bool Match(const Description& d,Id field){
    return d.name==field&&d.type==TimerType&&(d.flags&1)&&d.offset>=0&&(d.offset&3)==0;
}
inline bool MapFields(Script script,Id schema,Layout& cache){
    Id list{},entries{};unsigned count{};
    if(!Address(schema,16)||!mem::Read(schema+8,list)||!Address(list,16)||!mem::Read(list+4,count)||!count||count>256||
       !mem::Read(list+8,entries)||!Address(entries,count*0x30ULL))return false;
    if(cache.schema==schema&&cache.entries==entries&&cache.count==count)return true;
    Layout found{schema,entries,count};unsigned ordinal{};unsigned covered{};
    const auto& names=Variables[Index(script)];
    for(unsigned i=0;i<count;++i){
        Description descriptor{};const auto address=entries+0x30ULL*i;
        if(!mem::Read(address,descriptor))return false;
        if(descriptor.type!=TimerType||!(descriptor.flags&1))continue;
        for(unsigned j=0;j<Count(script);++j)if(descriptor.name==names[j]){
            if(found.fields[j].descriptor||!Match(descriptor,names[j])||ordinal>=4)return false;
            for(const auto& prior:found.fields)if(prior.descriptor&&prior.offset==descriptor.offset)return false;
            found.fields[j]={address,static_cast<std::uint16_t>(descriptor.offset),static_cast<std::uint8_t>(ordinal)};
            ++covered;
        }
        ++ordinal;
    }
    if(covered!=Count(script))return false;
    cache=found;return true;
}
struct Owner {
    Id instance{},script{},state{},values{},handle{},process{};std::uint32_t generation{};
    bool operator==(const Owner&)const=default;
};
inline bool OwnerOf(Id instance,Owner& out){
    Owner o{};o.instance=instance;
    if(!Address(instance,0x3d2)||!mem::Read(instance+0x18,o.script)||(o.script!=Hud&&o.script!=Manager)||
       !mem::Read(instance+0x38,o.state)||!o.state||!mem::Read(instance+0x58,o.handle)||!Address(o.handle,16)||
       !mem::Read(instance+0x60,o.generation)||!o.generation||!mem::Read(o.handle+8,o.process)||!Address(o.process,0x98)||
       !mem::Read(instance+0xa0,o.values)||!Address(o.values,0x8000)||(o.values&3))return false;
    std::uint32_t generation{};
    if(!mem::Read(o.process+0x94,generation)||generation!=o.generation)return false;
    out=o;return true;
}
struct Sample {Frame frame{};Owner owner{};Layout layout{};};
inline bool SampleFields(const Owner& owner,Id schema,float delta,Layout& cache,Sample& sample){
    const auto script=owner.script==Manager?Script::Manager:Script::Hud;
    if(!std::isfinite(delta)||delta<0.f||!MapFields(script,schema,cache))return false;
    std::uint8_t paused{};
    if(!mem::Read(owner.instance+0x3d1,paused))return false;
    Frame frame{script,owner.state,{owner.instance,owner.generation},delta,delta>0};
    for(unsigned i=0;i<Count(script);++i){
        const auto& field=cache.fields[i];Description descriptor{};
        if(!mem::Read(field.descriptor,descriptor)||!Match(descriptor,Variables[Index(script)][i])||descriptor.offset!=field.offset||
           !mem::Read(owner.values+field.offset,frame.values[i].seconds)||!std::isfinite(frame.values[i].seconds)){
            cache={};return false;
        }
        frame.values[i].paused=(paused&(1u<<field.ordinal))!=0;
    }
    Owner again{};
    if(!OwnerOf(owner.instance,again)||again!=owner)return false;
    sample={frame,owner,cache};return true;
}
struct Services {
    Id schema{};float delta{};
};
inline bool ReadServices(Id base,const Owner& owner,Services& result){
    using Resolve=Id(__fastcall*)(Id);
    __try{
        const auto schema=reinterpret_cast<Resolve>(base+SchemaSite)(owner.instance+8);
        const auto clock=reinterpret_cast<Resolve>(base+ClockSite)(owner.instance);
        Id service{};std::int64_t delta{};float scale{};
        if(!schema||!mem::Read(base+ClockService,service)||!Address(service,0xd8)||clock!=service+0xd8||
           !mem::Read(clock+0x28,delta)||delta<0||!mem::Read(base+SecondsScale,scale)||!std::isfinite(scale)||scale<=0)return false;
        result={schema,static_cast<float>(delta)*scale};return true;
    }__except(NR_FREEZE_FILTER(50, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Commit(const Sample& sample,unsigned i,float expected,float target){
    if(i>=Count(sample.frame.script)||!std::isfinite(target)||target<=.25f)return false;
    Owner current{};const auto& field=sample.layout.fields[i];Description d{};std::uint8_t flags{};
    if(!OwnerOf(sample.owner.instance,current)||current!=sample.owner||!mem::Read(field.descriptor,d)||
       !Match(d,Variables[Index(sample.frame.script)][i])||d.offset!=field.offset||
       !mem::Read(current.instance+0x3d1,flags)||((flags&(1u<<field.ordinal))!=0)!=sample.frame.values[i].paused)return false;
    __try{
        const LONG prior=std::bit_cast<LONG>(expected);
        return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(current.values+field.offset),std::bit_cast<LONG>(target),prior)==prior;
    }__except(NR_FREEZE_FILTER(51, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
using Update=void(__fastcall*)(Id);
inline Update original{};
}
