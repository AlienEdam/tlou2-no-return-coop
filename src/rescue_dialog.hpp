#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
enum class StruggleState {Unknown,Outside,Visible};

// Script thread only. Each speaker has a separate clock and stage history.
struct DialogHistory {
    Id scope{},deadline{};
    unsigned used{},pending{};
    float began{-1.f};
    bool gap{};
    void Begin(Id room,float clock){
        *this={};scope=room;began=clock;
    }
    // An observed exit resets the stage clock, even if the next struggle
    // reuses the same move and controller generation.
    bool Observe(Id room,StruggleState state,float clock,bool rescue=false){
        // Visible continuity keeps its clock even across a rescue notification.
        // A rescue during an unreadable interval can establish the exit instead.
        if(state==StruggleState::Outside||(rescue&&(gap||state==StruggleState::Unknown)))*this={};
        gap=state==StruggleState::Unknown;
        if(state!=StruggleState::Visible)return false;
        if(scope!=room)Begin(room,clock);
        return true;
    }
    float Elapsed(float clock)const{return began>=0&&clock>=began?clock-began:0.f;}
    unsigned Due(float clock,Id now){
        if(began<0&&clock>=0)began=clock;
        constexpr float times[]{0.f,0.f,3.45f,11.50f,18.40f};
        for(unsigned stage=1;stage<=4;++stage){
            if(used&(1u<<stage))continue;
            if(Elapsed(clock)<times[stage])return 0;
            if(pending!=stage){pending=stage;deadline=now+500;}
            if(now<=deadline)return stage;
            used|=1u<<stage;
        }
        return 0;
    }
    bool Consume(unsigned stage){
        if(!stage||stage>4||pending!=stage||(used&(1u<<stage)))return false;
        used|=1u<<stage;return true;
    }
    std::array<Id,7> Arguments(unsigned stage,Id speaker)const{
        const Id event=stage==1?speech::Grabbed:stage==3?speech::Desperate:speech::Help;
        return {event,speaker};
    }
};
}
