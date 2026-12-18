#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
// Only a full match can authorize a call or spend a stock record. The
// host already knows about an accepted save before its sender signs it.
inline bool CanListen(const Grab& signedGrab,const Grab& bound,bool host,const Grab& accepted,const OwnerChoice& decision){
    if(!bound||bound!=signedGrab)return false;
    // An immediate release can clear the active cast on the acceptance tick.
    return !host||(accepted!=bound&&!(decision.last.grab==bound&&
        (decision.result==Step::Started||decision.result==Step::Released)));
}
// Script thread only. Never evict a used token to make space for a new one.
struct DialogHistory {
    struct Identity {Id token{};bool host{};};
    std::array<Identity,256> seen{};
    unsigned count{},first{};
    Id scope{},last{},deadline{};
    Grab current{};
    HostHold hold{};
    std::array<Id,3> ids{};
    std::array<unsigned,3> generations{};
    unsigned used{},pending{};
    float began{-1.f};
    bool Bind(Id room,const Message& offer,Id now,float clock){
        if(!room||!offer.hostDecision||offer.step!=Step::Offer||!offer.hostHold||
           !offer.Fresh(now,OfferLife)||!offer.id.grab)return false;
        if(room!=scope){*this={};scope=room;}
        const auto& g=offer.id.grab;
        const auto& h=offer.hostHold->hold;
        if(current!=g){
            unsigned index=0;
            while(index<count&&(seen[index].token!=g.token||seen[index].host!=g.victimHost))++index;
            if(index<first||index==seen.size())return false;
            // The host may switch from an owner witness to its own native
            // view and back. The signed episode survives a rebuilt action.
            const bool samePair=current&&current.target==g.target&&current.victimHost==g.victimHost&&
                hold.generation==h.generation;
            const bool fallback=hold.episode==current.token||h.episode==g.token;
            const bool continuing=samePair&&(hold.episode==h.episode||
                (fallback&&now>=last&&now-last<=500));
            if(index<count&&!samePair)return false;
            const bool newToken=index==count;
            if(newToken)seen[count++]={g.token,g.victimHost};
            if(!continuing&&newToken){
                first=index;
                used=pending=0;deadline=0;began=-1.f;ids={};generations={};
            }
            current=g;
        }
        hold=h;last=now;
        if(began<0&&clock>=0)began=clock;
        return true;
    }
    bool Players(const std::array<Id,3>& names,const std::array<unsigned,3>& gens){
        if(!names[0]||!names[1]||names[0]==names[1]||!gens[0]||!gens[1]||!gens[2])return false;
        if(!ids[1]){ids=names;generations=gens;}
        return ids==names&&generations==gens;
    }
    float Elapsed(float clock)const{return began>=0&&clock>=began?clock-began:0.f;}
    unsigned Due(float clock,Id now){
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
}
