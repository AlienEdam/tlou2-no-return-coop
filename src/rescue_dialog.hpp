#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
enum class StruggleState {Unknown,Outside,Visible};
inline bool CurrentOffer(const Message& m,const Grab& g,HostHold stamp,Id now){
    if(!g||m.id.grab!=g||!m.sequence||m.id.press||m.step!=Step::Offer||!m.Fresh(now,OfferLife))return false;
    if(g.victimHost)return m.hostDecision&&m.hostHold&&stamp.episode&&stamp.generation&&m.hostHold->hold==stamp;
    return !m.hostDecision&&m.decision&&m.decision->families&&m.decision->refusal==Refusal::None;
}
inline bool Confirmed(const Message& m,Id now,Id after){
    return !m.withdrawn&&m.confirmed&&m.confirmed>=after&&now>=m.confirmed&&now-m.confirmed<=OfferLife;
}
struct RetryWindow {
    Id since{},next{};
    unsigned tries{};
    bool Expired(Id now)const{return now<since||now-since>=4000;}
    bool Ready(Id now)const{return !Expired(now)&&now>=next&&tries<16;}
    void Refused(Id now){next=now+250;}
};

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
    // Guest offers use the current controller generations. Only the rescue
    // lifetime on the victim or the signed stage on the copy proves continuity.
    static bool SameGuest(const Grab& a,const Grab& b){
        return a&&b&&!a.victimHost&&!b.victimHost&&a.target==b.target&&a.variant==b.variant;
    }
    static bool Rebuilt(const Grab& a,const Grab& b,Id prior,Id current){
        const auto paired=[](Id token){return (token>>32)&&static_cast<unsigned>(token);};
        return SameGuest(a,b)&&paired(a.token)&&paired(b.token)&&a.token!=b.token&&prior&&prior==current;
    }
    speech::Victim victim{};
    Id deadline{},lastVisible{},grab{};
    unsigned used{};
    float began{-1.f};
    bool gap{};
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
        if(!victim){victim=player;began=clock;}
        return true;
    }
    float Elapsed(float clock)const{return began>=0&&clock>=began?clock-began:0.f;}
    // Report a missed request once, even if the route goes away mid-window.
    void Finish(bool seat,Id now,const char* reason=nullptr){
        if(!deadline||(!reason&&now<=deadline))return;
        speech::Key k{seat?victim.boot:0,seat?0:victim.boot,0,victim.run,victim.encounter,grab};
        k.victimHost=seat;k.stage=++used;deadline=0;
        speech::Skip(k,reason?reason:"request window expired");
    }
    static constexpr float times[]{0.f,3.45f,11.50f,18.40f};
    unsigned Current(float clock)const{
        if(began<0||clock<began)return 0;
        unsigned stage=1;
        while(stage<4&&Elapsed(clock)>=times[stage])++stage;
        return stage;
    }
    bool Advanced(float clock)const{return used<4&&Elapsed(clock)>=times[used];}
    const char* EndWait(speech::Verdict verdict,Id now,Id limit,float clock,StruggleState state,bool rescue)const{
        if(verdict==speech::Verdict::Accepted)return "stock accepted";
        if(verdict==speech::Verdict::Lost)return "request lost";
        if(rescue||state!=StruggleState::Visible)return "struggle ended or unknown";
        if(Advanced(clock))return "stage changed";
        if(now>limit)return verdict==speech::Verdict::Waiting?"no stock verdict":"effort continued";
        return nullptr;
    }
    unsigned Due(float clock,Id now,bool helpReady=true){
        if(began<0&&clock>=0)began=clock;
        if(!Advanced(clock)||(!helpReady&&(used==1||used==3)))return 0;
        if(!deadline)deadline=now+500;
        return now<=deadline?used+1:0;
    }
    bool Consume(unsigned stage){
        if(!deadline||stage!=used+1)return false;
        deadline=0;++used;return true;
    }
    std::array<Id,7> Arguments(unsigned stage,Id speaker)const{
        const Id event=stage==1?speech::Grabbed:stage==3?speech::Desperate:speech::Help;
        return {event,speaker};
    }
};
}
