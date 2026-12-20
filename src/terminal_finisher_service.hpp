#pragma once
#include "lethal_contacts.hpp"

namespace standalone::terminal_finisher {
template<class Actors> Physical ClassifyPhysical(const Actors& a){
    const auto& victim=a[0];const auto& local=a[1];const auto& partner=a[2];
    const auto namesActor=[](const auto& r,auto h){return r.action.instance&&
        std::any_of(r.roles.begin(),r.roles.end(),[&](auto role){return role==h;});};
    const auto ordered=[](const auto& r,auto attacker,auto defender){
        return r.action.instance&&r.roles[0]==attacker&&r.roles[1]==defender;
    };
    if(ordered(local,local.actor.handle,victim.actor.handle)||ordered(victim,local.actor.handle,victim.actor.handle))
        return Physical::Role;
    if(ordered(victim,victim.actor.handle,local.actor.handle)||ordered(local,victim.actor.handle,local.actor.handle))
        return Physical::Target;
    if(namesActor(victim,local.actor.handle)||namesActor(local,victim.actor.handle)||namesActor(local,partner.actor.handle)||
       namesActor(partner,local.actor.handle)||(local.action.instance&&
       (local.action.instance==victim.action.instance||local.action.instance==partner.action.instance)))return Physical::Role;
    if(namesActor(local,local.actor.handle))return Physical::Role;
    if(local.action.instance&&!local.roles[0].slot&&!local.roles[1].slot)return Physical::Unavailable;
    return Physical::Released;
}
using P=hits::ShotPrecondition;

inline Note PredicateNote(P why){
    if(why==P::ClaimIssued)return Note::Claimed;
    if(why==P::ClaimSerial||why==P::ReportedShot)return Note::Serial;
    if(why==P::ClaimAmbiguous)return Note::Ambiguous;
    return Note::Binding;
}
// The roster owns the lifetime. A failed pre-entry check can only retry this proof.
// The admitted finisher must never degrade into the measured (possibly sublethal) subtraction.
template<class Continuous,class Roles,class Dispatch>
bool Service(unsigned slot,const Claim& c,Binding live,float hp,Continuous continuous,Roles roles,Dispatch dispatch,std::uint64_t now){
    if(!c.event.serial||c.retired)return false;
    const auto refuse=[&](P why){
        journal.Predicate(c.life,c.current,live,PredicateNote(why),hits::ShotPreconditionNames[static_cast<unsigned>(why)],now,static_cast<unsigned>(why));
        return false;
    };
    if(live.stamp.generation&&live.stamp.generation!=c.life.generation){
        journal.Retire(slot,c,now);return refuse(P::Generation);
    }
    if(!live.stamp||live.stamp.book!=c.life.book||!live.body)return refuse(P::TargetBinding);
    if(c.current.stamp&&c.current!=live&&!continuous(c.current.stamp))return refuse(P::ClaimBinding);
    if(hp==0){journal.Record(c.life,Note::PriorEntry,now,nullptr,true);return false;}
    if(!(hp>0)||!std::isfinite(hp))return refuse(P::PositiveHp);
    journal.Record(c.life,Note::CreditedAlive,now,nullptr,true);
    if(c.event.health.Valid()&&hp>c.event.health.before)journal.Record(c.life,Note::HpAbove,now,nullptr,true);
    const lethal_contacts::Key key{c.life.scope,c.life.target,live.stamp};
    const auto prepare=lethal_contacts::BindFinisher(slot,key,live.body,c.event,continuous);
    if(prepare!=P::None)return refuse(prepare);
    if(c.current!=live)journal.Bind(slot,c,live);
    Physical atEntry=Physical::Unavailable;
    const auto safe=[&]{
        const auto p=atEntry=roles();
        if(p==Physical::Target){journal.Record(c.life,Note::VictimHit,now,&c.event,true);return true;}
        if(p==Physical::Released||p==Physical::Captive)return true;
        const auto n=p==Physical::Role?Note::RoleHold:Note::Unavailable;
        journal.Predicate(c.life,c.current,live,n,p==Physical::Role?"P1 physical role is active":"physical controller identity unavailable",now);
        return false;
    };
    if(!safe())return false;
    P why{};bool zero=false;
    const bool entered=dispatch(key,safe,why,zero);
    if(!entered)return refuse(why==P::None?P::TargetBinding:why);
    journal.Record(c.life,Note::Entry,now,nullptr,true);
    if(atEntry==Physical::Target)journal.Record(c.life,Note::VictimEntry,now,&c.event,true);
    if(zero)journal.Record(c.life,Note::Zero,now,nullptr,true);
    return true;
}
}
