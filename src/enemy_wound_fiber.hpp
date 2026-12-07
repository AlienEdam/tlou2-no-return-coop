#pragma once
#include <atomic>
#include <cstdint>
#include <windows.h>

namespace standalone::enemy_wound_fiber {
// The engine can suspend a script or particle submission and run a different
// native attack on the same OS thread. Keep stack-owned witnesses on their fiber.
template<class T> class Slot {
    const DWORD index_=FlsAlloc(nullptr);
    std::atomic<unsigned> occupied_{};
public:
    T* Get()const{
        if(!occupied_.load(std::memory_order_acquire)||index_==FLS_OUT_OF_INDEXES)return nullptr;
        const auto saved=GetLastError();
        auto* p=static_cast<T*>(FlsGetValue(index_));
        SetLastError(saved);return p;
    }
    T* Set(T* p){
        if(index_==FLS_OUT_OF_INDEXES)return nullptr;
        const auto saved=GetLastError();auto* prior=Get();
        if(prior!=p&&FlsSetValue(index_,const_cast<void*>(static_cast<const void*>(p)))){
            if(!prior&&p)occupied_.fetch_add(1,std::memory_order_release);
            if(prior&&!p)occupied_.fetch_sub(1,std::memory_order_release);
        }
        SetLastError(saved);return prior;
    }
};

// The stock damage call can yield. An unrelated physical hit on the same worker
// must not borrow a signed replay's health component or enemy ID. FLS holds
// the integer value as opaque data; the game never dereferences it.
class ReplayIdentity {
    Slot<void> storage_;
public:
    operator std::uintptr_t() const {return reinterpret_cast<std::uintptr_t>(storage_.Get());}

    class Scope {
        ReplayIdentity& owner_;
        void* const previous_;
    public:
        Scope(ReplayIdentity& owner,std::uintptr_t value):owner_(owner),
            previous_(owner.storage_.Set(reinterpret_cast<void*>(value))){}
        Scope(const Scope&)=delete;
        Scope& operator=(const Scope&)=delete;
        ~Scope(){owner_.storage_.Set(previous_);}
    };
};
}
