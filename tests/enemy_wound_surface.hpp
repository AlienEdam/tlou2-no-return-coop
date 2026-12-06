#pragma once
#include "../src/enemy_wound_surface.hpp"
#include <cstdio>
#include <stdexcept>

namespace tests_r262_enemy_wound_surface {
namespace fx=standalone::enemy_wound_surface;
namespace blood=standalone::enemy_wound_blood;
inline void Require(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
using fx::Id;using fx::Ptr;using fx::Fields;using fx::Kind;

inline Fields Spray(){
    Fields f{};f.kind=Kind::Spray;f.group=blood::Sid("squib-blood");f.material=blood::Sid("infected-flesh");
    f.point={0,1.65f,0,1};f.rotation={0,0,0,1};f.effectClass=2;f.hasParams=1;
    f.parameter={blood::Quad{1,0,0,0},blood::Quad{0,1,0,0},blood::Quad{0,0,1,0},blood::Quad{.3f,.1f,.1f,1}};f.amount=.75f;
    return f;
}
inline Fields Wall(){
    Fields f{};f.kind=Kind::WorldDecal;f.group=blood::Sid("blood-splats-drips-systemic");
    f.mesh=blood::Sid("concrete");f.point={13,2,-4,1};f.rotation={0,0,0,1};f.scale=1;return f;
}
inline void Codec(const Fields& a){
    std::array<unsigned char,blood::WireBytes> bytes{};std::size_t cursor{};
    auto put=[&](Id n,unsigned width){for(unsigned i=0;i<width;++i){bytes.at(cursor++)=static_cast<unsigned char>(n);n>>=8;}};
    blood::Put(a,put);Require(cursor==bytes.size(),"blood packet has exactly its declared byte count");cursor=0;
    auto get=[&](unsigned width){Id n{};for(unsigned i=0;i<width;++i)n|=Id(bytes.at(cursor++))<<(8*i);return n;};
    Fields b{};Require(blood::Get(b,get)&&b==a&&cursor==bytes.size(),"blood fields round trip");
}
template<class T> inline Ptr Address(T& ref){return reinterpret_cast<Ptr>(&ref);}
template<class T> inline void Store(Ptr at,const T& value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof(value));}
struct alignas(16) Actor {
    std::array<std::uint8_t,0x180> data{};
    std::array<Ptr,2> entry{};
    explicit Actor(unsigned gen,Id uid){
        entry[1]=Address(data);Store(Address(data)+0x80,Address(entry));Store(Address(data)+0x94,gen);Store(Address(data)+0xc0,uid);
    }
};
struct alignas(8) Emitter {
    std::array<std::uint8_t,0x60> data{};
    std::array<Id,2> asset{};
    Ptr slot=Address(data);
    Emitter(unsigned generation,Id group){
        asset[1]=group;Store(slot,generation);Store(slot+0x30,group);Store(slot+0x48,Address(asset));
    }
    fx::Particle Handle(unsigned n){return {Address(slot),n,0};}
};
inline void Lineage(){
    Actor shooter(4,11),victim(6,22);auto f=Spray();Emitter a(17,f.group),unrelated(17,f.group),other(17,f.group);
    const fx::Source src{Address(shooter.data),Address(victim.data),1,f.material,2,0,false};
    const auto body=fx::identity::BodyOf(src.victim);Require(bool(body),"fixture resolves the actual NPC incarnation");
    const Ptr base=0x140000000ull,call=base+0x1b64773;const Id epoch=7;
    std::array<Ptr,16> worker{};
    auto find=[&](Ptr object,Id now=30,Id token=7){
        worker[15]=object;return fx::Worker(base,call,Address(worker),now,token);
    };
    fx::Remember(a.Handle(17),f,src,body,false,20,epoch);
    Require(find(a.slot).object==a.slot,"worker matches exact live shooter emitter");
    Require(!find(unrelated.slot).object&&!find(other.slot).object,"neighboring identical emitters never own the stamp");
    Require(!find(a.slot,30,epoch+1).object&&!find(a.slot,6021).object&&!find(a.slot,18).object,"wrong or retired encounter/age");
    Require(!fx::Worker(base,call+1,1,30,epoch).object&&!fx::Worker(base,call,1,30,0).object,"unknown stack site and disconnected epoch are never accessed");
    fx::Remember(a.Handle(17),f,{0,src.victim,0,f.material,2,0,true},body,true,31,epoch);
    Require(find(a.slot,32).replayed,"existing native source matched by network suppresses recomputed child only");
    Store(a.slot,18u);Require(!find(a.slot,33).object,"particle pool generation changed");
    Store(a.slot,17u);Store(src.victim+0x94,77u);Require(!find(a.slot,33).object,"victim actor generation changed");
}
inline void DuplicateCoverage(){
    using Key=fx::ActorKey<unsigned>;fx::Coverage<Key> cache;const Key k{13,1};fx::Particle result{};
    auto a=Spray(),s=Wall();cache.Add(k,a,true,5,{0x100000,4});cache.Add(k,a,true,6,{0x200000,4});
    auto different=a;different.material++;Require(!cache.Take(k,different,true,30,result),"different tissue is not covered");
    different=a;different.parameter[0][0]=-.8f;Require(!cache.Take(k,different,true,30,result),"different spray direction is not covered");
    different=a;different.amount=.4f;Require(!cache.Take(k,different,true,30,result),"different emission amount is not covered");
    different=a;different.point[0]+=.08f;Require(!cache.Take(k,different,true,30,result),"separate nearby pellet is not covered");
    Require(!cache.Take({13,2},a,true,30,result)&&!cache.Take({14,1},a,true,30,result),"different encounter and victim are not covered");
    Require(cache.Take(k,a,true,30,result)&&result.slot==0x100000&&cache.Take(k,a,true,30,result)&&result.slot==0x200000&&
            !cache.Take(k,a,true,30,result),"two actual pellets match twice and never a third time");
    s.hasFace=1;s.face={0,1,0,1};cache.Add(k,s,false,20);
    auto d=s;d.face={1,0,0,1};Require(!cache.Take(k,d,false,30,result),"the other surface face survives");
    d=s;d.hasFace=0;d.face={};Require(!cache.Take(k,d,false,30,result),"explicit face and missing face differ");
    Require(cache.Take(k,s,false,30,result)&&!cache.Take(k,s,false,30,result),"stock-before-network projection matches once");
    fx::Submissions<Key> rendering;const auto ticket=rendering.Start(k,s,false);
    Require(ticket&&rendering.Busy(k,s,false)&&!rendering.Busy(k,d,false)&&!rendering.Busy(k,s,true),
            "pending native stamp defers only its exact matching network submission");
    rendering.Finish(ticket);Require(!rendering.Busy(k,s,false),"submission owns no gate after returning");
}
inline void Run(){
    auto p=Spray(),s=Wall();Codec(p);Codec(s);s.hasFace=1;s.face={0,1,0,1};Codec(s);
    auto bad=p;bad.point[1]=40;Require(!blood::Valid(bad),"relative emitter outside victim bounds");
    bad=p;bad.group=123;bad.material=0;Require(!blood::Valid(bad),"arbitrary emitter requires local authored selection");
    bad=s;bad.mesh=0x00007ff623411010;Require(!blood::Valid(bad),"process address cannot be a wire mesh");
    bad=s;bad.hasFace=0;Require(!blood::Valid(bad),"an absent face must be empty");
    auto rows=fx::PackParams(p);Fields read{};Require(fx::GetParams(Address(rows),read)&&read.parameter==p.parameter&&read.amount==p.amount,"all four vectors and one scalar match native rows");
    rows[3].name++;Require(!fx::GetParams(Address(rows),read),"unexpected shader template is refused");
    const fx::Pose root{{21,1,-4,1},{0,.70710678f,0,.70710678f}},at{{21,2,-5,1},{0,0,0,1}};
    const auto relative=fx::Relative(root,at),back=fx::World(root,relative);
    Require(fx::Distance2(at.point,back.point)<.000001f&&std::abs(at.rotation[3]-back.rotation[3])<.0001f,"world frame reconstructs from the recipient victim");
    alignas(16) std::array<unsigned char,0x50> frame{};Ptr parent{};
    Require(fx::FrameParentReadable(Address(frame),Address(parent)),"readable unbound frame");
    Store(Address(frame)+8,65536u);
    Require(!fx::FrameParentReadable(Address(frame),Address(parent)),"out-of-range high parent index rejected before retail access");
    DuplicateCoverage();Lineage();
    std::puts("PASS r262 NPC blood spray and detached surface stamps follow the selected owner output once");
}
} // namespace tests_r262_enemy_wound_surface
