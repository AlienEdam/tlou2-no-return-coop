#pragma once
#include "r21_enemy_evaluation_core.hpp"
#include <windows.h>

namespace standalone::r21_enemy_evaluation {
// FindMeleeMove may wait on an engine job. The evaluation belongs to its fiber,
// including across a worker switch. Every nested evaluation masks the outer one.
template<class Value> class FiberValues {
    DWORD index_{FLS_OUT_OF_INDEXES};
    std::atomic<bool> available_{};
    std::atomic<unsigned> live_{};
public:
    bool Any()const{return live_.load(std::memory_order_acquire)!=0;}
    bool Prepare(){
        if(index_==FLS_OUT_OF_INDEXES)index_=FlsAlloc(nullptr);
        const bool ready=index_!=FLS_OUT_OF_INDEXES;
        available_.store(ready,std::memory_order_release);return ready;
    }
    void Close(){
        available_.store(false,std::memory_order_release);
        if(index_!=FLS_OUT_OF_INDEXES){FlsFree(index_);index_=FLS_OUT_OF_INDEXES;}
    }
    const Value* Current()const{
        return available_.load(std::memory_order_acquire)?static_cast<const Value*>(FlsGetValue(index_)):nullptr;
    }
    void Set(const Value* proof){
        if(available_.load(std::memory_order_acquire)&&!FlsSetValue(index_,const_cast<Value*>(proof))){
            // A failed restore cannot expose an expired stack pointer on this or a later call.
            available_.store(false,std::memory_order_release);
        }
    }
    using Job=void(__fastcall*)(void*);
    void Within(const Value* next,Job job,void* argument){
        if(!next&&!Any()){job(argument);return;}
        const auto entryError=GetLastError();
        const Value* previous=Current();
        if(previous==next){SetLastError(entryError);job(argument);return;}
        if(next)live_.fetch_add(1,std::memory_order_release);
        Set(next);SetLastError(entryError);
        __try{job(argument);}
        __finally{
            const auto gameError=GetLastError();Set(previous);
            if(next)live_.fetch_sub(1,std::memory_order_release);
            SetLastError(gameError);
        }
    }
};
using FiberFrames=FiberValues<Subject>;
}
