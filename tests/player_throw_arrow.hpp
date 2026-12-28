#pragma once
#include "player_shot_visual.hpp"
#include "../src/player_throw_arrow.hpp"

namespace player_throw_arrow_tests {
namespace a=standalone::player_throw_arrow;
namespace s=standalone::player_shots;
namespace v=player_shot_visual_tests;
inline unsigned calls{};
inline a::Id owner{};
inline bool refuse{};
inline s::Vec point{};
inline a::Id* __fastcall Stock(a::Id* out,a::Id count,const a::Id* args,void*){
    ++calls;
    if(count==9){owner=args[6];std::memcpy(point.data(),reinterpret_cast<void*>(args[0]),sizeof(point));}
    if(!refuse&&a::impact::scriptOrigin){
        static v::Body first(479,7),second(480,8),third(481,9),fourth(482,10);
        static std::array<v::Body*,4> children{&first,&second,&third,&fourth};
        static unsigned index{};
        std::array<std::uint8_t,0x40> descriptor{};
        std::array<std::uint8_t,0x140> spec{};
        const auto body=a::impact::scriptOrigin->owner;
        v::Set(v::At(descriptor),8,a::impact::ExplosionProcess);v::Set(v::At(descriptor),0x28,v::At(spec));
        v::Set(v::At(spec),0,s::ArrowExplosion);v::Set(v::At(spec),0x108,body.entry);v::Set(v::At(spec),0x110,body.generation);
        a::impact::ObserveExplosion(descriptor.data(),reinterpret_cast<void*>(children[index++%children.size()]->p()),0x3dff82,GetTickCount64());
    }
    *out=refuse?0u:772u;return out;
}
inline bool stockAccepts{};
inline bool __fastcall StockAccept(a::Ptr,a::Ptr){return stockAccepts;}
// A shot meets a body: the filter's table and shooter flag, and the hit's body handle.
inline bool Meets(a::Ptr table,bool player,const a::ident::Body& body){
    alignas(8) std::array<std::uint8_t,0x10> filter{};alignas(8) std::array<std::uint8_t,0x50> hit{};
    v::Set(v::At(filter),0,table);filter[8]=player;
    v::Set(v::At(hit),0x38,body.entry);v::Set(v::At(hit),0x40,body.generation);
    return a::AcceptHook(v::At(filter),v::At(hit));
}
inline void PartnerBehind(){
    const auto saved=a::originalAccept;const auto savedImage=a::image.load();
    a::originalAccept=&StockAccept;a::image=0x10000000;
    const auto arrow=a::image.load()+a::ArrowFilter;
    for(bool host:{false,true}){
        v::Scene f;const auto now=GetTickCount64();v::Start(f,host,now);
        const auto bodies=s::channel.Bodies(now);const auto passed=a::journal.passed.load();
        stockAccepts=true;
        v::Need(!Meets(arrow,true,bodies.remote)&&a::journal.passed==passed+1,"own arrow flies past the partner");
        v::Need(Meets(arrow,false,bodies.remote),"an enemy's arrow still hits the partner");
        v::Need(Meets(arrow,true,bodies.local),"only the partner is skipped");
        v::Need(Meets(arrow+0x40,true,bodies.remote),"other shots keep the stock answer");
        auto recycled=bodies.remote;++recycled.generation;
        v::Need(Meets(arrow,true,recycled)&&Meets(arrow,true,{}),"a recycled body or bare wall is still hit");
        stockAccepts=false;v::Need(!Meets(arrow,true,bodies.local),"a stock refusal stays");
        stockAccepts=true;s::channel.SetContext({},now+8);
        v::Need(Meets(arrow,true,bodies.remote),"without a bound partner the stock answer stays");
    }
    a::originalAccept=saved;a::image=savedImage;
    std::puts("PASS r833 own arrows fly past the partner, enemy arrows and other shots do not");
}
inline void Run(){
    PartnerBehind();
    using R=s::Presentation;
    const auto saved=a::original;a::original=&Stock;
    for(bool host:{false,true}){
        v::Scene f;const auto now=GetTickCount64();v::Start(f,host,now);
        const auto bodies=s::channel.Bodies(now);unsigned vm{};
        alignas(16) const std::array<float,4> at{20.f,3.5f,-12.f,1.f};
        const auto sample=a::Event(3,0x253e69372b4f0763ULL,{at[0],at[1],at[2]});
        auto args=a::Arguments(sample,a::Player,at);a::Id result{};
        calls=0;refuse=false;
        a::Hook(&result,args.size(),args.data(),&vm);
        const auto sent=v::Sent(now+1);
        v::Need(result==772&&calls==1&&sent.size()==1&&sent[0].start==sample.start&&sent[0].cue==s::ArrowExplosion&&
                sent[0].objectId&&sent[0].joint==sample.joint,"stock owner arrow publishes its actual confirmed burst");
        args[6]=bodies.remote.id;
        a::Hook(&result,args.size(),args.data(),&vm);
        v::Need(!result&&calls==1,"ambient proxy arrow cannot create a second blast");
        v::Need(a::Present(sent[0],bodies,&vm,now+2)==R::Played&&calls==2&&owner==bodies.remote.id&&point==sample.start,
                "observer spawns same stock blast at the owner's point with its own partner instance");
        args[6]=88881;
        a::Hook(&result,args.size(),args.data(),&vm);
        v::Need(result==772&&calls==3&&v::Sent(now+4).empty(),"unrelated in-level explosion stays local");
        args[6]=a::Player;refuse=true;a::Hook(&result,args.size(),args.data(),&vm);
        v::Need(!result&&v::Sent(now+5).empty(),"native explosion refusal creates no network burst");
        auto foreign=sample;foreign.joint=0x226cdcf298320a8cULL;
        v::Need(a::Present(foreign,bodies,&vm,now+6)==R::Dropped,"pistol cannot invent explosive arrows");
        s::channel.SetContext({},now+8);
    }
    refuse=false;a::original=saved;
}
}
