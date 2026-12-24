#pragma once
#include <winsock2.h>
#include <windows.h>
#include <array>
#include <atomic>
#include <exception>
#include <system_error>
#include <thread>
#include <memory>
#include "worker_deadline.hpp"

namespace standalone::status_writer {
// Single producer and single consumer. Each owns one slot. Exchange transfers
// the middle slot and its unread bit together, including when replacing a request.
template<class Snapshot> class Requests {
    static constexpr unsigned unread=4;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    struct State {
        std::array<Snapshot,3> slots{};
        unsigned producer=0, consumer=1;
        std::atomic<unsigned> middle{2};
        HANDLE wake{};
        ~State(){if(wake)CloseHandle(wake);}
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    std::jthread thread;
public:
    Requests()=default;
    Requests(const Requests&)=delete;
    ~Requests(){Stop();}
    template<class Build,class Flush,class Failure>
    bool Start(Build build,Flush flush,Failure failure){
        state->wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!state->wake)return false;
        try {
            thread=std::jthread([s=state,build,flush,failure](std::stop_token stop){
                auto& [slots,producer,consumer,middle,wake]=*s;
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
                for(;;){
                    WaitForSingleObject(wake,1000);
                    // Stop is requested by the producer after its final publish.
                    // Sample it first so that a racing final request is drained.
                    const bool ending=stop.stop_requested();
                    if(result_trace::Expired())break;
                    if(middle.load(std::memory_order_acquire)&unread){
                        consumer=middle.exchange(consumer,std::memory_order_acq_rel)&~unread;
                        try{build(slots[consumer]);}catch(const std::exception&){failure();}
                    }
                    if(result_trace::Expired())break;
                    try{flush();}catch(const std::exception&){failure();}
                    if(ending)break;
                }
            });
        }catch(const std::system_error&){return false;}
        return true;
    }
    Snapshot& Next(){return state->slots[state->producer];}
    bool Publish(){
        const auto old=state->middle.exchange(state->producer|unread,std::memory_order_acq_rel);
        state->producer=old&~unread;
        SetEvent(state->wake);
        return (old&unread)!=0;
    }
    // Ordinary users may capture references. Only the process-lifetime
    // writer opts into bounded shutdown with self-owned callbacks.
    bool Stop(bool bounded=false){
        if(!thread.joinable())return true;
        thread.request_stop();SetEvent(state->wake);
        if(bounded)return result_trace::Finish(thread,"status writer");
        thread.join();return true;
    }
};
}
