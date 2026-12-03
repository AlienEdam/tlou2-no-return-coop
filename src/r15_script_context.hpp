#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>

namespace standalone::r15_context {
using HasSlot=bool(__fastcall*)(unsigned);
using ReadSlot=void(__fastcall*)(unsigned,std::uintptr_t*);
using SelectTask=std::uintptr_t(__fastcall*)(void*,bool,bool);

inline HasSlot hasSlot{};
inline ReadSlot readSlot{};

struct Frame {
    std::uintptr_t context{};
    int top{};
    bool Idle() const {return context!=0&&top==-1;}
};

// These accessors are the same pinned engine fiber-slot readers used by practice.
// A script's fifth ABI argument and its argument-stack owner are different objects.
inline Frame Current() {
    Frame frame{};
    __try {
        if(!hasSlot||!readSlot||!hasSlot(5))return {};
        readSlot(5,&frame.context);
        if(frame.context<0x10000||(frame.context&7)||frame.context>UINTPTR_MAX-0x414)return {};
        frame.top=*reinterpret_cast<const volatile int*>(frame.context+0x410);
    }__except(NR_FREEZE_FILTER(155, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
              ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return {};}
    return frame;
}

struct Gate {
    std::atomic_flag busy=ATOMIC_FLAG_INIT;
    std::atomic<std::uintptr_t> owner{};
    std::atomic<std::uint64_t> accepted{},overlap{},unavailable{},nested{};
    template<class Read> bool Enter(Read read) {
        if(busy.test_and_set(std::memory_order_acquire)){
            overlap.fetch_add(1,std::memory_order_relaxed);
            return false;
        }
        const Frame frame=read();
        if(frame.Idle()){
            owner.store(frame.context,std::memory_order_release);
            accepted.fetch_add(1,std::memory_order_relaxed);
            return true;
        }
        (frame.context?nested:unavailable).fetch_add(1,std::memory_order_relaxed);
        busy.clear(std::memory_order_release);
        return false;
    }
    void Leave(){owner.store(0,std::memory_order_release);busy.clear(std::memory_order_release);}
};

inline Gate gate;
class Scope {
    Gate& gate_;
    bool entered_;
public:
    explicit Scope(Gate& owner=gate,Frame(*read)()=&Current):gate_(owner),entered_(gate_.Enter(read)){}
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
    ~Scope(){if(entered_)gate_.Leave();}
    explicit operator bool() const {return entered_;}
};

// The stock current-task native reads this exact field after calling the selector.
// Neither the lookup nor a failed read opens another retail SsArgs frame.
inline bool ReadTaskSymbol(SelectTask select,void* manager,std::uint64_t& result) {
    result=0;
    if(!select||!manager)return false;
    __try{
        const auto task=select(manager,false,false);
        if(!task||task>UINTPTR_MAX-0x30)return false;
        result=*reinterpret_cast<const volatile std::uint64_t*>(task+0x28);
        return true;
    }__except(NR_FREEZE_FILTER(156, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
              ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return false;}
}

inline bool CurrentTask(std::uintptr_t game,std::uint64_t& result){
    return game&&ReadTaskSymbol(reinterpret_cast<SelectTask>(game+0x1b73b10),reinterpret_cast<void*>(game+0x933c850),result);
}

// Only a failure outside a registered retail argument frame can be translated
// into a refused injected call. An engine assert or partially entered native
// retains its original exception and fault site.
inline bool OwnsIdleFrame(){
    const auto frame=Current();
    return frame.Idle()&&gate.owner.load(std::memory_order_acquire)==frame.context;
}
inline int NativeException(DWORD code){
    if(code!=EXCEPTION_ACCESS_VIOLATION&&code!=EXCEPTION_IN_PAGE_ERROR)return EXCEPTION_CONTINUE_SEARCH;
    return OwnsIdleFrame()?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;
}
}
