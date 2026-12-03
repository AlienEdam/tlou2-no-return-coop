#pragma once
#include "src/r15_script_context.hpp"
#include <array>
#include <cstring>
#include <future>

namespace r15_context_fixture {
namespace vm=standalone::r15_context;
inline thread_local std::uintptr_t fiberSlot{};
inline thread_local unsigned badSlot{};
inline bool __fastcall Has(unsigned index){
    if(index!=5)++badSlot;
    return index==5&&fiberSlot!=0;
}
inline void __fastcall Read(unsigned index,std::uintptr_t* out){
    if(index!=5)++badSlot;
    *out=index==5?fiberSlot:0;
}

struct TestFiber {
    alignas(16) std::array<unsigned char,0x420> storage{};
    vm::HasSlot oldHas{vm::hasSlot};
    vm::ReadSlot oldRead{vm::readSlot};
    std::uintptr_t previous{fiberSlot};
    TestFiber(){
        vm::hasSlot=&Has;vm::readSlot=&Read;fiberSlot=reinterpret_cast<std::uintptr_t>(storage.data());SetDepth(-1);
    }
    void SetDepth(int value){std::memcpy(storage.data()+0x410,&value,sizeof(value));}
    ~TestFiber(){fiberSlot=previous;vm::hasSlot=oldHas;vm::readSlot=oldRead;}
    TestFiber(const TestFiber&)=delete;
    TestFiber& operator=(const TestFiber&)=delete;
};
struct Task {unsigned char fields[0x28]{};std::uint64_t symbol{};};
static_assert(offsetof(Task,symbol)==0x28);
inline bool selected{};
inline std::uintptr_t __fastcall Select(void* manager,bool first,bool second){
    selected=manager&&!first&&!second;
    return selected?reinterpret_cast<std::uintptr_t>(manager):0;
}

inline int AccessFilter(DWORD code){
    __try{RaiseException(code,0,0,nullptr);}
    __except(vm::NativeException(GetExceptionCode())){return 1;}
    return 0;
}
inline int DeliverException(DWORD code){
    __try{return AccessFilter(code);}
    __except(GetExceptionCode()==code?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return 2;}
}
}

static void R15ScriptContextUnits(){
    namespace f=r15_context_fixture;
    namespace vm=standalone::r15_context;
    const auto oldHas=vm::hasSlot;const auto oldRead=vm::readSlot;
    vm::hasSlot=&f::Has;vm::readSlot=&f::Read;
    alignas(16) std::array<unsigned char,0x420> frame{};
    const auto setTop=[&](int top){std::memcpy(frame.data()+0x410,&top,sizeof(top));};
    auto& gate=vm::gate;
    f::fiberSlot=0;
    {vm::Scope missing(gate);Check(!missing,"synthetic script work requires the retail fiber's own slot 5");}
    f::fiberSlot=reinterpret_cast<std::uintptr_t>(frame.data());
    for(const int depth:{0,1,15,16,-2}){
        setTop(depth);vm::Scope nested(gate);
        Check(!nested,"a live retail native or invalid depth retains ownership");
    }
    setTop(-1);
    {
        vm::Scope held(gate);Check(bool(held),"idle retail frame admits the mod's work");
        vm::Scope recurse(gate);Check(!recurse,"same-thread reentry cannot borrow the first native's frame");
        const bool refused=std::async(std::launch::async,[&]{
            f::fiberSlot=reinterpret_cast<std::uintptr_t>(frame.data());
            vm::Scope competing(gate);f::fiberSlot=0;return !competing;
        }).get();
        Check(refused&&gate.overlap==2,"a second worker yields immediately and cannot release the first worker's claim");
        f::Task task{};task.symbol=0x78563412;std::uint64_t value{};f::selected=false;
        Check(vm::ReadTaskSymbol(&f::Select,&task,value)&&f::selected&&value==task.symbol,
              "practice can read the exact retail task without recursively calling a script native");
        Check(f::DeliverException(EXCEPTION_BREAKPOINT)==2,"engine asserts retain their original exception");
        Check(f::DeliverException(EXCEPTION_ACCESS_VIOLATION)==1,"outside an SsArgs frame an injected read failure can be refused");
        alignas(16) std::array<unsigned char,0x420> foreign{};
        const int idle=-1;std::memcpy(foreign.data()+0x410,&idle,sizeof(idle));
        f::fiberSlot=reinterpret_cast<std::uintptr_t>(foreign.data());
        Check(f::DeliverException(EXCEPTION_ACCESS_VIOLATION)==2,"another fiber's idle context cannot handle this native's fault");
        f::fiberSlot=reinterpret_cast<std::uintptr_t>(frame.data());setTop(0);
        Check(f::DeliverException(EXCEPTION_ACCESS_VIOLATION)==2,"a fault after argument-frame registration keeps the original exception");
        setTop(-1);
    }
    {vm::Scope again(gate);Check(bool(again)&&gate.accepted==2&&gate.nested==5&&gate.unavailable==1&&!f::badSlot,
         "the next eligible VM callback can retry without resetting engine memory");}
    f::fiberSlot=0;vm::hasSlot=oldHas;vm::readSlot=oldRead;
}
