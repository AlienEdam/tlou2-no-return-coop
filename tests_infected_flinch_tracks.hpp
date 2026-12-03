#pragma once
#include "tests_contextual_dodge_motion.hpp"

// Stock animates the runner alone for the middle phase. The player's current
// action remains the swing the game selected before the hit reaction.
namespace infected_flinch_track_tests {
namespace pd=standalone::player_dodge;
namespace ml=standalone::r97_melee;
namespace vr=standalone::victim_roots;
using pd::Action;
using pd::Id;

struct Encounter {
    Id hostEnemy;
    unsigned occurrence;
    const char* opening;
    const char* swing;
    const char* reaction;
    const char* impact;
};
constexpr Encounter shippingYard{57566,4,"player-contextual-dodge-left-downward-left-c","switchblade-dodge-back-attack-1",
                                 "infected-hr-head-front-c","switchblade-dodge-back-attack-1-hit-inf"};
constexpr Encounter overlook{324265,5,"switchblade-dodge-back-attack-1-hit-inf","switchblade-light-attack-2",
                            "infected-hr-right-shoulder-from-right-a","switchblade-light-attack-2-hit-inf"};

struct Playback {
    unsigned requests{};
    bool retainedPlayer{},observedVictim{},playedImpact{},duplicateIgnored{},protectedOtherPlayer{};
};
enum class TrackCase { Independent,NoSequence,NoVictimRead,ChangedPlayer,WrongVictim,OtherFight };

inline Playback Replay(const Encounter& e,bool hostOwner,TrackCase test){
    namespace fixtures=contextual_dodge_motion_tests;
    pd::Mirror mirror;
    pd::Pair pair{};pair.peer=e.hostEnemy+90000;pair.enemy.id=e.hostEnemy;
    pair.attacker.id=71;pair.defender.id=e.hostEnemy;
    const auto now=GetTickCount64();
    const nr_enemy::Link link{103,207,5,3,now,true,hostOwner,true};
    Action player{},infected{},swing{},reaction{};
    const Id reactName=nr_runner::Sid(e.reaction),hitName=nr_runner::Sid(e.impact);
    const bool unassigned=test==TrackCase::NoSequence;
    Playback log;
    fixtures::SignedMoves(link,7,hostOwner,[&](const auto& exchange,const auto&){
        auto selected=fixtures::Opening(0);
        selected.witnessedPair=true;selected.hostId=e.hostEnemy;selected.guestId=pair.peer;
        selected.ordinal=static_cast<std::uint16_t>(e.occurrence);
        const Id names[]{nr_runner::Sid(e.opening),nr_runner::Sid(e.swing),reactName,hitName};
        for(unsigned i=0;i<4;++i){
            selected.name=names[i];
            if(i)selected.phase={names[0],names[i-1],i};
            selected=exchange(selected);
            const auto perform=[&]{
                return mirror.PlayerMelee(7,now+i*25,selected,pair,[&]{return std::optional(player);},[&]{
                    return i==3&&test==TrackCase::OtherFight?pd::Occupancy::OtherFight:pd::Occupancy::Ready;
                },[&](const Action& current){
                    // A two-person stock action reports both actors. For the
                    // single-player swing its selected target is certified,
                    // while the actor query returns only its animated player.
                    if(current!=player||!current.instance)return false;
                    if(current==infected)return true;
                    return current.generation&&(mirror.accepted==current||mirror.endRoot==current);
                },[&](Action previous){
                    ++log.requests;
                    const unsigned next=previous.lineage.Valid()?previous.lineage.step+1:0;
                    Action made{700u+i,selected.name,{501,next,9},31u+i};
                    if(unassigned)made.lineage={};
                    if(i==2){
                        infected=reaction=made;
                        if(test==TrackCase::ChangedPlayer)++player.generation;
                    }else{
                        player=made;
                        if(i==1)swing=made;
                        if(i==3||(!i&&names[0]==nr_runner::Sid("switchblade-dodge-back-attack-1-hit-inf")))infected=made;
                    }
                    return vr::Submission{made,false};
                },[&]{return now+i*25;},nullptr,[&]{
                    if(test==TrackCase::NoVictimRead||infected.name!=selected.name)return Action{};
                    auto observed=infected;
                    if(test==TrackCase::WrongVictim)++observed.generation;
                    return observed;
                });
            };
            const auto outcome=perform();
            if(i==2){
                log.retainedPlayer=mirror.accepted==swing&&swing==player;
                log.observedVictim=std::string_view(pd::Name(outcome))=="copy-infected-flinch-started"&&mirror.lastVictimReaction==reaction;
            }
            if(i==3){
                log.playedImpact=player.name==hitName&&infected==player&&mirror.accepted==player;
                log.protectedOtherPlayer=outcome==pd::Result::Occupied&&player==swing&&infected==reaction;
                const auto before=log.requests;
                log.duplicateIgnored=perform()==pd::Result::Ignore&&log.requests==before;
            }
        }
    });
    return log;
}
template<class Roles> void CheckRoles(Roles roles){
    pd::Pair pair{};pair.attacker.id=11;pair.defender.id=23;
    const Action hit{200,nr_runner::Sid("infected-hr-head-front-c"),{510,2,4},9};
    using Reading=standalone::melee_query::Reading;
    const Reading one{hit.name,0,23,true},both{hit.name,11,23,true};
    auto reused=hit;++reused.generation;
    contextual_dodge_motion_tests::Require(roles(both,pair,hit,{})&&roles(one,pair,hit,hit)&&
        !roles(one,pair,hit,{})&&!roles(one,pair,hit,reused)&&!roles(Reading{hit.name,55,23,true},pair,hit,hit)&&
        !roles(Reading{hit.name,0,24,true},pair,hit,hit)&&!roles(Reading{hit.name,0,23,false},pair,hit,hit)&&
        !roles(Reading{hit.name+1,0,23,true},pair,hit,hit),"the just-accepted victim action proves only the exact defender and allocation");
}
inline void Run(){
    for(const auto* reference:{&shippingYard,&overlook}){
        const bool hostOwner=reference==&shippingYard;
        for(const auto state:{TrackCase::Independent,TrackCase::NoSequence}){
            const auto playback=Replay(*reference,hostOwner,state);
            contextual_dodge_motion_tests::Require(playback.retainedPlayer&&playback.observedVictim&&playback.playedImpact&&
                playback.duplicateIgnored&&playback.requests==4,"split infected flinch retains the real swing for one paired impact");
        }
        for(const auto state:{TrackCase::NoVictimRead,TrackCase::ChangedPlayer,TrackCase::WrongVictim}){
            const auto incomplete=Replay(*reference,hostOwner,state);
            contextual_dodge_motion_tests::Require(!incomplete.observedVictim&&!incomplete.retainedPlayer,
                "missing or changed actor proof cannot certify separate animation tracks");
        }
        const auto busy=Replay(*reference,hostOwner,TrackCase::OtherFight);
        contextual_dodge_motion_tests::Require(busy.observedVictim&&busy.protectedOtherPlayer&&busy.requests==3&&busy.duplicateIgnored,
            "an incoming impact preserves the physical player's new fight");
    }
    std::puts("PASS r111 defender-only infected flinch keeps the witnessed player swing into the paired impact on both observers");
}
}
