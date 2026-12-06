#pragma once
#include "enemy_ping_wire.hpp"
#include <ostream>

namespace standalone::enemy_ping {
// Written under the channel lock. Formatting always uses a private snapshot.
struct FrameTiming {
    struct MarkEvent {
        Id tick{},serial{},originBoot{};
        Target target{};
        std::uint32_t run{},encounter{};
        bool originHost{},local{};
    };
    struct Gap {Id from{},to{};};
    static constexpr Id MinGapMs=150;
    std::array<MarkEvent,32> marks{};
    std::array<Gap,16> gaps{};
    Id markCount{},gapCount{},skippedGaps{};

    void Accepted(const Room& room,Id tick,Id serial,Target target,bool local){
        const bool originHost=local?room.link.host:!room.link.host;
        const auto boot=originHost?room.link.hostBoot:room.link.joinBoot;
        marks[markCount++%marks.size()]={tick,serial,boot,target,room.link.run,room.link.encounter,originHost,local};
    }
    void LongGap(Id from,Id to){
        if(gapCount&&to<=gaps[(gapCount-1)%gaps.size()].to)return;
        gaps[gapCount++%gaps.size()]={from,to};
    }
    void Write(std::ostream& out)const{
        out<<"{\"minGapMs\":"<<MinGapMs<<",\"markCount\":"<<markCount<<",\"marks\":[";
        const auto first=markCount-std::min<Id>(markCount,marks.size());
        for(auto i=first;i<markCount;++i){
            const auto& m=marks[i%marks.size()];
            if(i!=first)out<<',';
            out<<"{\"tick\":"<<m.tick<<",\"origin\":\""<<(m.originHost?"host":"guest")
               <<"\",\"originBoot\":\""<<m.originBoot<<"\",\"local\":"<<(m.local?"true":"false")<<",\"serial\":\""<<m.serial
               <<"\",\"run\":"<<m.run<<",\"encounter\":"<<m.encounter<<",\"spawner\":\""
               <<m.target.spawner<<"\",\"occurrence\":"<<m.target.occurrence<<'}';
        }
        out<<"],\"gapCount\":"<<gapCount<<",\"skippedGaps\":"<<skippedGaps<<",\"frameGaps\":[";
        const auto start=gapCount-std::min<Id>(gapCount,gaps.size());
        for(auto i=start;i<gapCount;++i){
            if(i!=start)out<<',';
            const auto& g=gaps[i%gaps.size()];out<<'['<<g.from<<','<<g.to<<']';
        }
        out<<"]}";
    }
};
}
