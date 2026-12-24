// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "status_quit.hpp"

namespace standalone::status_quit {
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
        // WM_CLOSE can be cancelled. WM_QUIT is the queue's final notice.
        if(m.message==WM_QUIT)Request();
    }
    return CallNextHookEx(nullptr,code,w,l);
}

struct Watch {
    HHOOK sent{},queued{};
    DWORD thread{};
    ULONGLONG next{};
    void Reset(){
        watched.store(nullptr);
        if(sent)UnhookWindowsHookEx(sent);
        if(queued)UnhookWindowsHookEx(queued);
        sent=queued=nullptr;
        thread=0;
        if(auto* state=exit_observations::live.load())state->windowHooks=0;
    }
    void Window(HWND window,DWORD tid){
        if(thread!=tid)Reset();
        watched.store(window);
        thread=tid;
        if(!sent)sent=SetWindowsHookExW(WH_CALLWNDPROC,Sent,nullptr,thread);
        if(!queued)queued=SetWindowsHookExW(WH_GETMESSAGE,Queued,nullptr,thread);
        if(auto* state=exit_observations::live.load())state->windowHooks=unsigned(sent!=nullptr)+2u*unsigned(queued!=nullptr);
    }
    void Refresh(ULONGLONG now){
        if(now>=next)Refresh(now,GetForegroundWindow());
    }
    void Refresh(ULONGLONG now,HWND window){
        // The quit notice matters without recording: it lets the worker say goodbye.
        if(now<next)return;
        next=now+250;
        DWORD owner{};
        const DWORD tid=GetWindowThreadProcessId(window,&owner);
        if(tid&&owner==GetCurrentProcessId()&&!GetWindow(window,GW_OWNER))Window(window,tid);
        else if(thread&&(GetWindowThreadProcessId(watched.load(),&owner)!=thread||owner!=GetCurrentProcessId()))Reset();
    }
    ~Watch(){Reset();}
};
}
