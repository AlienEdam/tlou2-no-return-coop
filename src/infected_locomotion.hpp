// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "host_motion.hpp"

namespace standalone::infected_locomotion {
using namespace host_motion;

// Played only while this live guest copy has ordinary matched ownership.
// Each knot has a guest presentation deadline and an authenticated host stamp.
class Stream {
    static constexpr Time Delay = 100000;
    struct Knot { Source source{}; Time begin{},due{}; };
    std::array<Knot,32> knots_{};
    unsigned first_{}, count_{};
    Knot& At(unsigned i){return knots_[(first_+i)%knots_.size()];}
    void Pop(){first_=(first_+1)%knots_.size();--count_;}
public:
    void Clear(){first_=count_=0;}
    bool Active()const{return count_!=0;}
    void Push(const Source& s){
        if(s.age>FreshUs)return;
        // The first pose is immediately visible. Its successor can start a
        // blend on arrival while the regular playback margin fills.
        Time begin=s.received,due=count_?s.received+Delay:s.received;
        if(count_){
            auto& last=At(count_-1);
            const auto advance=static_cast<std::int32_t>(s.captured-last.source.captured);
            if(s.sequence<=last.source.sequence||s.received<last.source.received||advance<=0)return;
            // A late receipt starts a new blend at arrival, after the held interval.
            if(last.due>=s.received){
                // Keep the host cadence, with a fixed receiver playout margin.
                begin=last.due;
                due=(std::min)(due,last.due+static_cast<Time>(advance));
            }
            if(due==last.due){last.source=s;return;}
        }
        if(count_==knots_.size())Pop();
        At(count_++)={s,begin,due};
    }
    Choice Draw(Time present,Time now){
        if(!count_)return {};
        while(count_>1&&At(1).due<=present)Pop();
        const auto& a=At(0);
        if(count_==1||present<=At(1).begin){
            const auto age=Age(a.source,now);
            return {a.source.pose,age>FreshUs?Phase::Held:Phase::Fresh,age,
                    a.source,a.source.sequence,a.source.captured};
        }
        const auto& b=At(1);
        const double weight=double(present-b.begin)/double(b.due-b.begin);
        const auto stamp=a.source.captured+static_cast<std::uint32_t>(weight*(b.source.captured-a.source.captured));
        return {Blend(a.source.pose,b.source.pose,weight),Phase::Interpolated,Age(b.source,now),
                b.source,a.source.sequence,stamp};
    }
};
}

