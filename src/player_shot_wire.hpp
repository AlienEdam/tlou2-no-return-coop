#pragma once
#include "player_shot_muzzle_groups.hpp"
#include "player_shot_surface_fields.hpp"
#include "lib/join-run/body.hpp"
#include "lib/enemy/types.hpp"
#include "lib/method6/enemy/third_person_shots.hpp"
#include "lib/method6/enemy/weapon_bank_routes.hpp"
#include <algorithm>
#include <bit>
#include <span>

namespace standalone::player_shots {
using Id=std::uint64_t;
using Vec=std::array<float,3>;
using Span=std::span<const std::uint8_t>;
enum class Kind:std::uint8_t {Sound=1,Trail,Muzzle,Throw,ThrowEnd,Fire,ThrowTrack,ArrowBurst,MinePlace,MineRemove,Flame,Surface};
inline constexpr Id MolotovItem=0x2a3164cb4a1c95d9ULL;
inline constexpr Id PipeBombItem=0xcf576d288d014eacULL,StunBombItem=0x8502a9c43b674354ULL,SmokeBombItem=0xa2aa922866d0479dULL;
inline constexpr bool IsThrownItem(Id item){return item==MolotovItem||item==PipeBombItem||item==StunBombItem||item==SmokeBombItem;}
inline constexpr bool IsThrow(Kind k){return k==Kind::Throw||k==Kind::ThrowEnd||k==Kind::ThrowTrack;}
inline constexpr Id ArrowExplosion=0x302e14c5a8562544ULL;
inline constexpr Id TrapMineItem=0x15e921059eff70c9ULL;
inline constexpr Id FlamethrowerItem=0x4c371ccac251202fULL;
inline constexpr bool IsMine(Kind k){return k==Kind::MinePlace||k==Kind::MineRemove;}
struct Event {
    Kind kind{Kind::Sound};
    Id cue{},joint{};
    Vec start{},direction{};
    float distance{};
    std::uint8_t origin{},style{},target{},particles{};
    bool nativeDischarge{};
    std::array<float,4> rotation{};
    Id objectId{}; // Local to the originating player and current boot pair.
    Vec destination{};
    std::array<float,4> surfaceRotation{};
    player_shot_surface::Fields surface{};
    bool operator==(const Event&) const=default;
};
struct SoundAttempt {
    std::uintptr_t entry{};
    std::uint32_t generation{},bank{},ageMs{};
    Id serial{};
    unsigned oneWayMs{};
    // Local diagnosis of the selected replica item and the outstanding sound process.
    Id observedWeapon{}, issuedCue{};
    bool weaponSampled{}, actorEmitter{}, stockCredit{};
};
struct Context {
    nr_enemy::Link link{};
    native_join::Place place{};
    native_join::Scene scene{native_join::Scene::Menu};
    Id rules{},localLook{},remoteLook{},binding{}; // binding is local only
    Id peerIncarnation{}; // Other seatâ€™s current body binding from signed presence.
    unsigned oneWayMs{}; // Local measurement from the authenticated movement ping.
    std::array<std::uint8_t,32> board{};
    bool Valid() const{
        return link.hostBoot&&link.joinBoot&&link.hostBoot!=link.joinBoot&&rules&&localLook&&remoteLook&&
            native_join::SamePlace(scene,place,scene,place);
    }
    bool Fresh(Id now) const{
        return Valid()&&link.enabled&&link.connected&&LocalObservationAge(now,link.at)<=nr_enemy::LinkFreshMs;
    }
    bool Same(const Context& b) const{
        return link.hostBoot==b.link.hostBoot&&link.joinBoot==b.link.joinBoot&&link.host==b.link.host&&
            scene==b.scene&&place==b.place&&rules==b.rules&&board==b.board&&
            localLook==b.localLook&&remoteLook==b.remoteLook;
    }
    bool FromPeer(Context b) const{
        b.link.host=!b.link.host;std::swap(b.localLook,b.remoteLook);return Same(b);
    }
};
inline constexpr unsigned Life=450,Payload=210,WireSize=Payload+32;
inline constexpr unsigned MaxPayload=Payload+player_shot_surface::ExtraBytes,MaxWireSize=MaxPayload+32;
static_assert(MaxWireSize<=1200);
inline constexpr unsigned PayloadSize(Kind kind){return kind==Kind::Surface?MaxPayload:Payload;}
inline constexpr unsigned Lifetime(Kind k){
    if(k==Kind::Flame)return 800u;
    return (k==Kind::Throw||k==Kind::ThrowEnd||IsMine(k))?1800u:Life;
}
struct Packet {Context context{};Id serial{};unsigned age{};Event event{};};
inline bool Bounded(const Vec& v,float bound){
    return std::all_of(v.begin(),v.end(),[bound](float n){return std::isfinite(n)&&std::abs(n)<=bound;});
}
inline float Squared(const Vec& v){return v[0]*v[0]+v[1]*v[1]+v[2]*v[2];}
inline bool UnitRotation(const std::array<float,4>& values){
    float norm{};for(float v:values){if(!std::isfinite(v))return false;norm+=v*v;}
    return norm>.98f&&norm<1.02f;
}
inline bool Valid(const Event& e){
    if(!e.cue||!Bounded(e.start,100000.f)||!Bounded(e.direction,20000.f)||!std::isfinite(e.distance))return false;
    const auto noRotation=e.rotation==std::array<float,4>{};
    const auto noSurface=e.surfaceRotation==std::array<float,4>{};
    if(e.kind!=Kind::ThrowEnd&&e.kind!=Kind::MinePlace&&e.kind!=Kind::Surface&&!noSurface)return false;
    if(e.kind!=Kind::Surface&&e.surface!=player_shot_surface::Fields{})return false;
    // A negotiated physical discharge can label its separate Fire and Sound
    // messages with one owner ID. All other sound sources keep zero.
    const bool discharge=e.kind==Kind::Fire||(e.kind==Kind::Sound&&e.nativeDischarge);
    if(e.kind!=Kind::Surface&&!IsThrow(e.kind)&&((!discharge&&e.kind!=Kind::Flame&&e.kind!=Kind::ArrowBurst&&!IsMine(e.kind)&&e.objectId)||
       (e.kind!=Kind::Fire&&e.kind!=Kind::MinePlace&&e.destination!=Vec{})))return false;
    switch(e.kind){
    case Kind::Sound:
        return (e.nativeDischarge||nr_feedback::Discharge(e.cue)||nr_feedback::WeaponRoute(e.cue))&&
            e.origin<=2&&(e.origin||e.start==Vec{})&&!e.joint&&e.direction==Vec{}&&!e.distance&&
            !e.style&&!e.target&&!e.particles&&noRotation;
    case Kind::Trail:
        return !e.nativeDischarge&&!e.joint&&!e.origin&&!(e.style&~0x0au)&&e.target<=2&&e.particles<=7&&
            Squared(e.direction)>.0001f&&e.distance>=0&&e.distance<=20000.f&&noRotation;
    case Kind::Muzzle:{
        return player_shot_muzzle::Authored(e.cue)&&e.joint&&!e.nativeDischarge&&!e.target&&!e.particles&&!e.distance&&!e.style&&!e.origin&&
            UnitRotation(e.rotation)&&e.direction==Vec{};
    }
    case Kind::Throw:
    case Kind::ThrowEnd:
        if((!IsThrownItem(e.cue)&&!(e.kind==Kind::ThrowEnd&&e.cue==TrapMineItem))||!e.objectId||e.joint||e.nativeDischarge||e.style||e.target||
           e.particles||!Bounded(e.destination,100000.f))return false;
        if(e.kind==Kind::ThrowEnd){
            if((e.origin&~7u)||!UnitRotation(e.rotation))return false;
            if((e.origin&1u)?!UnitRotation(e.surfaceRotation):(!noSurface||e.destination!=Vec{}))return false;
            return (e.origin&2u)?std::abs(e.distance)<=20000.f:(e.direction==Vec{}&&e.distance==0.f);
        }
        return !e.origin&&!e.distance&&(noRotation||UnitRotation(e.rotation))&&Bounded(e.direction,150.f)&&
            Squared({e.destination[0]-e.start[0],e.destination[1]-e.start[1],e.destination[2]-e.start[2]})<=160000.f;
    case Kind::ThrowTrack:
        return IsThrownItem(e.cue)&&e.objectId&&!e.joint&&!e.nativeDischarge&&!e.origin&&e.style<=1&&!e.target&&
            !e.particles&&!e.distance&&e.destination==Vec{}&&Bounded(e.direction,150.f)&&(noRotation||UnitRotation(e.rotation));
    case Kind::Fire:
        return e.cue!=FlamethrowerItem&&!e.nativeDischarge&&(e.style==0||e.style==1||e.style==3)&&!e.target&&!e.particles&&!e.distance&&!(e.origin&~15u)&&
            ((e.origin&1u)||e.start==Vec{})&&((e.origin&2u)?UnitRotation(e.rotation):noRotation)&&
            ((e.origin&4u)?Bounded(e.destination,100000.f):e.destination==Vec{})&&
            ((e.origin&8u)?Bounded(e.direction,20000.f):e.direction==Vec{});
    case Kind::ArrowBurst:
        return e.objectId&&e.cue==ArrowExplosion&&!e.nativeDischarge&&!e.style&&!e.target&&!e.particles&&
            e.distance==-1.f&&!e.origin&&e.direction==Vec{}&&noRotation;
    case Kind::MinePlace:
        return e.objectId&&e.cue==TrapMineItem&&!e.nativeDischarge&&!e.joint&&e.style<=1&&!e.target&&!e.particles&&
            e.distance>=0.f&&e.distance<=5.f&&e.origin<=1&&UnitRotation(e.rotation)&&(noSurface||UnitRotation(e.surfaceRotation))&&
            (noSurface?e.destination==Vec{}:(Bounded(e.destination,100000.f)&&
            Squared({e.destination[0]-e.start[0],e.destination[1]-e.start[1],e.destination[2]-e.start[2]})<=100.f))&&
            Squared(e.direction)>.98f&&Squared(e.direction)<1.02f;
    case Kind::MineRemove:
        return e.objectId&&e.cue==TrapMineItem&&!e.nativeDischarge&&!e.joint&&!e.style&&!e.target&&!e.particles&&
            !e.distance&&!e.origin&&e.start==Vec{}&&e.direction==Vec{}&&noRotation;
    case Kind::Flame:
        return e.cue==FlamethrowerItem&&e.objectId&&!e.nativeDischarge&&!e.joint&&e.style<=1&&!e.target&&!e.particles&&
            !e.distance&&!e.origin&&e.start==Vec{}&&e.direction==Vec{}&&noRotation;
    case Kind::Surface:
        return player_shot_surface::ValidFields(e);
    }
    return false;
}
inline bool ReadyForWire(const Event& e){
    return Valid(e)&&(e.kind!=Kind::Trail||(e.particles&&e.distance>.01f));
}
inline bool Marker(Span bytes){
    return bytes.size()>=4&&bytes[0]=='N'&&bytes[1]=='P'&&bytes[2]=='F'&&bytes[3]=='2';
}
using PayloadData=std::array<std::uint8_t,MaxPayload>;
inline PayloadData Encode(const Packet& p){
    PayloadData bytes{};std::size_t at{};
    auto put=[&](Id value,unsigned size){for(unsigned i=0;i<size;++i)bytes[at++]=static_cast<std::uint8_t>(value>>(8*i));};
    const auto& c=p.context;const auto& e=p.event;
    put(0x3246504e,4);put(static_cast<unsigned>(e.kind),1);put(c.link.host?1:2,1);put(static_cast<unsigned>(c.scene),1);put(e.nativeDischarge,1);
    put(c.link.hostBoot,8);put(c.link.joinBoot,8);put(c.place.node,8);put(c.place.sub,8);put(c.place.start,4);put(c.rules,8);
    for(auto b:c.board)put(b,1);
    put(c.localLook,8);put(c.remoteLook,8);put(p.serial,8);put(p.age,2);
    put(e.origin,1);put(e.style,1);put(e.target,1);put(e.particles,1);put(e.cue,8);put(e.joint,8);
    for(float f:e.start)put(std::bit_cast<std::uint32_t>(f),4);
    for(float f:e.direction)put(std::bit_cast<std::uint32_t>(f),4);
    put(std::bit_cast<std::uint32_t>(e.distance),4);
    for(float f:e.rotation)put(std::bit_cast<std::uint32_t>(f),4);
    put(e.objectId,8);for(float f:e.destination)put(std::bit_cast<std::uint32_t>(f),4);
    for(float f:e.surfaceRotation)put(std::bit_cast<std::uint32_t>(f),4);
    if(e.kind==Kind::Surface){
        const auto putFloats=[&](const auto& values){for(float f:values)put(std::bit_cast<std::uint32_t>(f),4);};
        putFloats(e.surface.travel);putFloats(e.surface.face);putFloats(e.surface.uv);putFloats(e.surface.lanes);
        put(e.surface.tableHash,8);put(e.surface.selected,8);put(e.surface.outputs,1);
        put(e.surface.decal.group,8);put(std::bit_cast<std::uint32_t>(e.surface.decal.size),4);
        putFloats(e.surface.decal.point);putFloats(e.surface.decal.rotation);
    }
    return bytes;
}
inline bool Decode(Span bytes,Packet& result){
    if(bytes.size()<8||!Marker(bytes)||bytes.size()!=PayloadSize(static_cast<Kind>(bytes[4]))||
       (bytes[5]!=1&&bytes[5]!=2)||bytes[7]>1)return false;
    std::size_t at=4;auto get=[&](unsigned size){Id value{};for(unsigned i=0;i<size;++i)value|=Id(bytes[at++])<<(8*i);return value;};
    auto real=[&]{return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    Packet p;auto& c=p.context;auto& e=p.event;
    e.kind=static_cast<Kind>(get(1));c.link.host=get(1)==1;c.scene=static_cast<native_join::Scene>(get(1));e.nativeDischarge=get(1)!=0;
    c.link.hostBoot=get(8);c.link.joinBoot=get(8);c.place.node=get(8);c.place.sub=get(8);c.place.start=static_cast<std::uint32_t>(get(4));c.rules=get(8);
    for(auto& b:c.board)b=static_cast<std::uint8_t>(get(1));
    c.localLook=get(8);c.remoteLook=get(8);p.serial=get(8);p.age=static_cast<unsigned>(get(2));
    e.origin=static_cast<std::uint8_t>(get(1));e.style=static_cast<std::uint8_t>(get(1));
    e.target=static_cast<std::uint8_t>(get(1));e.particles=static_cast<std::uint8_t>(get(1));
    e.cue=get(8);e.joint=get(8);for(auto& f:e.start)f=real();for(auto& f:e.direction)f=real();
    e.distance=real();for(auto& f:e.rotation)f=real();
    e.objectId=get(8);for(auto& f:e.destination)f=real();
    for(auto& f:e.surfaceRotation)f=real();
    if(e.kind==Kind::Surface){
        const auto getFloats=[&](auto& values){for(float& f:values)f=real();};
        getFloats(e.surface.travel);getFloats(e.surface.face);getFloats(e.surface.uv);getFloats(e.surface.lanes);
        e.surface.tableHash=get(8);e.surface.selected=get(8);e.surface.outputs=static_cast<std::uint8_t>(get(1));
        e.surface.decal.group=get(8);e.surface.decal.size=real();
        getFloats(e.surface.decal.point);getFloats(e.surface.decal.rotation);
    }
    if(at!=bytes.size()||!p.serial||p.age>Lifetime(e.kind)||!c.Valid()||!ReadyForWire(e))return false;
    result=p;return true;
}
}
