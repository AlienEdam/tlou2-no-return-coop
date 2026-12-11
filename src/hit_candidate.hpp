#pragma once
#include "enemy_wound_blood_fields.hpp"
#include <atomic>
#include <string_view>
#include <sstream>

namespace standalone::hit_candidates {
using enemy_wound_blood::Id;
using enemy_wound_blood::Quad;
constexpr Id StockWindowMs=150;
constexpr std::array<Id,3> groups{0x4efa91beec176858ULL,enemy_wound_blood::Sid("dcl-bullet-gore-02-skin-ribbon"),
    enemy_wound_blood::Sid("dcl-bullet-drip-spawner")};
constexpr std::array names{"HitSprayParticle","HitSkinRibbon","HitDripSpawner"};
inline unsigned Index(Id group){return unsigned(std::find(groups.begin(),groups.end(),group)-groups.begin());}
inline std::atomic<unsigned> settings{};
inline bool Enabled(unsigned n){return n<groups.size()&&(settings.load(std::memory_order_relaxed)&(1u<<n));}
enum class Owner:unsigned char {Empty,Victim,Shooter,Null};
struct Recipe {
    Id group{},joint{};
    Quad point{},rotation{};
    Owner owner{};
    bool operator==(const Recipe&)const=default;
};
inline bool Valid(const Recipe& f){
    return Index(f.group)<groups.size()&&f.owner<=Owner::Null&&
        enemy_wound_blood::Bounded(f.point,12)&&f.point[3]==1&&enemy_wound_blood::Rotation(f.rotation);
}
enum Failure {Unbound,Ambiguous,OwnerUnknown,FrameUnknown,NoEmitter,Busy,Capacity,Expired,Transport,Presentation,Uncertain,SwitchOff,Retired,Unloaded,OwnerUnavailable,JointUnavailable,FrameUnavailable,Unverified,Failures};
constexpr std::array reasons{"no matching physical hit","overlapping physical hits","stock owner cannot be mapped",
    "stock frame cannot be mapped","stock returned no live emitter","hit journal busy","candidate capacity",
    "hit expired unsigned","transport refused","presentation refused","local candidate coverage uncertain","hit candidate switch off","candidate victim retired",
    "candidate resource loading","candidate owner unavailable","candidate joint unavailable","candidate victim frame unavailable",
    "candidate native submission unverified"};
struct Counters {
    std::atomic<Id> captured{},sent{},presented{},deduped{};
    std::array<std::atomic<Id>,Failures> refused{};
};
inline std::array<Counters,3> counts;
inline void Refuse(Id group,Failure why){auto n=Index(group);if(n<groups.size())++counts[n].refused[why];}
inline void Detail(Id group,const char* why,Failure fallback){
    if(why){const auto it=std::find(reasons.begin(),reasons.end(),std::string_view(why));
        if(it!=reasons.end()){Refuse(group,static_cast<Failure>(it-reasons.begin()));return;}}
    Refuse(group,fallback);
}
inline std::string Json(){
    std::ostringstream o;o<<'{';
    for(unsigned n=0;n<groups.size();++n){
        if(n)o<<',';auto& c=counts[n];Id total{};
        o<<'"'<<names[n]<<"\":{\"enabled\":"<<(Enabled(n)?"true":"false")<<",\"captured\":"<<c.captured.load()
         <<",\"sent\":"<<c.sent.load()<<",\"presented\":"<<c.presented.load()<<",\"deduped\":"<<c.deduped.load()<<",\"reasons\":{";
        for(unsigned i=0;i<Failures;++i){if(i)o<<',';const auto v=c.refused[i].load();total+=v;o<<'"'<<reasons[i]<<"\":"<<v;}
        o<<"},\"refused\":"<<total<<'}';
    }
    o<<'}';return o.str();
}
}
