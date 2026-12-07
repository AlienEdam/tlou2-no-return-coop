#pragma once
#include "guest_enemy_chain.hpp"
#include "runner_contact.hpp"

namespace standalone::victim_roots {
inline bool SameSwingRoles(const Pair& saved,const Pair& current){
    return saved.enemy==current.enemy&&saved.peer==current.peer&&saved.attacker==current.attacker&&
           saved.defender==current.defender&&current.attacker.id==current.enemy.id&&current.defender.id&&
           current.attacker.id!=current.defender.id&&current.attacker.handle.slot&&current.defender.handle.slot&&
           current.attacker.handle.slot!=current.defender.handle.slot&&current.attacker.handle.generation&&
           current.defender.handle.generation&&current.attackerBody&&current.defenderBody&&
           current.attackerBody!=current.defenderBody;
}
inline bool PriorSwingSibling(Id scope,const Pair& current,const Action& live,
                             const RunnerContact& native,const CopiedContact& copied){
    const auto moved=[&](const Pair& old){return old!=current&&SameSwingRoles(old,current);};
    return (native.scope==scope&&moved(native.pair)&&native.SameParent(live)&&
            (native.reaction.instance||native.follow.instance||native.ambiguous))||
           (copied.scope==scope&&moved(copied.pair)&&copied.parent==live&&
            (copied.reaction.instance||copied.follow.instance));
}
// The contact queue owns the deadline. A relocation can repair a binding, never a missing native parent.
inline bool RelocatedSwingContact(const HostRoot& mirror,Id scope,const Pair& current,const Move& contact,
                                  bool host,const ContactPlayback& work){
    if(!scope||mirror.scope!=scope||!mirror.episode||mirror.episode!=contact.episode||mirror.closed||
       mirror.pendingEnd.episode||mirror.pair==current||!SameSwingRoles(mirror.pair,current)||
       !current.enemy||current.peer!=(host?contact.guestId:contact.hostId)||
       current.enemy.id!=(host?contact.hostId:contact.guestId)||current.enemy.spawner!=contact.spawner||
       current.enemy.occurrence!=contact.ordinal||contact.ended||!contact.runnerReaction||
       !r97_melee::ValidVictimPhase(contact)||work.busy)return false;
    // Preserve every attempted or observed sibling on its original binding.
    if(work.scope==scope&&work.move.episode==contact.episode&&work.move.phase.index==contact.phase.index)return false;
    const auto& prior=mirror.signedStage;
    if(prior.ended||!prior.serial||prior.serial>=contact.serial||!r97_melee::SameVictimEpisode(prior,contact)||
       prior.phase.index!=mirror.stage||!mirror.action.instance||!mirror.action.generation||
       mirror.action.name!=prior.name)return false;
    return (mirror.stage<UINT32_MAX&&mirror.stage+1==contact.phase.index&&prior.name==contact.phase.previous)||
           (!mirror.stage&&contact.phase.index==2&&RunnerStrikeFor(prior.name)==contact.phase.previous);
}
inline bool SignedContactStrike(const GuestEnemyChain& chain,Id scope,const Pair& current,
                               const Move& contact,Id now){
    const auto& strike=chain.hostPhase;
    return scope&&chain.scope==scope&&SameSwingRoles(chain.pair,current)&&!chain.skippedContact.episode&&
           GuestEnemyChain::FreshInput(chain.hostPhaseSeen,now)&&FirstRunnerStrike(strike)&&!strike.ended&&
           r97_melee::SameVictimEpisode(strike,contact)&&strike.phase.index+1==contact.phase.index&&
           strike.name==contact.phase.previous&&strike.serial&&strike.serial<contact.serial;
}
inline bool RefreshSwingContact(HostRoot& mirror,GuestEnemyChain* chain,Id scope,const Pair& current,
                                const Move& contact,bool host,const ContactPlayback& work,const Action& expected,
                                const Action& live,const Move* verifiedStrike,Id now){
    if(!RelocatedSwingContact(mirror,scope,current,contact,host,work)||mirror.action!=expected)return false;
    if(!live.instance||!live.generation)return false;
    if(live!=expected&&(!chain||!verifiedStrike||!SignedContactStrike(*chain,scope,current,contact,now)||
       chain->hostPhase!=*verifiedStrike||live.name!=verifiedStrike->name||!NextRunnerStrike(expected,live)))return false;
    if(chain&&chain->scope){
        if(chain->scope!=scope||chain->remote.empty()||!r97_melee::SameVictimEpisode(chain->remote.front(),contact)||
           !SameSwingRoles(chain->pair,current)||chain->skippedContact.episode)return false;
        const auto old=chain->pair;
        chain->pair=current;
        if(live!=expected&&!chain->AgreeWithPlayingSwing(scope,current,*verifiedStrike,expected,live,
            [](const Move&,const Action&){})){
            chain->pair=old;return false;
        }
    }
    mirror.pair=current;
    if(live!=expected)chain->UpdateMirror(scope,mirror);
    return true;
}
}
