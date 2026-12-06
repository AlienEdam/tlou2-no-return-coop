#pragma once
#include <algorithm>
#include <cstdint>
namespace nr_enemy::segmented {
// Monotonic microseconds, with phase retained across ordinary callback jitter.
// Missed deadlines never accumulate a burst after a pause. The packet/byte
// budget remains independently enforced by Send.
struct PublishPacer {
    std::uint64_t next{},last{},interval{};
    bool Ready(std::uint64_t now,std::uint64_t period){
        if(!period)return false;
        if(last&&now<last){next=0;last=0;}
        if(interval!=period){interval=period;next=last?last+period:0;}
        if(next&&now<next)return false;
        last=now;
        next=next&&now-next<period?next+period:now+period;
        return true;
    }
};
}
