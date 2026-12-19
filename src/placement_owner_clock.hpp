#pragma once
#include "tw_movement.hpp"
#include <limits>
#include <optional>

namespace standalone::placement_clock {
using tw_movement::Locator;
struct Match {
    Locator copy{},owner{};
    std::uint64_t sourceUs{};
    double localMs{};
};

// Source clocks on two PCs have different origins. Estimate their offset from
// minimum observed transit in a short window and the measured half RTT. Sample
// the host body at that capture time, never the receiver's smoothed draw target.
class Samples {
    struct Owner {
        std::uint32_t seq{};
        std::uint64_t us{};
        double arrival{};
        Locator pose{};
        bool state{},animation{};
    };
    struct Copy { double ms{}; Locator pose{}; };
    std::array<Owner,32> owner_{};
    std::array<Copy,16> copy_{};
    unsigned next_{},count_{};
    std::uint64_t lease_{};
    static constexpr double MaxGapMs=50.;
public:
    bool Contains(std::uint64_t lease,std::uint64_t sourceUs)const{
        return lease&&lease==lease_&&sourceUs&&std::any_of(owner_.begin(),owner_.end(),[&](const Owner& row){
            return row.us==sourceUs&&row.state&&row.animation;
        });
    }
    void Packet(std::uint32_t seq,std::uint64_t us,double arrival,const Locator* state){
        if(!us||!std::isfinite(arrival))return;
        auto& row=owner_[seq%owner_.size()];
        if(row.us!=us||row.seq!=seq){row={};row.us=us;row.seq=seq;}
        if(state){row.pose=*state;row.arrival=arrival;row.state=true;}
        else row.animation=true;
    }
    void Observe(std::uint64_t lease,double ms,const Locator& pose){
        if(lease!=lease_){lease_=lease;count_=next_=0;}
        if(!lease||!std::isfinite(ms))return;
        if(count_){
            const auto& prior=copy_[(next_+copy_.size()-1)%copy_.size()];
            if(ms<prior.ms)return;
            if(ms-prior.ms<1.&&pose.position==prior.pose.position&&pose.rotation==prior.pose.rotation)return;
        }
        copy_[next_]={ms,pose};
        next_=(next_+1)%static_cast<unsigned>(copy_.size());
        count_=(std::min)(count_+1,static_cast<unsigned>(copy_.size()));
    }
    std::optional<double> LocalTime(double now,double oneWay,std::uint64_t us,const Owner*& latest)const{
        if(!std::isfinite(oneWay)||oneWay<=0)return {};
        double offset=std::numeric_limits<double>::max();
        unsigned endpoints{};
        for(const auto& row:owner_){
            // Repeated last-good state after an unreadable capture has no matching animation packet.
            if(!row.state||!row.animation||row.arrival>now||now-row.arrival>250.)continue;
            offset=(std::min)(offset,row.arrival-static_cast<double>(row.us)/1000.);
            if(!latest||row.us>latest->us)latest=&row;
            ++endpoints;
        }
        if(endpoints<2)return {};
        return static_cast<double>(us?us:latest->us)/1000.+offset-oneWay;
    }
    bool Fresh(std::uint64_t us,double now,double oneWay)const{
        const Owner* latest=nullptr;
        const auto sample=LocalTime(now,oneWay,us,latest);
        return us&&sample&&*sample<=now&&now-*sample<=150.;
    }
    std::optional<Match> At(std::uint64_t lease,double now,double oneWay)const{
        if(!lease||lease!=lease_||!count_||!std::isfinite(oneWay)||oneWay<=0||oneWay>MaxGapMs)return {};
        const Owner* latest=nullptr;
        const auto mapped=LocalTime(now,oneWay,0,latest);
        if(!mapped)return {};
        const auto at=*mapped;
        if(at>now||now-at>MaxGapMs)return {};
        const Copy* before=nullptr;
        const Copy* after=nullptr;
        for(unsigned i=0;i<count_;++i){
            const auto& row=copy_[(next_+copy_.size()-1-i)%copy_.size()];
            if(row.ms>=at&&(!after||row.ms<after->ms))after=&row;
            if(row.ms<=at&&(!before||row.ms>before->ms))before=&row;
        }
        if(!before||!after||after->ms-before->ms>MaxGapMs)return {};
        const auto t=after->ms==before->ms?0.f:static_cast<float>((at-before->ms)/(after->ms-before->ms));
        Locator copy{};
        for(unsigned i=0;i<3;++i)copy.position[i]=std::lerp(before->pose.position[i],after->pose.position[i],t);
        copy.rotation=tw_movement::detail::Slerp(before->pose.rotation,after->pose.rotation,t);
        return Match{copy,latest->pose,latest->us,at};
    }
};
}
