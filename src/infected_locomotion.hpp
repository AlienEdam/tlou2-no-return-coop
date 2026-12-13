// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_root_gap.hpp"

namespace standalone::infected_locomotion {
using namespace host_motion;

// Played only while this live guest copy has ordinary matched ownership.
// Each knot has a guest presentation deadline and an authenticated host stamp.
class Stream {
    static constexpr Time BaseDelay = 100000, MaxDelay = 150000;
    Time margin_ = BaseDelay, severeBurst_{};
    // Arm after transit grows by more than an entire freshness window. A
    // second late delivery confirms that spending more latency is worthwhile.
    // Sender and receiver intervals are compared on their respective clocks.
    void Observe(Time receipt, Time interval, Time advance) {
        margin_ -= (std::min)(margin_ - BaseDelay, interval / 125);
        if (advance > FreshUs) {
            margin_ = BaseDelay;
            severeBurst_ = 0;
            return;
        }
        if (interval <= advance) return;
        const Time excess = interval - advance;
        const Time needed = (std::min)(MaxDelay, advance + 13 * (std::min)(excess, MaxDelay) / 10 + 2000);
        if (excess < BaseDelay / 2 || needed <= BaseDelay) return;
        if (severeBurst_ && receipt - severeBurst_ <= 2000000)
            margin_ = (std::max)(margin_, needed);
        if (excess > FreshUs) severeBurst_ = receipt;
    }
    struct Knot { Source source{}; Time begin{},due{}; };
    std::array<Knot,48> knots_{};
    unsigned first_{}, count_{}, retained_{};
    RootGap gap_;
    Knot& At(unsigned i){return knots_[(first_+i)%knots_.size()];}
    void Pop(){first_=(first_+1)%knots_.size();--count_;}
public:
    void Clear(){first_=count_=retained_=0;gap_={};margin_=BaseDelay;severeBurst_=0;}
    bool Projected()const{return gap_.predicted;}
    bool Active()const{return count_!=0;}
    void Push(const Source& s){
        if(s.age>FreshUs||!s.sequence||!nr_enemy::Valid(s.pose))return;
        // The first pose is immediately visible. Its successor can start a
        // blend on arrival while the regular playback margin fills.
        Time begin=s.received,due=s.received;
        if(count_){
            auto& last=At(count_-1);
            const auto advance=static_cast<std::int32_t>(s.captured-last.source.captured);
            if(s.sequence<=last.source.sequence||s.received<last.source.received||advance<=0)return;
            Observe(s.received, s.received-last.source.received, static_cast<Time>(advance));
            due=s.received+margin_;
            // A late receipt starts a new blend at arrival, after the held interval.
            if(last.due>=s.received){
                // Build extra measured headroom gradually, without freezing the clock.
                // Limit the accumulated lead relative to the original 100 ms schedule.
                begin=last.due;
                const Time nominal=last.due+static_cast<Time>(advance);
                const Time grow=margin_>BaseDelay ? static_cast<Time>(advance)/10 : 0;
                due=(std::min)(due,nominal+grow);
            }
            // A discontinuous capture can arrive in the same burst as a knot
            // already scheduled with extra margin. Keep its existing deadline.
            if(due<=last.due){last.source=s;return;}
        }
        if(count_==knots_.size())Pop();
        At(count_++)={s,begin,due};
        retained_=(std::min)(retained_+1,static_cast<unsigned>(knots_.size()));
    }
    Choice Draw(Time present,Time now){
        if(!count_)return {};
        while(count_>1&&At(1).due<=present)Pop();
        const auto& a=At(0);
        if(count_==1||present<=At(1).begin){
            const auto age=Age(a.source,now);
            Choice c{a.source.pose,age>FreshUs?Phase::Held:Phase::Fresh,age,
                    a.source,a.source.sequence,a.source.captured};
            // A past severe transit spike identifies a bursty connection.
            // Otherwise begin only after the full receipt freshness window.
            const bool burst=severeBurst_ && a.source.received>=severeBurst_ &&
                             a.source.received-severeBurst_<=2000000;
            const Time start=burst?a.due:(std::max)(a.due,a.source.received+FreshUs);
            const bool exhausted=count_==1 || present<At(1).begin;
            const Time elapsed=exhausted && present>start?present-start:0;
            if(elapsed && gap_.sequence!=a.source.sequence){
                gap_.Measure(retained_-count_+1,[&](unsigned back)->const Source&{
                    return knots_[(first_+knots_.size()-back)%knots_.size()].source;
                });
            }
            gap_.Present(c,present,elapsed && gap_.sequence==a.source.sequence && gap_.moving,elapsed);
            return c;
        }
        const auto& b=At(1);
        const double weight=double(present-b.begin)/double(b.due-b.begin);
        const auto stamp=a.source.captured+static_cast<std::uint32_t>(weight*(b.source.captured-a.source.captured));
        Choice c{Blend(a.source.pose,b.source.pose,weight),Phase::Interpolated,Age(b.source,now),
                b.source,a.source.sequence,stamp};
        gap_.Present(c,present,false,0);
        return c;
    }
};
}

