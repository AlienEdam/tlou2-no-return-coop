#pragma once
#include "lib/run-join/encounter-join/weapon_art_catalog.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace standalone::player_shot_surface {
using Quad=std::array<float,4>;
struct DecalFields {
    std::uint64_t group{};
    float size{};
    Quad point{},rotation{};
    bool operator==(const DecalFields&)const=default;
};
struct Fields {
    std::array<float,3> travel{};
    Quad face{};
    std::array<float,2> uv{};
    Quad lanes{};
    std::uint64_t tableHash{},selected{};
    std::uint8_t outputs{};
    DecalFields decal{};
    bool operator==(const Fields&) const=default;
};
inline constexpr unsigned BasicBytes=69,DecalBytes=44,ExtraBytes=BasicBytes+DecalBytes;
inline constexpr std::uint8_t Decal=1,Sound=2,ParticleA=4,ParticleB=8;

inline bool Firearm(std::uint64_t weapon){
    const auto* art=encounter_join::FindWeaponArt(weapon);
    if(!art)return false;
    for(unsigned i=0;i<art->count;++i){
        const std::string_view package=encounter_join::WeaponPackages[art->packages[i]];
        if(package=="pistol-base"||package=="rifle-base"||package.starts_with("shotgun-"))return true;
    }
    return false;
}
template<std::size_t N> inline bool Finite(const std::array<float,N>& v,float limit){
    return std::all_of(v.begin(),v.end(),[limit](float n){return std::isfinite(n)&&std::abs(n)<=limit;});
}
template<std::size_t N> inline bool Unit(const std::array<float,N>& v){
    float squared{};for(float x:v)squared+=x*x;
    return std::isfinite(squared)&&squared>.98f&&squared<1.02f;
}
inline bool ValidStamp(const DecalFields& decal){
    return decal.group&&(decal.size==0.f||decal.size==.5f||decal.size==1.f||decal.size==2.f)&&
           Finite(decal.point,100000.f)&&std::abs(decal.point[3])<=2.f&&Unit(decal.rotation);
}
inline constexpr unsigned DirectFace=4,Tangent=8;
template<class E> inline bool Geometry(const E& e){
    if(!e.cue||!Firearm(e.joint)||e.origin>15u||e.style>63u||((e.origin&1u)&&e.objectId)||
       e.target||e.particles||e.nativeDischarge||e.distance!=0.f||
       ((e.origin&Tangent)?(!Finite(e.surfaceRotation,2.f)||!(e.origin&DirectFace)):e.surfaceRotation!=Quad{}))return false;
    // A stock material ray refines the original ordinary bullet contact locally.
    if(!Finite(e.start,100000.f)||!Finite(e.destination,100000.f)||!Unit(e.direction)||
       !Unit(e.surface.travel)||!Unit(e.rotation)||!Finite(e.surface.face,65536.f)||
       !Finite(e.surface.uv,65536.f)||!Finite(e.surface.lanes,2.f)||(!(e.origin&DirectFace)&&e.surface.face[1]!=e.surface.face[3]))return false;
    float gap{};for(unsigned i=0;i<3;++i){const float d=e.start[i]-e.destination[i];gap+=d*d;}
    return gap<=2.f*2.f;
}
template<class E> inline bool ValidFields(const E& e){
    if(e.surface.outputs&Decal){
        if(!ValidStamp(e.surface.decal))return false;
        float drift{};for(unsigned i=0;i<3;++i){const float d=e.start[i]-e.surface.decal.point[i];drift+=d*d;}
        if(drift>4.f)return false;
    }else if(e.surface.decal!=DecalFields{})return false;
    return Geometry(e)&&e.surface.outputs<16&&(e.surface.outputs||e.surface.selected)&&
           (e.surface.tableHash||(!e.surface.selected&&!(e.surface.outputs&~Decal)))&&
           (!(e.origin&1u)||!(e.surface.outputs&Decal));
}
} // namespace standalone::player_shot_surface
