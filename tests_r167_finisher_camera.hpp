#pragma once
#include "tests_r26_melee_camera.hpp"

namespace finisher_camera_tests {
namespace cam=standalone::r26_melee_camera;
namespace native=r21_enemy_evaluation_fixture;
namespace anim=standalone::animation;
extern "C" void* __fastcall NrTestDirectMeleeCamera(void*,const char*,unsigned,const char*,const void*,const void*,const void*,
                                                   std::uintptr_t,std::uintptr_t,void(*)());
struct Sample {
    int screen{},blend{},start{},result{};
    std::uintptr_t selector{};
    unsigned calls{};
};
inline Sample* sample{};
inline constexpr char File[]="finisher camera fixture",Caller[]="original selector";
inline void* __fastcall Stock(void* camera,const char* file,unsigned line,const char* caller,
                              const void* selector,const void* blend,const void* start){
    auto& s=*sample;
    Check(camera==&s.screen&&file==File&&line==59&&caller==Caller&&selector==&s.selector&&
          blend==&s.blend&&start==&s.start&&GetLastError()==163,"all seven camera arguments and the original error reach stock");
    ++s.calls;SetLastError(291);return &s.result;
}
inline void Exercise(native::State& actors){
    Sample s{};sample=&s;
    const auto previousLease=anim::publishedBinding.load();
    const auto previousSet=cam::nativeSet;const auto dispatch=cam::NrDirectMeleeCameraDispatch;
    const auto previousHost=standalone::guest_combat::activeHost.load();
    cam::nativeSet=&Stock;cam::NrDirectMeleeCameraDispatch=&cam::SelectDirect;
    anim::publishedBinding.store(nullptr);
    for(const bool host:{false,true}){
        standalone::guest_combat::activeHost.store(host);
        bool seatOnly=false;
        Check(cam::IsRemoteRequester(actors.partner.address,&seatOnly)&&seatOnly&&
              !cam::IsRemoteRequester(actors.host.address)&&!cam::IsRemoteRequester(actors.other.address),
              "both live retail seats identify the partner during an animation lease gap");
        for(unsigned i=0;i<cam::directCalls.size();++i){
            const auto beforeSkipped=cam::directSkipped[i].load();
            const auto call=[&](std::uintptr_t player,bool melee,bool skip){
                std::array<std::uint8_t,0x120> controller{};
                std::memcpy(controller.data()+0x118,&player,sizeof(player));
                const auto owner=i==3?reinterpret_cast<std::uintptr_t>(controller.data()):player;
                const auto rdi=i<2?owner:actors.other.address,rbx=i>=2?owner:actors.other.address;
                s.selector=cam::mem::game+(melee?cam::MeleeSelector:0x358cda0);
                const auto prior=s.calls;SetLastError(163);
                const auto returned=NrTestDirectMeleeCamera(&s.screen,File,59,Caller,&s.selector,&s.blend,&s.start,
                                                          rdi,rbx,cam::directCalls[i].entry);
                const auto error=GetLastError();
                Check(skip?(returned==nullptr&&error==163&&s.calls==prior):
                           (returned==&s.result&&error==291&&s.calls==prior+1),
                      "each actual register bridge blocks only a partner selection of the named melee camera");
            };
            call(actors.partner.address,true,true);call(actors.host.address,true,false);
            call(actors.other.address,true,false);call(actors.partner.address,false,false);
            Check(cam::directSkipped[i].load()==beforeSkipped+1&&cam::lastDirectAt[i].load()!=0,
                  "the direct caller records one suppression and its own timestamp");
        }
    }
    standalone::guest_combat::activeHost.store(previousHost);
    cam::NrDirectMeleeCameraDispatch=dispatch;cam::nativeSet=previousSet;
    anim::publishedBinding.store(previousLease);sample=nullptr;
}
inline void Run(){
    native::NativeBoundary(&Exercise);
    std::puts("PASS r167 partner finisher camera ownership and four direct melee selections on both observers");
}
}
