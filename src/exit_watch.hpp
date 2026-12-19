// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "status_quit.hpp"
#include <psapi.h>
#include <array>
#include <algorithm>

namespace standalone::status_quit {
inline std::atomic<bool> ready{};
inline std::atomic<HWND> watched{};
inline LRESULT CALLBACK Sent(int code,WPARAM w,LPARAM l){
    if(code>=0){
        const auto& m=*reinterpret_cast<const CWPSTRUCT*>(l);
        if(m.hwnd==watched.load()){
            if(m.message==WM_CLOSE)exit_observations::Message(WM_CLOSE);
            if(m.message==WM_SYSCOMMAND&&(m.wParam&0xfff0)==SC_CLOSE)exit_observations::Message(SC_CLOSE);
        }
    }
    return CallNextHookEx(nullptr,code,w,l);
}
inline LRESULT CALLBACK Queued(int code,WPARAM w,LPARAM l){
    if(code>=0&&w==PM_REMOVE){
        const auto& m=*reinterpret_cast<const MSG*>(l);
        if(m.message==WM_QUIT||(m.message==WM_CLOSE&&m.hwnd==watched.load()))
            exit_observations::Message(m.message);
    }
    return CallNextHookEx(nullptr,code,w,l);
}

// Only ordinary, aligned imports still pointing at the original API. Never
// chain through an unknown hook or change protection on executable pages.
inline unsigned ObserveImports(HMODULE module) noexcept {
    unsigned count=0;
    __try {
        auto* base=reinterpret_cast<BYTE*>(module);
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>65536)return 0;
        const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
        const auto& header=nt->OptionalHeader;
        if(nt->Signature!=IMAGE_NT_SIGNATURE||header.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||
           header.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_IAT)return 0;
        const auto dir=header.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
        if(!dir.VirtualAddress||dir.VirtualAddress%sizeof(void*)||dir.Size>1024*1024||
           dir.VirtualAddress>=header.SizeOfImage||dir.Size>header.SizeOfImage-dir.VirtualAddress)return 0;
        auto** slots=reinterpret_cast<void**>(base+dir.VirtualAddress);
        MEMORY_BASIC_INFORMATION page{};
        for(size_t i=0;i<dir.Size/sizeof(void*);++i){
            auto** slot=slots+i;
            if(!page.BaseAddress||reinterpret_cast<BYTE*>(slot)>=static_cast<BYTE*>(page.BaseAddress)+page.RegionSize){
                if(!VirtualQuery(slot,&page,sizeof(page))||page.AllocationBase!=base||page.State!=MEM_COMMIT||
                   (page.Protect!=PAGE_READONLY&&page.Protect!=PAGE_READWRITE&&page.Protect!=PAGE_WRITECOPY))break;
            }
            const auto expected=*slot;
            void* replacement{};
            if(expected==reinterpret_cast<void*>(originalExit))replacement=reinterpret_cast<void*>(&ObserveExit);
            if(expected==reinterpret_cast<void*>(originalTerminate))replacement=reinterpret_cast<void*>(&ObserveTerminate);
            if(replacement&&ReplaceImport(slot,expected,replacement))++count;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){}
    return count;
}

struct Watch {
    HHOOK sent{},queued{};
    ULONGLONG next{};
    std::array<HMODULE,1024> prior{};
    DWORD length{};
    void Window(HWND window,DWORD thread){
        watched.store(window);
        if(!sent)sent=SetWindowsHookExW(WH_CALLWNDPROC,Sent,nullptr,thread);
        if(!queued)queued=SetWindowsHookExW(WH_GETMESSAGE,Queued,nullptr,thread);
        if(auto* state=exit_observations::live.load())state->windowHooks=unsigned(sent!=nullptr)+2u*unsigned(queued!=nullptr);
    }
    void Refresh(ULONGLONG now){
        auto* state=exit_observations::live.load();
        if(!state||!ready.load())return;
        if(!sent||!queued){
            const HWND window=GetForegroundWindow();
            DWORD owner{};
            const DWORD tid=GetWindowThreadProcessId(window,&owner);
            if(tid&&owner==GetCurrentProcessId()&&!GetWindow(window,GW_OWNER))Window(window,tid);
        }
        if(now<next)return;
        next=now+2000;
        std::array<HMODULE,1024> list{};
        DWORD bytes{};
        if(!K32EnumProcessModules(GetCurrentProcess(),list.data(),sizeof(list),&bytes))return;
        const auto count=(std::min)(size_t(bytes)/sizeof(HMODULE),list.size());
        if(bytes==length&&list==prior)return;
        HMODULE self{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&ready),&self))return;
        const auto main=GetModuleHandleW(nullptr);
        const auto kernel=GetModuleHandleW(L"kernel32.dll"),base=GetModuleHandleW(L"kernelbase.dll"),
                   system=GetModuleHandleW(L"ntdll.dll");
        for(size_t i=0;i<count;++i){
            const auto m=list[i];
            if(!m||m==self||m==main||m==kernel||m==base||m==system)continue;
            HMODULE held{};
            if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(m),&held))continue;
            if(held==m)state->imports.fetch_add(ObserveImports(m));
            FreeLibrary(held);
        }
        prior=list;length=bytes;
        state->scan.fetch_add(1);
    }
    ~Watch(){
        if(sent)UnhookWindowsHookEx(sent);
        if(queued)UnhookWindowsHookEx(queued);
    }
};
}
