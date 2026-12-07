#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace standalone::enemy_wound_blood {
using Id=std::uint64_t;
using Quad=std::array<float,4>;
enum class Kind:std::uint8_t {Spray=1,WorldDecal=2};
constexpr Id Sid(std::string_view text){
    Id value=0xcbf29ce484222325ULL;
    for(char c:text)value=(value^static_cast<unsigned char>(c))*0x100000001b3ULL;
    return value;
}
// Retail SID dictionary. This covers gun particles also spawned outside the material table.
// Gore chunks and character blood masks are intentionally left to the wound/model application.
inline constexpr std::array Groups{
    Sid("squib-blood"),Sid("squib-blood-entry-shotgun-meat"),Sid("squib-blood-exit-shotgun-meat"),
    Sid("blood-drops-burst-eff"),Sid("blood-drops-projected"),Sid("blood-burst"),Sid("blood-burst-04"),Sid("blood-burst-small"),
    Sid("blood-ribbon-splurt-eff"),Sid("blood-ribbon-stream-eff"),Sid("blood-splat-eff"),Sid("blood-splat-center-eff"),
    Sid("blood-splatter-drops-eff"),Sid("blood-splatter-wall-spray-eff"),Sid("blood-splatter-wall-spray-dense-eff"),
    Sid("blood-splatter-wall-spray-fg-eff"),Sid("blood-spread-wall-messy-eff"),Sid("blood-spread-wall-straight-eff"),
    Sid("blood-spread-wall-curved-eff"),Sid("blood-splats-drips-systemic"),Sid("blood-splats-drips-dead-systemic"),
    Sid("blood-splats-drips-dense-systemic"),Sid("blood-splats-drips-shotgun-systemic"),
    Sid("blood-splats-drips-snow-systemic"),Sid("blood-splats-drips-shotgun-snow-systemic"),
    Sid("blood-splats-drips-snow-dead-systemic"),Sid("blood-splats-glass-systemic"),Sid("blood-splats-water"),
    Sid("melee-blood-gore-minimal-eff"),Sid("melee-blood-gore-eff"),Sid("melee-blood-gore-dense-eff"),
    Sid("blood-splats-drips"),Sid("blood-splats-drips-dead"),Sid("blood-splats-drips-dense"),
    Sid("blood-splats-drips-dense-dead"),Sid("blood-splats-drips-dense-dead-systemic"),Sid("blood-splats-drips-dense-snow"),
    Sid("blood-splats-drips-dense-snow-dead-systemic"),Sid("blood-splats-drips-dense-snow-systemic"),
    Sid("blood-splats-drips-shotgun"),Sid("blood-splats-drips-shotgun-snow"),Sid("blood-splats-drips-snow"),
    Sid("blood-splats-drips-snow-1"),Sid("blood-splats-drips-snow-3"),Sid("blood-splats-drips-snow-4"),
    Sid("blood-splats-drips-snow-5"),Sid("blood-splats-drips-snow-6"),Sid("blood-splats-drips-snow-dense"),
    Sid("blood-splats-drips-snow-dense-systemic"),Sid("blood-splats-drips-thin"),
    Sid("blood-splats-drips-thin-snow"),Sid("blood-splats-drips-thin-snow-systemic"),Sid("blood-splats-drips-thin-systemic"),
    Sid("blood-splats-glass"),Sid("blood-splats-kill-field"),Sid("blood-splat-particle-projection")
};
inline bool Known(Id group){return std::find(Groups.begin(),Groups.end(),group)!=Groups.end();}
inline bool Known(Kind kind,Id group){
    if(kind==Kind::Spray&&(group==Sid("dcl-gore-drip-spawner")||group==Sid("blood-dismember-limbs")||
       group==Sid("blood-dismember-limbs-shambler-uparm")||group==Sid("blood-dismember-limbs-shambler-lowarm")))return true;
    if(kind==Kind::WorldDecal&&(group==Sid("dcl-blood-splatters")||group==Sid("dcl-blood-smear")))return true;
    return Known(group);
}
// A CPU decal pool groups stamps by the 64-bit key in the struck collision resource.
// Only non-address identifiers cross seats. Retail compares this key and never dereferences it.
inline bool ResourceKey(Id key){return (key>>48)!=0&&(key>>48)!=0xffff;}
struct Fields {
    Kind kind{};
    Id group{},material{},mesh{};
    std::uint8_t effectClass{},noMesh{},hasParams{},hasFace{};
    Quad point{},rotation{},face{};
    // The stock bullet material emits these three directions and the contact tint.
    std::array<Quad,4> parameter{};
    float scale{},amount{};
    bool operator==(const Fields&)const=default;
};
inline constexpr unsigned WireBytes=5+3*8+7*16+2*4;
inline bool Bounded(const Quad& q,float limit){
    return std::all_of(q.begin(),q.end(),[limit](float value){return std::isfinite(value)&&std::abs(value)<=limit;});
}
inline bool Rotation(const Quad& q){
    if(!Bounded(q,1.002f))return false;
    float norm{};for(float v:q)norm+=v*v;
    return norm>.98f&&norm<1.02f;
}
inline bool Valid(const Fields& e){
    if((e.kind!=Kind::Spray&&e.kind!=Kind::WorldDecal)||!e.group||(!Known(e.kind,e.group)&&!e.material)||
       e.effectClass>63||e.noMesh>1||e.hasParams>1||e.hasFace>1||(!e.material&&(e.effectClass||e.noMesh))||
       !Rotation(e.rotation)||!Bounded(e.point,e.kind==Kind::Spray?10.f:100000.f)||std::abs(e.point[3])>2.f||
       !std::isfinite(e.amount)||std::abs(e.amount)>16.f)return false;
    if(!e.hasParams&&(e.parameter!=decltype(e.parameter){}||e.amount))return false;
    for(const auto& p:e.parameter)if(!Bounded(p,65536.f))return false;
    if(!e.hasFace&&e.face!=Quad{})return false;
    if(e.kind==Kind::Spray)return !e.mesh&&!e.scale&&!e.hasFace;
    return !e.hasParams&&ResourceKey(e.mesh)&&Bounded(e.face,65536.f)&&
           (e.scale==0.f||e.scale==.5f||e.scale==1.f||e.scale==2.f);
}
template<class P> inline void Put(const Fields& e,P& put){
    put(static_cast<unsigned>(e.kind),1);put(e.effectClass,1);put(e.noMesh,1);put(e.hasParams,1);put(e.hasFace,1);
    put(e.group,8);put(e.material,8);put(e.mesh,8);
    const auto pack=[&](const Quad& q){for(float n:q)put(std::bit_cast<std::uint32_t>(n),4);};
    pack(e.point);pack(e.rotation);pack(e.face);for(const auto& p:e.parameter)pack(p);
    put(std::bit_cast<std::uint32_t>(e.scale),4);put(std::bit_cast<std::uint32_t>(e.amount),4);
}
template<class G> inline bool Get(Fields& e,G& get){
    e.kind=static_cast<Kind>(get(1));e.effectClass=static_cast<std::uint8_t>(get(1));
    e.noMesh=static_cast<std::uint8_t>(get(1));e.hasParams=static_cast<std::uint8_t>(get(1));e.hasFace=static_cast<std::uint8_t>(get(1));
    e.group=get(8);e.material=get(8);e.mesh=get(8);
    const auto number=[&]{return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    const auto unpack=[&](Quad& q){for(auto& v:q)v=number();};
    unpack(e.point);unpack(e.rotation);unpack(e.face);for(auto& p:e.parameter)unpack(p);
    e.scale=number();e.amount=number();return Valid(e);
}
inline std::string Details(const Fields& e){
    const auto array=[](const Quad& q){return "["+std::to_string(q[0])+","+std::to_string(q[1])+","+
                                             std::to_string(q[2])+","+std::to_string(q[3])+"]";};
    return std::string("{\"kind\":\"")+(e.kind==Kind::Spray?"blood-emitter":"blood-world-decal")+
        "\",\"group\":\""+std::to_string(e.group)+"\",\"material\":\""+std::to_string(e.material)+
        "\",\"mesh\":\""+std::to_string(e.mesh)+"\",\"point\":"+array(e.point)+",\"rotation\":"+array(e.rotation)+
        ",\"face\":"+(e.hasFace?array(e.face):"null")+",\"scale\":"+std::to_string(e.scale)+
        ",\"effectClass\":"+std::to_string(e.effectClass)+",\"noMesh\":"+std::to_string(e.noMesh)+
        ",\"parameters\":"+(e.hasParams?"["+array(e.parameter[0])+","+array(e.parameter[1])+","+
            array(e.parameter[2])+","+array(e.parameter[3])+"]":"null")+",\"amount\":"+std::to_string(e.amount)+"}";
}
} // namespace standalone::enemy_wound_blood
