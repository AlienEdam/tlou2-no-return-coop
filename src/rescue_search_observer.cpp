#include <winsock2.h>
#include <windows.h>
#include "search_capture.hpp"
#include "parry_fit_guard.hpp"
#include "third_party/minhook/include/MinHook.h"
#include "rescue_event_native.hpp"
#include "rescue_speech_native.inl"
extern "C" {
bool NrObserveEventWindow(std::uintptr_t descriptor,float a,float b,float c,std::uintptr_t row){
    return standalone::rescue_event_native::Window(descriptor,a,b,c,row);
}
void* NrSearchStock[4]{};
std::atomic<unsigned> NrRescueFrameCount{};
void NrObserveRescueStep(std::uintptr_t frame,std::uintptr_t code,unsigned pc){
    const auto error=GetLastError();
    standalone::speech::Loop(frame,code,pc);
    if (!standalone::parry_fit::RefuseMissingAttack(frame, code, pc)) {
        if(auto* f=standalone::rescue_condition::Current())standalone::rescue_condition::Step(*f,frame,code,pc);
    }
    SetLastError(error);
}
void NrRecordSearchExit(unsigned gate){
    const auto error=GetLastError();
    namespace sc=standalone::search_capture;
    static constexpr const char* reasons[]{"common pair veto","defender state A","defender state B"};
    if(const auto* key=sc::finds.Current();key&&gate<3)sc::Note(*key,[&](auto& s){if(!s.early)s.early=reasons[gate];});
    SetLastError(error);
}
}
