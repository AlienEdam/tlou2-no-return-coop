#include <winsock2.h>
#include <windows.h>
#include "search_capture.hpp"
extern "C" {
void* NrSearchStock[3]{};
void NrRecordSearchExit(unsigned gate){
    const auto error=GetLastError();
    namespace sc=standalone::search_capture;
    static constexpr const char* reasons[]{"common pair veto","defender state A","defender state B"};
    if(const auto* key=sc::finds.Current();key&&gate<3)sc::Note(*key,[&](auto& s){if(!s.early)s.early=reasons[gate];});
    SetLastError(error);
}
}
