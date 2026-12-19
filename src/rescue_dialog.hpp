#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
enum class StruggleState {Unknown,Outside,Visible};

// Script thread only. A shared route failure affects both voices. A
// missing cast affects only its victim, even before the first visible grab.
struct HelpRoute {
    std::array<Id,2> lastFailure{};
    void Fail(Id now){lastFailure.fill(now);}
    void Fail(bool seat,Id now){lastFailure[seat]=now;}
    bool Ready(bool seat,Id now)const{
        const auto last=lastFailure[seat];
        return now>=last&&now-last>=3000;
    }
};
inline HelpRoute helpRoute;

// Script thread only. Each speaker has a separate clock and stage history.
struct DialogHistory {
    speech::Victim victim{};
    Id deadline{},lastVisible{};
    unsigned used{},pending{};
    float began{-1.f};
    bool gap{};
    speech::Key waiting{};
    void Begin(speech::Victim player,float clock){
        *this={};victim=player;began=clock;
    }
    // An observed exit resets the stage clock, even if the next struggle
    // reuses the same move and controller generation.
    bool Exit(StruggleState state,bool rescue)const{
        return state==StruggleState::Outside||(rescue&&(gap||state==StruggleState::Unknown));
    }
    bool Observe(speech::Victim player,StruggleState state,float clock,bool rescue=false){
        // Visible continuity keeps its clock even across a rescue notification.
        // A rescue during an unreadable interval can establish the exit instead.
        if(victim!=player||Exit(state,rescue))*this={};
        gap=state==StruggleState::Unknown;
        if(state!=StruggleState::Visible)return false;
        if(!victim)Begin(player,clock);
        return true;
    }
    float Elapsed(float clock)const{return began>=0&&clock>=began?clock-began:0.f;}
    void ExpireOffer(Id now){
        if(!waiting.stage||now<=deadline)return;
        ++speech::expiredOffers;
        speech::DecisionGuard guard(waiting);
        if(guard.held)speech::Emit(waiting,"silent rescue",{},"opening offer expired");
        waiting={};
        Consume(1);
    }
    unsigned Due(float clock,Id now,bool helpReady=true,bool waitForHost=false){
        if(began<0&&clock>=0)began=clock;
        constexpr float times[]{0.f,0.f,3.45f,11.50f,18.40f};
        for(unsigned stage=1;stage<=4;++stage){
            if(used&(1u<<stage))continue;
            if(Elapsed(clock)<times[stage])return 0;
            // Waiting for the route must not spend the 500 ms request window.
            if((stage==2||stage==4)&&!helpReady)return 0;
            if(pending!=stage){pending=stage;deadline=now+(stage==1&&waitForHost?1500:500);}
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
