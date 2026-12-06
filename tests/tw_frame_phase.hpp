#pragma once
#include "../src/tw_player_frame.hpp"
#include <cstddef>
#include <stdexcept>

namespace tw_frame_phase_fixture {
struct Record {
    std::uint64_t expectedResume{};
    std::uint32_t expectedMxcsr{},reserved{};
    std::uint64_t expectedFlags{},gpr[7]{},actualResume{},flags{};
    std::uint32_t mxcsr{},padding{};
    std::uint64_t result{};
    std::uint32_t xmm[6][4]{},before{},atStock{};
};
static_assert(offsetof(Record,gpr)==24&&offsetof(Record,flags)==88&&offsetof(Record,result)==104);
static_assert(offsetof(Record,xmm)==112&&offsetof(Record,before)==208);
extern "C" void TwTestFrameCall(Record*);
extern "C" void TwTestFrameStock();
extern "C" void TwTestFrameClobber();
inline Record* current{};
inline void __fastcall Movement() noexcept {
    if(GetLastError()==0x63)current->before=0xd727;
    SetLastError(0x78);
    TwTestFrameClobber();
}
}
inline void TestTwelveWeeksFramePhase(){
    using namespace tw_frame_phase_fixture;
    namespace phase=standalone::tw_player_frame;
    Record rec{};current=&rec;
    const auto priorBefore=phase::TwPlayerFrameBefore,priorMovement=phase::movement;
    const auto priorStock=phase::TwPlayerFrameStock;
    phase::movement=&Movement;phase::TwPlayerFrameBefore=&phase::Before;
    phase::TwPlayerFrameStock=reinterpret_cast<std::uintptr_t>(&TwTestFrameStock);
    SetLastError(0x63);
    TwTestFrameCall(&rec);
    const auto survived=GetLastError();
    phase::TwPlayerFrameStock=priorStock;phase::movement=priorMovement;phase::TwPlayerFrameBefore=priorBefore;
    current=nullptr;
    if(rec.before!=0xd727||rec.atStock!=rec.before||survived!=0x63||
       rec.expectedResume!=rec.actualResume||rec.result!=0xfe546ac1||rec.flags!=rec.expectedFlags||
       rec.mxcsr!=rec.expectedMxcsr)throw std::runtime_error("Twelve Weeks pre-call phase/ABI");
    for(unsigned i=0;i<7;++i)if(rec.gpr[i]!=0xb10u+i)throw std::runtime_error("Twelve Weeks live GPR");
    for(unsigned i=0;i<6;++i)for(unsigned j=0;j<4;++j){
        if(rec.xmm[i][j]!=1+i+0x10*j)throw std::runtime_error("Twelve Weeks live XMM");
    }
}
