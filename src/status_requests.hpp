#pragma once
#include <winsock2.h>
#include <windows.h>
#include <array>
#include <atomic>
#include <exception>
#include <system_error>
#include <thread>

namespace standalone::status_writer {
// Single producer and single consumer. Each owns one slot. Exchange transfers
// the middle slot and its unread bit together, including when replacing a request.
template<class Snapshot> class Requests {
    static constexpr unsigned unread=4;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::array<Snapshot,3> slots{};
    unsigned producer=0, consumer=1;
    std::atomic<unsigned> middle{2};
    HANDLE wake{};
    std::jthread thread;
public:
    Requests()=default;
    Requests(const Requests&)=delete;
    ~Requests(){Stop();if(wake)CloseHandle(wake);}
    template<class Build,class Flush,class Failure>
    bool Start(Build build,Flush flush,Failure failure){
        wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!wake)return false;
        try {
            thread=std::jthread([this,build,flush,failure](std::stop_token stop){
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
                for(;;){
                    WaitForSingleObject(wake,1000);
                    // Stop is requested by the producer after its final publish.
                    // Sample it first so that a racing final request is drained.
                    const bool ending=stop.stop_requested();
                    if(middle.load(std::memory_order_acquire)&unread){
                        consumer=middle.exchange(consumer,std::memory_order_acq_rel)&~unread;
                        try{build(slots[consumer]);}catch(const std::exception&){failure();}
                    }
                    try{flush();}catch(const std::exception&){failure();}
                    if(ending)break;
                }
            });
        }catch(const std::system_error&){return false;}
        return true;
    }
    Snapshot& Next(){return slots[producer];}
    bool Publish(){
        const auto old=middle.exchange(producer|unread,std::memory_order_acq_rel);
        producer=old&~unread;
        SetEvent(wake);
        return (old&unread)!=0;
    }
    void Stop(){
        if(thread.joinable()){thread.request_stop();SetEvent(wake);thread.join();}
    }
};
}
