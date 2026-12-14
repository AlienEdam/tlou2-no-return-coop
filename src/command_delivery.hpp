#pragma once
#include "commands.hpp"
#include <array>
#include <atomic>
#include <deque>
#include <utility>

namespace standalone::command_delivery {
enum class Result { Sent, Invalid, SocketFailure };
inline std::atomic<std::uint64_t> recovered{}, retired{}, highWater{};

// The network worker owns one FIFO per ordinary infected publisher. A frame and
// its dictionary stay together until the socket accepts them or that lease ends.
class Pending {
    std::uint64_t binding_{};
    std::deque<r97_commands::Record> frames_;
public:
    static constexpr unsigned Burst=8;
    std::size_t Size() const {return frames_.size();}
    void Bind(std::uint64_t binding){
        if(binding==binding_)return;
        if(!frames_.empty()){retired.fetch_add(frames_.size(),std::memory_order_relaxed);frames_.clear();}
        binding_=binding;
    }
    template<class Send> void Retry(Send&& send){
        for(unsigned n=0;n<Burst&&!frames_.empty();++n){
            const auto result=send(frames_.front());
            if(result==Result::SocketFailure)break;
            if(result==Result::Sent)++recovered;
            frames_.pop_front();
        }
    }
    template<class Take,class Send>
    bool Publish(std::uint64_t binding,r97_commands::Record& fresh,Take&& take,Send&& send){
        Bind(binding);
        if(!binding){
            if(take(fresh))send(fresh);
            return false;
        }
        // Reserve the next socket opportunity for a newly due pose. Old bursts
        // must not delay the current pose when the socket admits one datagram at a time.
        // The peer fences older sequences before touching its clip dictionary.
        if(take(fresh)&&send(fresh)==Result::SocketFailure){
            frames_.push_back(std::move(fresh));
            // Only the room socket worker produces these queues.
            if(frames_.size()>highWater.load(std::memory_order_relaxed))
                highWater.store(frames_.size(),std::memory_order_relaxed);
            return false;
        }
        return !frames_.empty();
    }
};

// All slots share one socket. Reserve every newly due datagram in this pass
// before an older stream can spend the capacity available to another actor.
template<std::size_t N,class Binding,class Take,class Send>
void Service(std::array<Pending,N>& slots,r97_commands::Record& scratch,Binding&& binding,Take&& take,Send&& send){
    std::array<bool,N> retry{};
    for(unsigned i=0;i<N;++i){
        const auto lease=binding(i);
        retry[i]=slots[i].Publish(lease,scratch,[&](auto& frame){return take(i,frame);},
                                  [&](const auto& frame){return send(i,lease!=0,frame);});
    }
    for(unsigned i=0;i<N;++i)if(retry[i])
        slots[i].Retry([&](const auto& frame){return send(i,true,frame);});
}
}
