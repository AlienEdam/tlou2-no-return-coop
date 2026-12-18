#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
// Script thread only. Each speaker has a separate clock and stage history.
struct DialogHistory {
    Id scope{},deadline{};
    std::array<Id,3> ids{};
    std::array<unsigned,3> generations{};
    unsigned used{},pending{};
    float began{-1.f};
    void Begin(Id room,float clock){
        *this={};scope=room;began=clock;
    }
    void Stop(){used=30;}
    bool Players(const std::array<Id,3>& names,const std::array<unsigned,3>& gens){
        if(!names[0]||!names[1]||names[0]==names[1]||!gens[0]||!gens[1]||!gens[2])return false;
        if(!ids[1]){ids=names;generations=gens;}
        return ids==names&&generations==gens;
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
    std::array<Id,7> Arguments(unsigned stage)const{
        const Id event=stage==1?speech::Grabbed:stage==3?speech::Desperate:speech::Help;
        return {event,ids[1]};
    }
};

// The stock identity comes from ObserveGrab, before the guest replaces
// its outgoing token with the two controller generations. A rebuilt loop
// in the same owner episode is still the original struggle.
struct PhysicalDialog {
    DialogHistory lines{};
    Id move{},episode{},lifetimeToken{},stop{};
    unsigned generation{};
    bool active{};
    void End(){
        if(active)lines.Stop();
        active=false;
    }
    bool Observe(Id room,Id name,unsigned gen,Id ownerEpisode,Id lifetimeId,Id stopped,bool accepted,float clock){
        if(lines.scope!=room){*this={};lines.scope=room;}
        const bool newStop=stopped>stop;
        stop=(std::max)(stop,stopped);
        if(!name||!gen){
            End();
            return false;
        }
        const bool sameAction=move==name&&generation==gen;
        const bool sameEpisode=episode&&ownerEpisode==episode;
        const bool sameLoop=lifetimeId&&lifetimeId==lifetimeToken;
        if(!sameAction&&!sameEpisode&&!sameLoop){
            lines.Begin(room,clock);
            episode=0;
        }
        active=true;move=name;generation=gen;lifetimeToken=lifetimeId;
        if(ownerEpisode)episode=ownerEpisode;
        if(newStop||accepted)lines.Stop();
        return lines.used!=30;
    }
};

struct PartnerDialog {
    DialogHistory lines{};
    Id episode{},stop{};
    Grab current{};
    bool Bind(Id room,const Message& offer,Id now,float clock,bool accepted,Id stopped){
        if(!room||!offer.hostDecision||offer.step!=Step::Offer||!offer.hostHold||
           !offer.Fresh(now,OfferLife)||!offer.id.grab)return false;
        if(lines.scope!=room){*this={};lines.scope=room;}
        const auto& g=offer.id.grab;
        const auto e=offer.hostHold->hold.episode;
        const bool hasEpisode=e&&e!=g.token;
        if(hasEpisode&&e<episode)return false;
        const bool fresh=!current||stopped>stop||(hasEpisode&&episode&&e>episode)||(!episode&&current.target!=g.target);
        if(fresh)lines.Begin(room,clock);
        current=g;stop=stopped;
        if(hasEpisode)episode=e;
        if(accepted)lines.Stop();
        return lines.used!=30;
    }
};
}
