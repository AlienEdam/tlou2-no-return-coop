#pragma once
#include "human_state_native.hpp"
#include "clicker_stun_layer.hpp"

namespace standalone::clicker_reaction::native_stun {
namespace mem=native_join::native;
namespace state=human_state::native;
using Ptr=std::uintptr_t;
inline constexpr pin_match::Pin Getter{"NPC action controller accessor",0x47eab0,9,0x86917d517051bdfdULL};
inline constexpr pin_match::Pin Request{"stock NPC stun request",0x605d50,373,0x35ad611dc867ecbeULL};
inline Ptr Controller(Ptr body){
    const auto base=mem::game;
    if(!base||!body)return 0;
    static const bool pinned=pin_match::Matches(base,Getter)&&pin_match::Matches(base,Request)&&
                             pin_match::Matches(base,state::StunPredicate);
    Ptr agent{},table{},data{},controller{},owner{};
    if(!pinned||!mem::Read(body+0x1bc8,agent)||!agent||!mem::Read(agent,table)||
       !state::Method(table,0x68,base+Getter.rva)||!mem::Read(agent+8,data)||!data||
       !mem::Read(data+0x18,controller)||!controller||!mem::Read(controller,table)||
       !state::Method(table,0x128,base+state::StunPredicate.rva)||!state::Method(table,0x1c0,base+Request.rva)||
       !mem::Read(controller+8,owner)||owner!=body)return 0;
    return controller;
}
inline NativeWindow Capture(Ptr body,float phase,float seconds){
    if(!(phase>0&&phase<1&&seconds>0&&seconds<30))return {};
    const auto ctl=Controller(body);
    unsigned action{},flags{},after{};Ptr clock{};
    std::int64_t deadline{},tick{},verify{};
    if(!ctl||!mem::Read(ctl+0x70,action)||action!=1||!mem::Read(ctl+0x890,flags)||!(flags&NativeWindow::mask)||
       !mem::Read(ctl+0x738,deadline)||!mem::Read(body+0xd0,clock)||!clock||!mem::Read(clock+0x10,tick))return {};
    double ms=(1.0-phase)*seconds*1000.0;
    // The wound chooser installs the retail infinite-time sentinel for clip-driven stuns.
    if(deadline!=0x7000000000000000LL){
        if(deadline<=tick)return {};
        ms=(std::min)(ms,(double(deadline)-double(tick))/1288490188.8);
    }
    if(!mem::Read(ctl+0x738,verify)||verify!=deadline||!mem::Read(ctl+0x890,after)||after!=flags||
       !mem::Read(ctl+0x70,action)||action!=1||Controller(body)!=ctl)return {};
    return {flags,static_cast<unsigned>(ms)};
}
inline bool Clear(Ptr ctl){
    unsigned action{},flags{};
    return ctl&&mem::Read(ctl+0x70,action)&&mem::Read(ctl+0x890,flags)&&
           (action!=1||!(flags&NativeWindow::mask));
}
inline std::int64_t Start(Ptr body,Ptr ctl,NativeWindow window){
    Ptr config{};std::uint8_t allowed{},enabled{};bool accepted{};
    if(!window.Valid()||Controller(body)!=ctl||!Clear(ctl)||!mem::Read(body+0x2af3,allowed)||!(allowed&0x20)||
       !mem::Read(body+0x3da0,config)||!config||!mem::Read(config+0x31,enabled)||!enabled||
       !state::Invoke(mem::game+Request.rva,accepted,ctl,float(window.milliseconds)/1000.f,window.flags)||!accepted)return 0;
    std::int64_t deadline{};
    return Controller(body)==ctl&&mem::Read(ctl+0x738,deadline)?deadline:0;
}
// Shorten only the finite deadline created by this request. A later stock hit replaces
// that deadline and retains ownership. The stock controller processes its own expiry.
inline void End(Ptr body,Ptr ctl,std::int64_t expected,unsigned flags){
    Ptr clock{};unsigned current{};std::int64_t tick{};
    if(!expected||Controller(body)!=ctl||!mem::Read(ctl+0x890,current)||current!=flags||
       !mem::Read(body+0xd0,clock)||!clock||!mem::Read(clock+0x10,tick)||tick>=expected)return;
    __try{InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(ctl+0x738),tick,expected);}
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
}
