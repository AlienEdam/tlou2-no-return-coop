#pragma once
#include "hit_visual_skin.hpp"
#include "enemy_wound_blood_scope.hpp"
#include <deque>

namespace standalone::hit_visuals::mask {
using skin::Frame;
namespace fx=enemy_wound_surface;
namespace id=r15_audio::identity;
constexpr Id EventType=enemy_wound_blood::Sid("part-effect"),Name=enemy_wound_blood::Sid("name"),Joint=enemy_wound_blood::Sid("joint");
struct Entry {Id type;float frame;unsigned count;const MaskPair* pairs;};
struct Message {Id clip;const Entry* event;Id auxiliary,mirror;};
static_assert(sizeof(Entry)==24&&sizeof(MaskPair)==16);
struct Source {Ptr actor;Skin recipe;bool complete;};
inline enemy_wound_fiber::Slot<Source> active;
struct Replay {Ptr actor;const Frame* frame;fx::Particle owner,result;bool attempted{},verified{};};
inline enemy_wound_fiber::Slot<Replay> replay;
using Fire=Ptr(__fastcall*)(Ptr,Ptr,Ptr);
inline Fire original{};

inline bool ReadEvent(Ptr info,Ptr actor,Source& result){
    Ptr entry{};Entry e{};
    if(!actor||enemy_wound_actor::ResolveHandle(info+0x58)!=id::BodyOf(actor)||
       !id::Read(info+0x388,entry)||!id::Read(entry,e)||e.type!=EventType||!e.count||e.count>64||!e.pairs)return false;
    result.actor=actor;result.complete=true;
    for(unsigned n=0;n<e.count;++n){
        MaskPair pair{};if(!id::Read(reinterpret_cast<Ptr>(e.pairs)+sizeof(pair)*n,pair))return false;
        if(pair.key==Name)result.recipe.group=pair.value;
        else if(pair.key==Joint)result.recipe.joint=pair.value;
        else if(!MaskScalar(pair)||result.recipe.count==MaxMaskParams)result.complete=false;
        else result.recipe.params[result.recipe.count++]=pair;
    }
    return result.recipe.group==BulletMask;
}
inline Ptr __fastcall Hook(Ptr control,Ptr out,Ptr info){
    const auto saved=GetLastError();auto* src=fx::Current();Source recipe{};
    const bool captured=src&&!src->peer&&(src->trace||src->pellet)&&ReadEvent(info,src->victim,recipe);
    auto* prior=active.Set(captured?&recipe:nullptr);SetLastError(saved);
    __try{return original(control,out,info);}
    __finally{const auto error=GetLastError();active.Set(prior);SetLastError(error);}
}
struct StableEvent {
    Id joint{};unsigned count{};std::array<MaskPair,MaxMaskParams+2> pairs{};Entry entry{};
};
inline const Entry* Build(Id joint,const Skin& recipe){
    // The native tracker can retain the event pointer after FireEffect returns.
    // Intern immutable authored parameters. An event has no actor pointer or world coordinates.
    static std::mutex lock;static std::deque<StableEvent> events;
    std::lock_guard guard(lock);
    if(!joint||recipe.count>MaxMaskParams)return nullptr;
    for(const auto& e:events)if(e.joint==joint&&e.count==recipe.count&&
       std::equal(recipe.params.begin(),recipe.params.begin()+recipe.count,e.pairs.begin()+2))return &e.entry;
    if(events.size()>=1024)return nullptr;
    auto& e=events.emplace_back();e.joint=joint;e.count=recipe.count;e.pairs[0]={Name,BulletMask};e.pairs[1]={Joint,joint};
    std::copy_n(recipe.params.begin(),recipe.count,e.pairs.begin()+2);
    e.entry={EventType,0,recipe.count+2,e.pairs.data()};return &e.entry;
}
inline Verdict Issue(Ptr base,Ptr actor,Id joint,const Skin& recipe,Replay& watched){
    Ptr control{},table{},slot{};const auto* entry=Build(joint,recipe);
    if(!entry||!id::Read(actor+0x1c8,control)||!control||!id::Read(control,table)||
       !id::Read(table+0x48,slot)||slot!=base+0x38a260||!original)return {Decision::Refused,"model has no verified part-effect control"};
    using Ctor=void(__fastcall*)(void*);using Populate=void(__fastcall*)(Ptr,const Message*,void*);
    alignas(32) std::array<unsigned char,0x400> info{};alignas(16) std::array<Id,2> result{};
    const Message msg{0,entry,0,0};
    auto* previous=replay.Set(&watched);
    __try{
        __try{
            reinterpret_cast<Ctor>(base+0x1c2ec30)(info.data());
            reinterpret_cast<Populate>(base+0x1b0c160)(actor,&msg,info.data());
            if(enemy_wound_actor::ResolveHandle(reinterpret_cast<Ptr>(info.data())+0x58)!=id::BodyOf(actor))
                return {Decision::Refused,"part-effect builder did not bind the original model"};
            original(control,reinterpret_cast<Ptr>(result.data()),reinterpret_cast<Ptr>(info.data()));
            return watched.verified?Verdict{Decision::Presented,nullptr,"verified actor part-effect mask emitter on measured joint frame"}:
                Verdict{Decision::Refused,"authored mask returned without a verified measured emitter"};
        }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return {Decision::Refused,"part-effect mask result indeterminate"};}
    }__finally{replay.Set(previous);}
}
}
