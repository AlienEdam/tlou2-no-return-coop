#pragma once
#include "../src/coop_revive_damage.hpp"
#include "revive_transport.hpp"

namespace r249_revive_health_tests {
namespace hp=standalone::coop_revive_health;
namespace fixture=r249_revive_transport_tests;
using fixture::Check;
inline void Amounts(){
    hp::Health body{100,100,0,0,1,1};
    Check(!hp::HealthLoss(body,99.f).candidate,"real 100 to 1 remains standing");
    Check(hp::HealthLoss(body,99.01f).candidate,"a sub-one result is fatal in retail's integer death predicate");
    Check(hp::HealthLoss(body,100.f).candidate,"the first full-health one-shot is held before zero");
    body.fraction=.5f;body.armor=12;
    Check(!hp::HealthLoss(body,111.75f).candidate,"retail truncates the first fractional armor excess before transfer");
    Check(hp::HealthLoss(body,112.f).candidate,"fully depleted armor permits owner down");
    body={100,100,0,.75f,2,.5f};
    Check(!hp::HealthLoss(body,99.5f).candidate&&hp::HealthLoss(body,100.f).candidate,"difficulty and fractional HP");
    body={75,150,0,0,2,.5f};
    Check(hp::HealthLoss(body,30.f).points==30.f,"ordinary hit scaling with upgraded maximum HP");
    Check(hp::RestoredHealth(150)==60&&hp::RestoredHealth(99)==40&&hp::RestoredHealth(1)==1,"forty percent for stock and upgraded HP");
    Check(hp::NeedsSecondaryDeath(true,true,0,5)&&!hp::NeedsSecondaryDeath(false,true,0,5)&&
          !hp::NeedsSecondaryDeath(true,true,1,5)&&!hp::NeedsSecondaryDeath(true,false,0,5)&&
          !hp::NeedsSecondaryDeath(true,true,0,0),"a still-positive secondary pool only releases after a confirmed stock kill and depleted main pool");
    Check(!hp::HealthLoss(body,-1.f).candidate&&!hp::HealthLoss(body,std::numeric_limits<float>::quiet_NaN()).candidate,
          "heal and nonfinite input cannot produce a down");
    hp::DamageProtection flags{};
    flags.mode=4;flags.modeApplies=true;Check(flags.IgnoresDamage(),"gameplay invulnerability still owns the hit");
    flags.mode=1;flags.floor=9;Check(!flags.IgnoresDamage()&&flags.HoldsFloor(),"cannot-die floor still applies");
    flags.mode=2;flags.respectModeTwo=true;Check(flags.HoldsFloor(),"stock flagged damage floor");
    flags.force=true;Check(!flags.HoldsFloor()&&!flags.IgnoresDamage(),"real debit force flag can bypass the prediction-only floor");
    flags={};flags.respectHitGrace=flags.immunityActive=true;
    Check(flags.IgnoresDamage(),"dodge grace does not start an incapacitation");
}
template<class Sign> void Disconnect(const Sign& sign,bool host){
    fixture::Pair<Sign> p(sign);p.Ready();
    auto& victim=host?p.host:p.guest;auto& partner=host?p.guest:p.host;
    const auto local=victim.See(p.at).binding;const auto at=victim.Time(p.at);
    Check(hp::ClaimDown(victim.channel,at,local,false)&&!victim.See(p.at).localDown,
          "the observer's fake lethal is floored without downing the local owner");
    Check(hp::ClaimDown(victim.channel,at,local,true)&&victim.See(p.at).localDown,"only the owner's real lethal starts a down");
    Check(hp::ClaimDown(victim.channel,at,local,true),"a second native die notification retains the first episode");
    const auto episode=victim.See(p.at).localEpisode;
    p.Run(300);
    Check(victim.See(p.at).localEpisode==episode&&partner.See(p.at).remoteDown,"the same patient episode reaches the live peer");
    const hp::Card saved{0x1000,0x2000,32,443,7};
    struct Seat {unsigned body,actor,component;};
    const Seat original{1,2,3},replacement{1,2,4};
    const auto down=victim.See(p.at);
    Check(hp::SameInjuredOwner(down,local,original,replacement,saved,saved),"same injured owner can change health component");
    auto different=saved;++different.task;
    Check(!hp::SameInjuredOwner(down,local,original,replacement,saved,different)&&
          !hp::SameInjuredOwner(down,local+1,original,replacement,saved,saved)&&
          hp::SameInjuredOwner(down,local,original,Seat{4,2,5},saved,saved)&&
          !hp::SameInjuredOwner(down,local,original,Seat{1,4,3},saved,saved)&&
          !hp::SameInjuredOwner(down,local,original,Seat{1,2,0},saved,saved),"replacement must belong to the same patient and card");
    auto expired=down;expired.terminal=true;
    Check(!hp::SameInjuredOwner(expired,local,original,replacement,saved,saved),"terminal patient cannot acquire a new component");
    const hp::Card afterFlowEnd{0x1000,0x2000,32,443,0};
    victim.channel.Disconnect(victim.Time(p.at));
    victim.matched=false;victim.room.link={};
    victim.channel.SetCapable(false);
    p.hg=p.gh=false;p.Run(500);
    auto state=victim.See(p.at);
    Check(state.detached&&state.localDown&&!state.terminal&&state.binding==local,"heartbeat teardown retains the physical patient");
    Check(hp::RetainOwner(state,local,saved,afterFlowEnd,true,false),"lost transport start sequence still binds the same native card");
    Check(!hp::ClaimDown(victim.channel,victim.Time(p.at),local,false),"disconnected replica can no longer veto or initiate a death");
    auto replaced=afterFlowEnd;replaced.task++;
    Check(!hp::RetainOwner(state,local,saved,replaced,true,false)&&!hp::RetainOwner(state,local,saved,afterFlowEnd,false,false),
          "replacement native card or actor cannot inherit the dying owner's lease");
    Check(!hp::RetainOwner(state,local+1,saved,afterFlowEnd,true,false)&&!hp::RetainOwner(state,local,saved,afterFlowEnd,true,true),
          "superseded protocol session and a genuine departure revoke it");
    // Allow the outstanding bleed window and the detached owner's terminal retry.
    p.Run(state.bleedRemainingMs+5000);state=victim.See(p.at);
    Check(state.terminal&&hp::RetainOwner(state,local,saved,afterFlowEnd,true,false)&&!partner.See(p.at).terminal,
          "only the disconnected patient reaches stock death on the same native card after the bleed limit");
    Check(!hp::ClaimDown(victim.channel,victim.Time(p.at),local,true),"stock terminal is allowed through the lethal hooks");
    victim.channel.CloseEncounter(7,3);
    Check(!hp::RetainOwner(victim.See(p.at),local,saved,afterFlowEnd,true,false),"objective completion or abort releases the native card");
}
template<class Sign> void Run(const Sign& sign){
    Amounts();Disconnect(sign,true);Disconnect(sign,false);
}
}
