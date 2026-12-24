// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include <thread>

namespace standalone::result_trace {
// Background owner only. Callers that use the deadline must give a late
// worker its own state, never references into a returning stack frame.
inline bool Finish(std::jthread& worker,const char* name){
    if(!worker.joinable())return true;
    worker.request_stop();
    const auto until=deadline.load();
    if(until){
        const auto now=GetTickCount64();
        const auto left=now<until?static_cast<DWORD>(until-now):0;
        const auto wait=WaitForSingleObject(worker.native_handle(),left);
        Exit(name,{wait,left});
        if(wait!=WAIT_OBJECT_0){worker.detach();return false;}
    }
    worker.join();
    return true;
}
}
