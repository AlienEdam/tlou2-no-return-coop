// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_damage.hpp"

namespace standalone::coop_revive_health {
// A missing card is not evidence of travel. Never infer a life from an HP
// pointer alone. The actor handle and live pool links are required every time.
struct Life {
    using Id=std::uint64_t;
    Id first{},episode{},actor{},slot{},body{},primary{},secondary{};
    unsigned generation{};
    Card card{};
    bool Valid()const{
        return first&&episode&&actor&&slot&&body&&primary&&primary!=secondary&&generation&&card.Matches(card,false);
    }
    template<class View> bool Owns(const View& view,Id component)const{
        return Valid()&&view.ProtectsFromHits(view.binding,true)&&view.firstPatientBinding==first&&
            view.localEpisode==episode&&component&&(component==primary||component==secondary);
    }
    bool SameCard(const Card& c)const{
        return (!c.start||c.start==card.start)&&(!c.task||c.task==card.task)&&
            (!c.definition||c.definition==card.definition)&&(!c.node||c.node==card.node)&&(!c.sub||c.sub==card.sub);
    }
    bool SameActor(Id id,Id h,unsigned gen,Id current,Id hp,Id down)const{
        return id==actor&&slot==h&&gen==generation&&current==body&&primary==hp&&secondary==down;
    }
};
enum class PatientWrite { ActorDeath, Set, Debit, Prediction };
template<class View,class Verify>
bool ProtectedWrite(const Life& life,const View& view,std::uint64_t component,PatientWrite op,Verify verify){
    if(!life.Owns(view,component)||!verify(life))return false;
    return op!=PatientWrite::ActorDeath||component==life.primary;
}
}
