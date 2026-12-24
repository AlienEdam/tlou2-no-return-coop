#pragma once
#include "../src/player_shot_muzzle.hpp"
#include <stdexcept>

namespace shot_muzzle_test {
namespace m=standalone::player_shot_muzzle;
namespace s=standalone::player_shots;
using m::Id;
using m::Ptr;
inline void Require(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
template<class T> inline Ptr Address(T& value){return reinterpret_cast<Ptr>(&value);}
template<class T> inline void Put(Ptr p,unsigned off,const T& x){std::memcpy(reinterpret_cast<void*>(p+off),&x,sizeof(x));}
inline void Run(){
    constexpr Id plain=0x99894320c022bfb8ULL,bottle=0xe692c681e563b2f9ULL,can=0x7befc3194b2e5965ULL;
    constexpr Id weapon=0x226cdcf298320a8cULL;
    using Result=s::Presentation;
    m::Pose pose{{-144.f,6.f,230.f,1.f,0.f,.70710677f,0.f,.70710677f}};
    auto event=m::Event(plain,weapon,pose);
    Require(m::Qualified(event)&&m::Authored(bottle)&&m::Authored(can)&&m::Groups.size()==14,"retail handgun emission and two suppressors accepted");
    Require(event.start==s::Vec{-144.f,6.f,230.f}&&event.rotation==std::array<float,4>{0.f,.70710677f,0.f,.70710677f},"world muzzle point and orientation survive");
    for(float w:{0.f,1.f,2.f,-6.337501f}){
        auto attached=pose;attached.v[3]=w;s::Event fire{};bool fixed{};
        Require(m::Usable(attached,&fixed)&&fixed==(w>1.01f||w<-1.01f)&&attached.v[3]==1.f&&
                m::Event(plain,weapon,attached).start==event.start,"attached shooter keeps the muzzle flash");
        attached.v[3]=w;
        Require(standalone::player_fire_twelve_weeks::CopyWorld(fire,attached)&&fire.origin==3&&fire.start==event.start,
                "attached shooter keeps the shot origin");
    }
    m::Tally tally;
    for(unsigned i=0;i<static_cast<unsigned>(m::Refusal::Count);++i){
        tally.Refuse(static_cast<m::Refusal>(i),weapon);
        Require(tally.refused[i]==1&&tally.Json().find("\""+std::string(m::RefusalNames[i])+"\":1")!=std::string::npos,"every refusal is named and counted once");
    }
    auto broken=pose;broken.v[7]=5.f;Require(!m::Usable(broken),"bad rotation still refused");
    broken=pose;broken.v[0]=200000.f;Require(!m::Usable(broken),"bad position still refused");
    standalone::equipment::Observation held{true,false,false,weapon,0x41500};
    unsigned issued{};
    const auto good=[&]{++issued;return true;};
    Require(m::Submit(event,held,true,good)==Result::Played&&issued==1,"matched held item and genuine native presentation");
    Require(m::Submit(event,held,false,good)==Result::Dropped&&issued==1,"local actor cannot double as peer");
    auto other=held;++other.id;
    Require(m::Submit(event,other,true,good)==Result::Pending&&issued==1,"wrong live gun cannot emit");
    other=held;other.switching=true;
    Require(m::Submit(event,other,true,good)==Result::Pending&&issued==1,"draw in progress cannot emit");
    auto invalid=event;invalid.cue=1;
    Require(m::Submit(invalid,held,true,good)==Result::Dropped&&issued==1,"unknown asset cannot emit");
    invalid=event;invalid.rotation={};
    Require(m::Submit(invalid,held,true,good)==Result::Dropped&&issued==1,"missing source pose cannot emit");
    Require(m::Submit(event,held,true,[&]{++issued;return false;})==Result::Dropped&&issued==2,"an attempted, unconfirmed emission cannot repeat");
    alignas(16) std::array<std::uint8_t,0xc60> gun{};
    alignas(16) std::array<std::uint8_t,0x58> root{};
    std::array<Id,2> definition{0,plain};Ptr slot=Address(root);
    const m::Particle handle{Address(slot),37,0};
    Put(Address(root),0,37u);Put(Address(root),0x30,plain);Put(Address(root),0x48,Address(definition));
    Put(Address(gun),0xc50,0u);Put(Address(gun),0xbd8+3*16,handle);
    Require(m::Created(Address(gun),3)==plain,"new ring slot with correct generation and definition");
    Require(m::Created(Address(gun),0)==0,"unchanged ring cannot publish placeholder");
    definition[1]=bottle;
    Require(m::Created(Address(gun),3)==0,"different root and group definition rejected");
    definition[1]=plain;Put(Address(root),0,38u);
    Require(m::Created(Address(gun),3)==0,"recycled native particle rejected");
    m::Defaults defaults;
    Require(defaults.words[11]==1&&defaults.words[15]==1&&defaults.words[19]==UINT32_MAX&&defaults.words[20]==UINT32_MAX&&defaults.words[21]==0,
            "muzzle-specific native particle option offsets");
    s::Context ctx{};ctx.binding=1;
    const s::Body who{0x42000,17,3};
    m::Seen seen;seen.Add(ctx,who,event,true,1000);
    auto otherBody=who;++otherBody.generation;
    Require(!seen.Take(ctx,otherBody,event,true,1040),"another actor generation cannot cover a shot");
    auto changed=ctx;++changed.binding;
    Require(!seen.Take(changed,who,event,true,1040),"previous join cannot cover a shot");
    auto turned=event;turned.rotation={0,0,0,1};
    Require(!seen.Take(ctx,who,turned,true,1040),"wrong native angle cannot swallow corrected partner muzzle");
    auto anti=event;for(auto& f:anti.rotation)f=-f;
    Require(seen.Take(ctx,who,anti,true,1040)&&!seen.Take(ctx,who,anti,true,1040),"same particle orientation covers exactly one stock effect");
    seen.Add(ctx,who,event,false,1000);
    Require(!seen.Take(ctx,who,event,true,1040)&&!seen.Take(ctx,who,event,false,1200),"roles and expired receipts stay separate");
}
}
