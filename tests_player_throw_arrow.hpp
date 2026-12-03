#pragma once
#include "tests_player_shot_visual.hpp"
#include "src/player_throw_arrow.hpp"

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
inline void Run(){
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
