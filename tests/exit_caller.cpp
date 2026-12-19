// SPDX-License-Identifier: GPL-3.0-only
#include <windows.h>
extern "C" __declspec(dllexport) int EndFixture(BOOL orderly){
    if(orderly)ExitProcess(1);
    // A real handle with only terminate rights, not the pseudo-handle.
    auto self=OpenProcess(PROCESS_TERMINATE,FALSE,GetCurrentProcessId());
    if(!self)return 89;
    const BOOL ok=TerminateProcess(self,1);
    CloseHandle(self);
    return ok?90:91;
}
