#pragma once
#include "rendered_stage.hpp"

namespace standalone::infected_visibility {
using rendered_stage::ConcealedModel;
using rendered_stage::Id;
struct Sample {
    ConcealedModel body{};
    Id spawner{},peer{},frame{};
    unsigned occurrence{};
    bool living{},host{},visible{},peerKilled{};
    bool SameActor(const Sample& b)const{
        return body.scope&&body.scope==b.body.scope&&body.id==b.body.id&&body.slot==b.body.slot&&
            body.generation==b.body.generation&&spawner==b.spawner&&occurrence==b.occurrence&&peer==b.peer&&host==b.host;
    }
};
struct Track {
    Sample last{},show{};
    std::uint8_t priorMask{};
    bool havePrior{};
    Id request{},caller{};
    bool Observe(const Sample& s){
        const bool same=last.SameActor(s);
        const bool changed=same?(last.body.model!=s.body.model||last.body.rig!=s.body.rig||
            last.body.mask!=s.body.mask||last.body.views!=s.body.views||last.living!=s.living):!s.body.mask;
        if(!same){priorMask=0;havePrior=false;show={};request=0;}
        if(!s.living||!show.SameActor(s)||!show.body.Matches(s.body)||
           show.body.views!=s.body.views||s.frame<show.frame||s.frame-show.frame>2)show={};
        if(s.body.mask){priorMask=s.body.mask;havePrior=true;show={};}
        last=s;
        return changed;
    }
    void Requested(Id serial){request=serial;show={};}
    void Shown(const Sample& s,Id serial,Id by){
        if(serial==request&&s.living&&s.body.views&&!s.body.mask){show=s;caller=by;}
    }
    std::uint8_t Restore(const Sample& s)const{
        if(!show.SameActor(s)||!show.body.Matches(s.body)||s.frame<show.frame||s.frame-show.frame>2||
           !s.living||s.visible||s.body.mask||s.body.views!=show.body.views)return 0;
        // A stock all-views show authorizes only the currently eligible views.
        // Preserve a narrower mask when this occurrence has already drawn.
        return s.body.views & (havePrior?priorMask:show.body.views);
    }
};
}
