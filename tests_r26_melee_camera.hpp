#pragma once
#include "tests_r21_enemy_evaluation.hpp"
#include "src/r26_melee_camera.hpp"

namespace r26_melee_camera_fixture {
namespace cam=standalone::r26_melee_camera;
namespace baseFixture=r21_enemy_evaluation_fixture;
namespace anim=standalone::animation;
using baseFixture::Store;
struct Run {
    baseFixture::State& actors;
    unsigned helpers{},nativeSelections{},notifications{};
    int controller{},screen{},selector{},blend{},start{},result{};
    bool outerRemote{},inside{},nest{},withdraw{};
    std::uintptr_t outerOwner{};
    void* mainFiber{};void* otherFiber{};
};
inline Run* run{};
inline constexpr char File[]="camera fixture file",Caller[]="camera fixture caller";
inline void* __fastcall NativeCamera(void* screen,const char* file,unsigned line,const char* caller,
                                     const void* selector,const void* blend,const void* start){
    auto& s=*run;
    Check(GetLastError()==163&&screen==&s.screen&&file==File&&(line==41||line==67)&&caller==Caller&&
          selector==&s.selector&&blend==&s.blend&&start==&s.start,"stock selection receives the seven unchanged camera arguments and entry error");
    ++s.nativeSelections;SetLastError(291);return &s.result;
}
template<bool Reset> void Selection(bool remote){
    auto& s=*run;const auto before=s.nativeSelections;
    SetLastError(163);
    const auto result=cam::Select<Reset>(&s.screen,File,Reset?67:41,Caller,&s.selector,&s.blend,&s.start);
    const auto error=GetLastError();
    Check(remote?(result==nullptr&&s.nativeSelections==before&&error==163):
                 (result==&s.result&&s.nativeSelections==before+1&&error==291),
          "a remote selection leaves the screen alone and a local selection preserves stock return and last error");
}
inline void __fastcall NativeUpdate(void* controller,std::uintptr_t player){
    auto& s=*run;const bool remote=!s.inside&&s.outerRemote;
    Check(GetLastError()==79&&controller==&s.controller&&player==(s.inside?s.actors.host.address:s.outerOwner),
          "the full melee camera helper still runs on its original player and controller");
    ++s.helpers;
    Selection<false>(remote);
    if(!s.inside){
        if(s.withdraw)anim::publishedBinding.store(nullptr);
        if(s.nest){
            s.inside=true;SetLastError(79);cam::Update(&s.controller,s.actors.host.address);
            Check(GetLastError()==731,"a nested P1 call keeps the stock return error");s.inside=false;
        }
        if(s.otherFiber)SwitchToFiber(s.otherFiber);
    }
    Selection<true>(remote);
    ++s.notifications; // The reset call falls through to the stock player's controller notification.
    SetLastError(731);
}
inline void WINAPI OtherFiber(void*){
    Selection<false>(false);Selection<true>(false);SwitchToFiber(run->mainFiber);
}
inline void Exercise(baseFixture::State& actors){
    Run s{actors};run=&s;
    const auto oldLease=anim::publishedBinding.load();anim::Binding lease=*oldLease;lease.ticket=74;
    const auto signedLease=std::make_shared<const anim::Lease>(lease);anim::publishedBinding.store(signedLease);
    const auto oldUpdate=cam::nativeUpdate;const auto oldSet=cam::nativeSet;
    cam::nativeUpdate=&NativeUpdate;cam::nativeSet=&NativeCamera;
    Check(cam::remoteUpdates.Prepare(),"camera fixture creates its ownership scope");
    const auto update=[&](std::uintptr_t player,bool remote){
        s.outerOwner=player;s.outerRemote=remote;const auto calls=s.helpers,done=s.notifications;
        SetLastError(79);cam::Update(&s.controller,player);const auto error=GetLastError();
        const auto expected=s.nest?2u:1u;
        Check(error==731&&!cam::remoteUpdates.Any()&&s.helpers==calls+expected&&s.notifications==done+expected,
              "each original helper and reset notification runs once, and the ownership scope ends on return");
    };
    const auto beforeSet=cam::setSkipped.load(),beforeReset=cam::resetSkipped.load();
    const auto passSet=cam::stockSet.load(),passReset=cam::stockReset.load();
    update(actors.partner.address,true);
    Check(cam::setSkipped.load()==beforeSet+1&&cam::resetSkipped.load()==beforeReset+1&&
          cam::stockSet.load()==passSet&&cam::stockReset.load()==passReset,"the reported P2 active and reset requests each skip exactly once");
    update(actors.host.address,false);update(actors.other.address,false);update(0,false);
    Selection<false>(false);Selection<true>(false);
    s.nest=true;update(actors.partner.address,true);
    s.withdraw=true;update(actors.partner.address,true);s.withdraw=false;s.nest=false;
    update(actors.partner.address,true);anim::publishedBinding.store(signedLease);
    // The old signed handle and a replacement generation can point at the same allocation.
    Store(actors.partner.address+0x94,actors.partner.gen+1);update(actors.partner.address,false);
    Store(actors.partner.address+0x94,actors.partner.gen);
    Store(cam::mem::game+0x41227c0,actors.other.Seat());update(actors.partner.address,false);
    Store(cam::mem::game+0x41227c0,actors.partner.Seat());
    Store(actors.partner.address+0xc0,actors.other.id);update(actors.partner.address,false);
    Store(actors.partner.address+0xc0,actors.partner.id);
    Store(actors.partner.address,std::uintptr_t{});update(actors.partner.address,false);
    Store(actors.partner.address,cam::mem::game+0x2cfc988);
    Store(actors.partner.address+0x180,cam::Id{19});Store(actors.partner.address+0x5239,std::uint8_t{1});
    update(actors.partner.address,true);
    Store(actors.partner.address+0x180,cam::Id{45});Store(actors.partner.address+0x5239,std::uint8_t{});
    native_join::shared.actorAllowed=false;update(actors.partner.address,false);native_join::shared.actorAllowed=true;
    standalone::enemies::worldActive=false;update(actors.partner.address,false);standalone::enemies::worldActive=true;
    standalone::guest_combat::activeHost=false;update(actors.partner.address,true);standalone::guest_combat::activeHost=true;
    const bool wasFiber=IsThreadAFiber()!=FALSE;
    s.mainFiber=wasFiber?GetCurrentFiber():ConvertThreadToFiber(nullptr);s.otherFiber=CreateFiber(0,&OtherFiber,nullptr);
    Check(s.mainFiber&&s.otherFiber,"the fixture suspends a remote request while another fiber services the local camera");
    update(actors.partner.address,true);
    DeleteFiber(s.otherFiber);s.otherFiber=nullptr;
    if(!wasFiber)Check(ConvertFiberToThread()!=FALSE,"fixture restores its original thread");
    cam::remoteUpdates.Close();cam::nativeUpdate=oldUpdate;cam::nativeSet=oldSet;
    anim::publishedBinding.store(oldLease);run=nullptr;
}
}
inline void R26MeleeCameraTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r26_melee_camera_fixture::Exercise);}
