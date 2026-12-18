#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
// One history per victim seat, independent of transient hold observations,
// press retries and the diagnostic ring. Only the script thread writes it.
enum class LineResult {Retry,Retired,Consumed};
struct SaveProof {
    Id binding{},local{},remote{};
    bool interrupted{};
    template<class View> void Observe(const View& v){
        if(v.terminal||v.deathVerdict.cause!=decltype(v.deathVerdict.cause){}||v.localDown||v.remoteDown||v.restorePending)
            interrupted=true;
        if(!v.binding)return;
        if(!binding){binding=v.binding;local=v.localEpisode;remote=v.remoteEpisode;}
        if(binding!=v.binding||local!=v.localEpisode||remote!=v.remoteEpisode)interrupted=true;
    }
    template<class View> LineResult Check(const View& v,bool physical,Id released){
        Observe(v);
        if(interrupted)return LineResult::Retired;
        if(!binding||!v.armed||v.detached||(!physical&&v.standingEcho<=released))return LineResult::Retry;
        return LineResult::Consumed;
    }
};
struct DialogHold {
    Grab grab{}; // Latest authorized action identity, including current generations.
    std::array<Id,3> ids{};
    std::array<unsigned,3> generations{};
    Grab identity{}; // Stable through a witnessed stock loop rebuild.
    float began{-1.f};
    unsigned used{};
    Id winner{};
    std::array<Id,5> deadline{};
    SaveProof health{};
    bool Same(const Grab& g,const std::array<Id,3>& names,const std::array<unsigned,3>& gens)const{
        return grab==g&&ids==names&&generations==gens;
    }
    bool Used(unsigned stage)const{return (used&(1u<<stage))!=0;}
    unsigned Due(float clock){
        if(began<0&&clock>=0)began=clock;
        if(!Used(1))return 1;
        if(clock<began||began<0)return 0;
        constexpr float thresholds[]{0.f,3.45f,11.5f,18.4f};
        for(unsigned stage=2;stage<=4;++stage)
            if(!Used(stage)&&clock-began>=thresholds[stage-1])return stage;
        return 0;
    }
    bool Eligible(const Attempt& id,unsigned stage)const{
        return grab&&stage>=1&&stage<=5&&!Used(stage)&&!winner&&
            (stage==5?id.press&&id.grab==grab:!id.press&&id.grab==identity);
    }
    bool Retry(unsigned stage,Id now){
        auto& until=deadline[stage-1];
        if(!until)until=now+500;
        if(now<=until)return true;
        used|=1u<<stage;return false;
    }
    bool Consume(const Attempt& id,unsigned stage){
        if(!Eligible(id,stage))return false;
        used|=1u<<stage;winner=id.press;return true;
    }
    std::array<Id,7> Arguments(unsigned stage)const{
        constexpr Id events[]{0,speech::Grabbed,speech::Help,speech::Desperate,speech::Help,speech::Save};
        return {events[stage],ids[stage==5?0:1],stage==5?ids[1]:0,0,0,0,0};
    }
};
struct DialogHistory {
    std::array<DialogHold,2> current{};
    std::array<Grab,32> seen{};
    unsigned count{};
    DialogHold* Bind(const Grab& g,const std::array<Id,3>& ids,const std::array<unsigned,3>& gens,Id continuous=0){
        if(!g||!ids[0]||!ids[1]||ids[0]==ids[1]||!gens[0]||!gens[1]||!gens[2])return nullptr;
        auto& h=current[g.victimHost];
        Grab identity=g;
        if(continuous)identity.token=continuous;
        if(h.identity==identity){
            if(h.ids!=ids||h.generations!=gens)return nullptr;
            h.grab=g;return &h;
        }
        for(const auto& prior:seen)if(prior==identity)return nullptr;
        seen[count++%seen.size()]=identity;
        h={g,ids,gens,identity};return &h;
    }
};
}
