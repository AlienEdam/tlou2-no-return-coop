#pragma once
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>

// Counts the keyboard and mouse packets the game itself receives. They arrive on
// the game's own input thread, so listening on the window's thread saw none.
// Reads only, and only while a recorder asks for it.
namespace standalone::game_input {
using Ptr=std::uintptr_t;
inline constexpr Ptr PacketCall=0x19e239f,Packet=0x19e04e0;
using PacketFn=void(__fastcall*)(void*,HWND,unsigned,WPARAM,LPARAM,void*);
inline std::atomic<bool> counting{};
struct Counts {std::atomic<long> x{},y{};std::atomic<unsigned> moves{};};
struct Taken {long x{},y{};unsigned moves{};};
// Separate counts, so one recorder cannot take the other's movement.
inline Counts camera,downed;
inline std::atomic<unsigned> held{},keyPackets{};
inline Taken Take(Counts& c){return {c.x.exchange(0),c.y.exchange(0),c.moves.exchange(0)};}
inline void Move(long x,long y){
    for(auto* c:{&camera,&downed}){c->x+=x;c->y+=y;++c->moves;}
}
inline void Key(unsigned key,bool down){
    constexpr unsigned keys[]{'W','A','S','D'};
    ++keyPackets;
    for(unsigned i=0;i<4;++i)if(key==keys[i]){if(down)held|=1u<<i;else held&=~(1u<<i);}
}
inline void Count(const RAWINPUT& packet){
    if(packet.header.dwType==RIM_TYPEMOUSE){
        const auto& m=packet.data.mouse;
        if(!(m.usFlags&MOUSE_MOVE_ABSOLUTE)&&(m.lLastX||m.lLastY))Move(m.lLastX,m.lLastY);
    }else if(packet.header.dwType==RIM_TYPEKEYBOARD)
        Key(packet.data.keyboard.VKey,!(packet.data.keyboard.Flags&RI_KEY_BREAK));
}
inline void __fastcall Hook(void* self,HWND window,unsigned message,WPARAM w,LPARAM l,void* packet){
    if(counting&&message==WM_INPUT&&packet){
        const auto error=GetLastError();RAWINPUTHEADER header{};RAWINPUT copy{};
        const auto at=reinterpret_cast<Ptr>(packet);
        const auto size=[&]{return header.dwType==RIM_TYPEMOUSE?sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE):sizeof(RAWINPUTHEADER)+sizeof(RAWKEYBOARD);};
        if(native_join::native::Read(at,header)&&(header.dwType==RIM_TYPEMOUSE||header.dwType==RIM_TYPEKEYBOARD)&&header.dwSize>=size()){
            copy.header=header;
            const bool read=header.dwType==RIM_TYPEMOUSE?native_join::native::Read(at+sizeof(header),copy.data.mouse):
                                                         native_join::native::Read(at+sizeof(header),copy.data.keyboard);
            if(read)Count(copy);
        }
        SetLastError(error);
    }
    reinterpret_cast<PacketFn>(native_join::native::game+Packet)(self,window,message,w,l,packet);
}
// A player without the recorders gets no hook at all.
inline bool Prepare(Ptr base,bool wanted){
    if(!wanted)return true;
    for(const auto& pin:retail::game_input::Pins)if(!pin_match::Matches(base,pin))return false;
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+PacketCall),reinterpret_cast<void*>(base+Packet),
                         reinterpret_cast<void*>(&Hook))!=MH_OK)return false;
    counting=true;return true;
}
}
