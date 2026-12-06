// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_play_pins.hpp"
#include "tw_player_locator.hpp"
#include <intrin.h>
#include <string_view>

namespace standalone::coop_revive_play::prompt {
using Id=std::uint64_t;
using memHandle=native_join::native::Handle;
using Request=void*(__fastcall*)(void*,Id,const memHandle*,Id,Id,Id,Id);
using GetIcon=void*(__fastcall*)(void*,Id*);
using Text=void(__fastcall*)(void*,Id,const char*);
using Ring=void(__fastcall*)(void*,float);
inline GetIcon getIcon{};
inline Text text{};
inline Ring ring{};
inline std::uintptr_t image{};
inline constexpr Id Marker=0x314c424c5639524eULL; // private literal in our synchronous request
struct Label { const char* words{};float progress{};bool inRefresh{}; };
inline thread_local Label* current{};
inline constexpr Id Sid(std::string_view name){
    Id h=14695981039346656037ULL;
    for(char c:name)h=(h^static_cast<unsigned char>(c))*1099511628211ULL;
    return h;
}
inline void* __fastcall Get(void* root,Id* record){
    auto* label=current;
    if(!label||!record||label->inRefresh||reinterpret_cast<std::uintptr_t>(_ReturnAddress())!=image+0xf7c83f)
        return getIcon(root,record);
    // Retail builds this single-use request on the stack and refreshes the icon synchronously.
    record[0x128/8]=Marker;
    reinterpret_cast<std::uint8_t*>(record)[0x139]=label->progress>=0?1:0;
    label->inRefresh=true;
    void* icon=getIcon(root,record);
    label->inRefresh=false;
    return icon;
}
inline void __fastcall SetWords(void* widget,Id sid,const char* literal){
    if(current&&current->inRefresh&&sid==Marker&&!literal){
        Id literalSid{};
        if(native_join::native::Read(image+0x2fc7de8,literalSid))return text(widget,literalSid,current->words);
    }
    return text(widget,sid,literal);
}
inline void __fastcall SetRing(void* widget,float progress){
    if(current&&current->inRefresh&&current->progress>=0)progress=current->progress;
    return ring(widget,progress);
}
inline bool Verify(std::uintptr_t base){
    namespace inputs=tw_player_inputs::detail;
    std::array<unsigned char,6> bytes{};
    return base&&native_join::native::Read(base+0xf7c839,bytes)&&
        bytes==std::array<unsigned char,6>{0xff,0x90,0xc8,0x03,0,0}&&
        tw_player_locator::MatchImagePointers(base,[&](auto pointers){
            std::uintptr_t request{},setter{};
            return native_join::native::Read(base+0x2d41128,request)&&request==pointers+retail::Widgets[retail::GetIcon].rva&&
                   native_join::native::Read(base+0x2fc8220,setter)&&setter==pointers+retail::Widgets[retail::SetText].rva;
        })&&
        std::all_of(retail::Widgets.begin(),retail::Widgets.end(),[&](const auto& p){return inputs::Matches(base,p);});
}
inline bool Prepare(std::uintptr_t base){
    if(!Verify(base))return false;
    // MinHook is initialized by standalone. Nothing is enabled here.
    const auto create=[&](auto index,auto hook,auto& original){
        return MH_CreateHook(reinterpret_cast<void*>(base+retail::Widgets[index].rva),
            reinterpret_cast<void*>(hook),reinterpret_cast<void**>(&original))==MH_OK;
    };
    if(!create(retail::GetIcon,&Get,getIcon))return false;
    if(!create(retail::SetText,&SetWords,text)){
        MH_RemoveHook(reinterpret_cast<void*>(base+retail::Widgets[retail::GetIcon].rva));return false;
    }
    if(!create(retail::SetRing,&SetRing,ring)){
        MH_RemoveHook(reinterpret_cast<void*>(base+retail::Widgets[retail::SetText].rva));
        MH_RemoveHook(reinterpret_cast<void*>(base+retail::Widgets[retail::GetIcon].rva));return false;
    }
    image=base;return true;
}
inline bool Draw(memHandle target,const char* words,float progress){
    if(!image||!words||current||!native_join::native::Resolve(target))return false;
    Label label{words,std::clamp(progress,-1.f,1.f)};
    __try {
        current=&label;
        reinterpret_cast<Request>(image+retail::Widgets[retail::Request].rva)(
            reinterpret_cast<void*>(image+0x41372b0),Sid("interact-default"),&target,Sid("r_shoulder"),0,0,0);
        return true;
    } __finally {current=nullptr;}
}
}
