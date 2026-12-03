#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace standalone::enemy_playback {
inline constexpr double DelayMs=30.0;
struct Sample {std::int64_t sourceUs{},localMs{};};

// Arrival times are recorded once per distinct owner capture. Rendering can run
// more often, including when several observations arrived together.
class History {
    std::array<Sample,8> ring_{};
    unsigned count_{},next_{};
    std::int64_t offsetMs_{};
    const Sample& At(unsigned i)const{return ring_[(next_+ring_.size()-count_+i)%ring_.size()];}
public:
    unsigned Count()const{return count_;}
    const Sample& First()const{return At(0);}
    const Sample& Last()const{return At(count_-1);}
    void Append(std::int64_t sourceUs,std::uint64_t arrivalUs,float& hostFrameMs){
        if(count_&&sourceUs<=Last().sourceUs)return;
        const auto sourceMs=sourceUs/1000;
        const auto transit=static_cast<std::int64_t>(arrivalUs/1000)-sourceMs;
        if(count_){
            const auto step=sourceMs-Last().sourceUs/1000;
            if(step>=3&&step<=60)hostFrameMs=.98f*hostFrameMs+.02f*static_cast<float>(step);
        }
        if(!count_||transit<offsetMs_)offsetMs_=transit;
        else if(transit-offsetMs_>2)++offsetMs_;
        const auto mapped=sourceMs+offsetMs_;
        ring_[next_]={sourceUs,count_?(std::max)(mapped,Last().localMs):mapped};
        next_=(next_+1)%static_cast<unsigned>(ring_.size());
        count_=(std::min)(count_+1,static_cast<unsigned>(ring_.size()));
    }
    std::int64_t AtLocalTime(double localMs)const{
        if(!count_)return 0;
        if(localMs<First().localMs)return First().sourceUs;
        for(unsigned i=1;i<count_;++i){
            const auto& right=At(i);
            if(localMs>=right.localMs)continue;
            const auto& left=At(i-1);
            const double blend=(localMs-left.localMs)/static_cast<double>(right.localMs-left.localMs);
            return left.sourceUs+static_cast<std::int64_t>(std::llround(blend*(right.sourceUs-left.sourceUs)));
        }
        return Last().sourceUs;
    }
    // For contact age checks that need wall time even after visual playback holds.
    std::int64_t TargetOffset()const{return Last().sourceUs-1000*Last().localMs-static_cast<std::int64_t>(DelayMs*1000);}
};
struct Position {
    double localMs{};
    std::uint64_t drawnUs{};
    std::int64_t sourceUs{};
    bool atNewest{};
    std::int64_t Select(const History& history,float hostFrameMs,std::uint64_t nowUs){
        if(!history.Count()||!nowUs)return 0;
        if(drawnUs&&nowUs<=drawnUs)return sourceUs;
        const double target=static_cast<double>(nowUs)/1000.0-DelayMs;
        const double newest=static_cast<double>(history.Last().localMs);
        if(!drawnUs||target-localMs>1000.0){
            localMs=(std::min)(target,newest)-.5;
        }else{
            const double elapsed=(std::min)(static_cast<double>(nowUs-drawnUs)/1000.0,100.0);
            double rate=(std::min)(1.25,1.0+(target-localMs)/150.0);
            const double available=newest-localMs;
            const double frame=(std::max)(5.0,static_cast<double>(hostFrameMs));
            if(available<frame)rate=(std::min)(rate,.75+.25*(std::max)(0.0,available)/frame);
            localMs=(std::min)(target,localMs+rate*elapsed);
        }
        atNewest=localMs>=newest-.5;
        localMs=(std::min)(localMs,newest-.5);
        drawnUs=nowUs;
        sourceUs=(std::max)(sourceUs,history.AtLocalTime(localMs));
        return sourceUs;
    }
};
}
