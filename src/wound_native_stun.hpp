#pragma once
#include "stun_watch.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <intrin.h>
#include "human_state_native.hpp"
#include "clicker_stun_layer.hpp"

namespace standalone::clicker_reaction::native_stun {
namespace mem=native_join::native;
namespace state=human_state::native;
using Ptr=std::uintptr_t;
inline constexpr pin_match::Pin Getter{"NPC action controller accessor",0x47eab0,9,0x86917d517051bdfdULL};
inline constexpr pin_match::Pin Request{"stock NPC stun request",0x605d50,373,0x35ad611dc867ecbeULL};
inline bool ControllerPins(Ptr base){
    static const bool pinned=pin_match::Matches(base,Getter)&&pin_match::Matches(base,Request)&&
                             pin_match::Matches(base,state::StunPredicate);
    return pinned;
}
// Stock also calls this operation itself. Its verified scalar arguments and
// return let us see replacement requests without another controller lookup.
using RequestFn=bool(__fastcall*)(Ptr,float,unsigned);
inline RequestFn originalRequest{};
inline bool __fastcall ObserveRequest(Ptr ctl,float seconds,unsigned flags){
    auto* const window=wd::Enter(ctl);
    const bool result=originalRequest(ctl,seconds,flags);
    const auto error=GetLastError();
    const auto caller=stun_observation::Caller(Ptr(_ReturnAddress()),mem::game);
    if(window)wd::Stock(window,ctl,caller,std::bit_cast<unsigned>(seconds),flags,result,GetTickCount64());
    stun_observation::StockReturn("stun request",ctl,caller,std::bit_cast<unsigned>(seconds),flags,result);
    SetLastError(error);
    return result;
}
inline void ObserveRequests(Ptr base){
    // Never let a patched entry poison the existing lazy gameplay check.
    // Cache only a successful check of all three original in-memory spans.
    // StockReturn also feeds the independent stun watch.
    if(!base||!obs::enabled.load(std::memory_order_relaxed))return;
    for(const auto& pin:{Getter,Request,state::StunPredicate})
        if(!pin_match::Strict(base+pin.rva,pin.size,pin.expected))return;
    if(ControllerPins(base)&&MH_CreateHook(reinterpret_cast<void*>(base+Request.rva),
        reinterpret_cast<void*>(&ObserveRequest),reinterpret_cast<void**>(&originalRequest))==MH_OK)
        obs::stockMask.fetch_or(8);
}
inline Ptr Controller(Ptr body){
    const auto base=mem::game;
    if(!base||!body)return 0;
    const bool pinned=ControllerPins(base);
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
inline bool ActiveWound(Ptr body,Ptr ctl,Ptr descriptor,unsigned flags){
    unsigned action{},current{};Ptr selected{};
    const bool valid=ctl&&descriptor&&Controller(body)==ctl&&mem::Read(ctl+0x70,action)&&action==1&&
        mem::Read(ctl+0x890,current)&&(current&flags&NativeWindow::mask)&&
        mem::Read(ctl+0x758,selected)&&selected==descriptor;
    obs::Note(obs::Control,"active wound","bodyTag controllerTag action flags selectedTag expectedTag requestedFlags valid",
        {obs::Tag(body),obs::Tag(ctl),action,current,obs::Tag(selected),obs::Tag(descriptor),flags,valid});
    return valid;
}
inline std::optional<bool> Active(Ptr ctl,wd::Probe* probe=nullptr,bool before=false){
    unsigned action{},flags{};
    if(!ctl||!mem::Read(ctl+0x70,action)||!mem::Read(ctl+0x890,flags))return {};
    obs::Note(obs::Control,"active","controllerTag action flags",{obs::Tag(ctl),action,flags});
    if(probe){
        if(before)probe->Add(wd::BeforeCall,"controller action flags",{obs::Tag(ctl),action,flags});
        else probe->Sample(ctl,action,flags);
    }
    return action==1&&(flags&NativeWindow::mask)!=0;
}
inline bool Clear(Ptr ctl){return Active(ctl)==false;}
template<class Invoke>
inline bool Issue(Ptr body,Ptr ctl,NativeWindow window,std::uint8_t allowed,std::uint8_t enabled,
                  bool& accepted,wd::Probe* probe,Invoke invoke){
    // The ordinary timer can run before the first knee read. Associate the
    // incoming controller argument before the stock call can re-enter.
    if(probe)wd::Arm(probe->ticket,body,ctl,probe->tick,window.milliseconds,true,probe->reservation);
    const bool returned=invoke(accepted,ctl,float(window.milliseconds)/1000.f,window.flags);
    if(probe){
        probe->requested=true;
        probe->Add(wd::Request,!returned?"native fault":accepted?"accepted":"stock returned false, branch unknown",
            {obs::Tag(ctl),allowed,enabled,window.milliseconds,window.flags,returned,accepted,probe->route});
    }
    return returned;
}
template<class Refresh>
inline std::int64_t StartChecked(Ptr body,Ptr ctl,NativeWindow window,const char*& result,Refresh refresh,wd::Probe* probe=nullptr){
    Ptr config{};
    std::uint8_t allowed{},enabled{};
    bool accepted{};
    if(!window.Valid()||!ctl||Controller(body)!=ctl||!(Active(ctl,probe,true)==false)){
        result="window or controller changed before call";
        return 0;
    }
    if(!mem::Read(body+0x2af3,allowed)){
        result="actor stun permission unreadable";
        return 0;
    }
    if(!(allowed&0x20)){
        result="actor disallows scripted stun";
        return 0;
    }
    if(!mem::Read(body+0x3da0,config)||!config||!mem::Read(config+0x31,enabled)){
        result="stun configuration unreadable";
        return 0;
    }
    if(!enabled){
        result="stun disabled in configuration";
        return 0;
    }
    window=refresh();
    if(!window.Valid()){result="window or ownership changed before call";return 0;}
    const bool returned=Issue(body,ctl,window,allowed,enabled,accepted,probe,
        [](bool& ok,Ptr controller,float seconds,unsigned flags){
            return state::Invoke(mem::game+Request.rva,ok,controller,seconds,flags);
        });
    obs::Note(obs::Knee,"stock request","bodyTag controllerTag allowed enabled ms flags returned accepted",
        {obs::Tag(body),obs::Tag(ctl),allowed,enabled,window.milliseconds,window.flags,returned,accepted});
    if(!returned){
        result="stock call faulted";
        return 0;
    }
    if(!accepted){
        result="stock returned false";
        return 0;
    }
    std::int64_t deadline{};
    if(Controller(body)!=ctl||!mem::Read(ctl+0x738,deadline)||!deadline){
        result="stock accepted without verified deadline";
        return 0;
    }
    if(probe)probe->verifiedDeadline=static_cast<wd::Id>(deadline);
    obs::Note(obs::Knee,"accepted","bodyTag controllerTag deadline flags",{obs::Tag(body),obs::Tag(ctl),deadline,window.flags});
    result="stock accepted with verified deadline";
    return deadline;
}
inline std::int64_t Start(Ptr body,Ptr ctl,NativeWindow window,const char*& result,wd::Probe* probe=nullptr){
    if(probe)probe->route=wd::Probe::Route::Ordinary;
    return StartChecked(body,ctl,window,result,[&]{return window;},probe);
}
// Shorten only the finite deadline created by this request. A later stock hit replaces
// that deadline and retains ownership. The stock controller processes its own expiry.
inline bool Shorten(Ptr body,Ptr ctl,std::int64_t expected,unsigned flags,std::int64_t deadline){
    unsigned current{};
    if(!ctl||deadline<=0||deadline>=expected||expected==0x7000000000000000LL||
       Controller(body)!=ctl||!mem::Read(ctl+0x890,current)||current!=flags)return false;
    __try{
        return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(ctl+0x738),deadline,expected)==expected;
    }
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
enum class EndSource : unsigned { Other, PeerEnd, Replaced, Expired, Binding, Knee };
inline void ExpiryResult(Ptr body,Ptr ctl,std::int64_t expected,unsigned flags,std::int64_t prior,std::int64_t tick,
                         EndSource source,wd::Ticket ticket){
    // The comparison has finished. The initiating hit still owns its result
    // even if another hit has since bound this same body and controller.
    if(wd::Enabled())wd::Note(ticket,wd::Expiry,"source expected prior clock written flags",GetTickCount64(),
        {source,expected,prior,tick,prior==expected,flags});
    obs::Note(obs::Knee,"mod expiry","bodyTag controllerTag expected prior clock flags written source token",
        {obs::Tag(body),obs::Tag(ctl),expected,prior,tick,flags,prior==expected,source,stun_observation::Match(ctl,GetTickCount64())});
}
inline void End(Ptr body,Ptr ctl,std::int64_t expected,unsigned flags,EndSource source,wd::Ticket ticket){
    Ptr clock{};unsigned current{};std::int64_t tick{};
    if(!expected||Controller(body)!=ctl||!mem::Read(ctl+0x890,current)||current!=flags||
       !mem::Read(body+0xd0,clock)||!clock||!mem::Read(clock+0x10,tick)||tick>=expected)return;
    __try{
        const auto prior=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(ctl+0x738),tick,expected);
        ExpiryResult(body,ctl,expected,flags,prior,tick,source,ticket);
    }
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
}
