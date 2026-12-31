// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "posture_trace.hpp"
#include "pin_match.hpp"
#include "lib/join-run/native_address.hpp"
#include <MinHook.h>
#include <windows.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace standalone::posture_trace::native {
namespace mem=native_join::native;
using pin_match::Pin;
inline constexpr Pin SetPin{"player posture set",0xcdd750,0x1b0,0x53d652cb4af32ca3ULL},
    PronePin{"player force prone",0xcdcf90,0x2be,0xb6bcb80bfe6de685ULL},
    StandPin{"player force stand",0xcdd250,0x8a,0xfee7d78500adfe60ULL},
    LeavePin{"prone leave",0xa5cb70,0x33,0x1043d4358eb68bf9ULL};
using SetFn=Id(__fastcall*)(std::uintptr_t,int,bool,bool);
using ProneFn=Id(__fastcall*)(std::uintptr_t,int,bool,bool,float,bool);
using StandFn=Id(__fastcall*)(std::uintptr_t);
using LeaveFn=Id(__fastcall*)(std::uintptr_t,int,bool);
inline SetFn set{};
inline ProneFn prone{};
inline StandFn stand{};
inline LeaveFn leave{};
inline std::uintptr_t image{};
inline bool installed{},canAsk{};

inline const auto read=[](std::uintptr_t at,auto& value){return mem::Read(at,value);};
inline std::array<std::uint32_t,Depth> From(){
    std::array<std::uint32_t,Depth> out{};void* frames[Depth]{};
    const auto n=CaptureStackBackTrace(0,Depth,frames,nullptr);
    static const auto game=reinterpret_cast<const IMAGE_NT_HEADERS*>(image+reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew)->OptionalHeader.SizeOfImage;
    for(unsigned i=0;i<n;++i){
        const auto at=reinterpret_cast<std::uintptr_t>(frames[i]);
        if(at-image<game){out[i]=static_cast<std::uint32_t>(at-image);continue;}
        PVOID base{};RtlPcToFileHeader(frames[i],&base);
        out[i]=base==static_cast<PVOID>(&__ImageBase)?1:2;
    }
    return out;
}
template<class Call> __declspec(noinline) Id Watch(Kind kind,std::uintptr_t subject,int argument,bool always,Call call){
    const auto look=[&]{
        if(kind!=Kind::Leave)return ReadState(subject,read);
        State s{};s.prone=ReadProcess(subject,read);return s;
    };
    const auto error=GetLastError();
    Event e{};e.before=look();SetLastError(error);
    const auto result=call();
    const auto after=GetLastError();
    e.after=look();
    // The game repeats some of these every frame without any effect.
    if(always||!(e.before==e.after)){
        e.kind=kind;e.argument=argument;e.subject=subject;e.first=e.last=GetTickCount64();
        read(subject+8,e.owner);e.from=From();journal.Put(e);
    }
    SetLastError(after);
    return result;
}
inline Id __fastcall Set(std::uintptr_t c,int wanted,bool a,bool b){return Watch(Kind::Set,c,wanted,false,[&]{return set(c,wanted,a,b);});}
inline Id __fastcall Prone(std::uintptr_t c,int start,bool a,bool b,float f,bool g){return Watch(Kind::GoProne,c,start,true,[&]{return prone(c,start,a,b,f,g);});}
inline Id __fastcall Stand(std::uintptr_t c){return Watch(Kind::Stand,c,0,true,[&]{return stand(c);});}
inline Id __fastcall Leave(std::uintptr_t p,int way,bool now){return Watch(Kind::Leave,p,way,false,[&]{return leave(p,way,now);});}

// A diagnostic: if the game code differs it stays off and nothing else changes.
inline bool Install(std::uintptr_t base){
    const pin_match::Optional optional;
    for(const auto& p:{SetPin,PronePin,StandPin,LeavePin})if(!pin_match::Matches(base,p))return false;
    image=base;
    const struct {Pin pin;void* to;void** from;} hooks[]{
        {SetPin,reinterpret_cast<void*>(&Set),reinterpret_cast<void**>(&set)},
        {PronePin,reinterpret_cast<void*>(&Prone),reinterpret_cast<void**>(&prone)},
        {StandPin,reinterpret_cast<void*>(&Stand),reinterpret_cast<void**>(&stand)},
        {LeavePin,reinterpret_cast<void*>(&Leave),reinterpret_cast<void**>(&leave)}};
    unsigned made{};
    for(const auto& h:hooks){
        if(MH_CreateHook(reinterpret_cast<void*>(base+h.pin.rva),h.to,h.from)!=MH_OK){
            while(made)MH_RemoveHook(reinterpret_cast<void*>(base+hooks[--made].pin.rva));
            return false;
        }
        ++made;
    }
    canAsk=pin_match::Matches(base,{"player can stand",0xd9cfb0,0x3a,0xc4b63867fa0e0030ULL})&&
        pin_match::Matches(base,{"prone room to stand",0xa58c50,0x23,0x5a64e6ba6eac2d5bULL})&&
        pin_match::Matches(base,{"prone room to crouch",0xa58bd0,0x80,0x1d8135b71bddc5afULL});
    return installed=true;
}

// The two answers the game wants before a key press may end prone. Owner frame only.
struct Answers {int player{-1},room{-1},height{-1};};
inline Answers Ask(std::uintptr_t player,const Process& p){
    Answers a{};
    using Query=bool(__fastcall*)(std::uintptr_t);
    if(!canAsk||!player)return a;
    __try{
        a.player=reinterpret_cast<Query>(image+0xd9cfb0)(player);
        if(p.alive){
            a.room=reinterpret_cast<Query>(image+0xa58c50)(p.at);
            a.height=reinterpret_cast<Query>(image+0xa58bd0)(p.at);
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return a;
}
}
