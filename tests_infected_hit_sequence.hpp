#pragma once
#include "tests_r65_player_melee.hpp"

namespace infected_hit_sequence_tests {
namespace pd=standalone::player_dodge;
namespace ml=standalone::r97_melee;
namespace vr=standalone::victim_roots;
using pd::Action;
using pd::Id;
using pd::Move;
using pd::Result;

// Each element is a stock selection on the attacker's own PC. The flinch and
// its associated knife impact can be selected in the very same game tick.
struct Stage {const char* name;unsigned ms;};
constexpr Stage hostKnife[]{
    {"switchblade-light-attack-1",0},{"infected-hr-rt-ft-chest-front-horizontal-a",266},
    {"switchblade-light-attack-1-hit-inf",266},{"switchblade-light-attack-2",609},
    {"switchblade-light-attack-2-hit-inf",922},{"switchblade-light-attack-3",1250},
    {"infected-hr-left-horizontal-d",1516},{"switchblade-light-attack-3-hit-inf",1516},
    {"switchblade-left-neck-slice-finisher",1859},{"switchblade-left-neck-slice-finisher-sync",2328}
};
constexpr Stage guestKnife[]{
    {"switchblade-light-attack-1",0},{"infected-hr-chest-front-downward-b",282},
    {"switchblade-light-attack-1-hit-inf",282},{"switchblade-light-attack-2",625},
    {"infected-hr-head-right-a",922},{"switchblade-light-attack-2-hit-inf",922},
    {"switchblade-light-attack-3",1266},{"infected-hr-rt-ft-chest-front-horizontal-a",1547},
    {"switchblade-light-attack-3-hit-inf",1547},{"switchblade-light-attack-4",1875}
};
struct Copy {
    pd::Mirror mirror;pd::Pair pair{};Action live{};
    bool readable=true,exact=true,victimPlaying=false,unassigned=false;
    pd::Occupancy occupancy=pd::Occupancy::Ready;
    unsigned calls{},victimReads{};
    Action victimOverride{};
    Id now=1000;
    const char* reason{};
    Result Apply(const Move& m){
        return mirror.PlayerMelee(7,now,m,pair,[&]{return readable?std::optional(live):std::nullopt;},
            [&]{return occupancy;},[&](const Action&){return exact;},
            [&](Action prior){
                ++calls;
                vr::Lineage next{700+calls,0,11};
                if(prior.instance&&prior.lineage.Valid()){next=prior.lineage;++next.step;}
                if(unassigned)next={};
                live={100+calls,m.name,next,91+calls};
                return vr::Submission{live,false};
            },[&]{return now;},nullptr,[&]{
                ++victimReads;
                if(!victimPlaying)return Action{};
                if(victimOverride.instance)return victimOverride;
                auto next=live.lineage;++next.step;
                return Action{900+m.phase.index,m.name,next,23};
            },&reason);
    }
};
inline Move Message(Id id,std::uint16_t occurrence,Id episode,std::span<const Stage> rows,unsigned index){
    Move m{};m.episode=episode;m.spawner=8410816843716098218ULL;m.hostId=m.guestId=id;
    m.ordinal=occurrence;m.witnessedPair=true;m.serial=m.episode+index;m.name=nr_runner::Sid(rows[index].name);
    if(index)m.phase={nr_runner::Sid(rows[0].name),nr_runner::Sid(rows[index-1].name),index};
    return m;
}
inline void Sequence(Id enemy,std::uint16_t occurrence,Id episode,std::span<const Stage> rows){
    Copy copy;
    for(unsigned i=0;i<rows.size();++i){
        const auto m=Message(enemy,occurrence,episode,rows,i);
        copy.now=1000+rows[i].ms;
        if(i==2){
            copy.readable=false;
            Check(copy.Apply(m)==Result::Wait,"temporarily unreadable stock action retains the pending hit");
            const auto before=copy.live;const auto calls=copy.calls;
            copy.now+=501;
            auto other=m;++other.guestId;
            auto future=m;++future.phase.index;
            auto changed=copy.pair;++changed.defender.handle.generation;
            Check(!copy.mirror.ExpireWitnessedPhase(8,m,copy.pair)&&!copy.mirror.ExpireWitnessedPhase(7,other,copy.pair)&&
                  !copy.mirror.ExpireWitnessedPhase(7,future,copy.pair)&&!copy.mirror.ExpireWitnessedPhase(7,m,changed),
                  "expiry cannot bridge a missing message, another room, enemy or generation");
            Check(copy.mirror.ExpireWitnessedPhase(7,m,copy.pair)&&!copy.mirror.ExpireWitnessedPhase(7,m,copy.pair)&&
                  copy.calls==calls&&copy.live==before,"one expired hit advances only its signed receipt");
            copy.readable=true;
        }else{
            // The next still-fresh selected stage is serviced on the same observer
            // tick that retires the expired sibling, without resetting its deadline.
            if(i==3)copy.now=1000+rows[2].ms+501;
            const bool onVictim=ml::RecordedInfectedReaction(m.name);
            copy.victimPlaying=onVictim;
            const auto before=copy.live;const auto calls=copy.calls;
            const auto result=copy.Apply(m);
            if(onVictim){
                Check(result==Result::VictimReacting&&copy.live==before&&copy.calls==calls,
                      "bound victim already playing the exact reaction preserves the attacker and causes no second hit");
            }else Check(result==(i?Result::Advanced:Result::Started),"fresh owner stage plays after the earlier expiry");
        }
        const auto n=copy.calls;
        Check(copy.Apply(m)==Result::Ignore&&copy.calls==n,"duplicate cannot restart this stage");
    }
    auto end=Message(enemy,occurrence,episode,rows,static_cast<unsigned>(rows.size()-1));
    end.ended=true;end.playedMs=rows.back().ms+200;
    Check(copy.mirror.End(7,end,copy.pair)&&copy.Apply(Message(enemy,occurrence,episode,rows,1))==Result::Ignore,
          "ended episode cannot re-open an old hit");
    Check(copy.live.name==end.name,"final action reaches the observing game on the original target");
}
inline void Run(){
    Sequence(8419388689906294947ULL,4,46,hostKnife);
    Sequence(8419395286976064213ULL,2,55,guestKnife);
    Copy copy;auto open=Message(8419388689906294947ULL,4,46,hostKnife,0);
    const auto flinch=Message(open.hostId,4,46,hostKnife,1);
    copy.unassigned=true;
    Check(copy.Apply(open)==Result::Started,"unassigned stock opening accepted");
    ++copy.live.generation;
    Check(copy.Apply(flinch)==Result::Wait&&copy.calls==1,"reused unassigned allocation cannot seed a fresh action");
    --copy.live.generation;copy.exact=false;
    Check(copy.Apply(flinch)==Result::Wait&&copy.calls==1,"another target cannot supply the early flinch");
    copy.exact=true;copy.victimPlaying=true;copy.occupancy=pd::Occupancy::OtherFight;
    const auto probesBeforeFight=copy.victimReads;
    Check(copy.Apply(flinch)==Result::Occupied&&copy.victimReads==probesBeforeFight&&copy.calls==1,"physical player's own fight wins");
    Copy fresh;fresh.unassigned=true;
    Check(fresh.Apply(open)==Result::Started&&fresh.Apply(flinch)==Result::FreshPhase&&fresh.calls==2,
          "an exact copied opener without a sequence can request the stock flinch");
    Copy late;late.occupancy=pd::Occupancy::Unknown;
    Check(late.Apply(open)==Result::Wait&&late.mirror.ExpireWitnessedPhase(7,open,late.pair)&&!late.calls,
          "an authenticated opener that never played may retire without creating an action");
    late.occupancy=pd::Occupancy::Ready;
    Check(late.Apply(flinch)==Result::FreshPhase,"a fresh flinch can follow an expired opener");
    Copy repeated;
    const auto first=Message(8419395286976064213ULL,2,66,guestKnife,0);
    auto head=Message(first.hostId,2,66,guestKnife,1);head.name=nr_runner::Sid("infected-hr-head-front-c");
    Check(repeated.Apply(first)==Result::Started,"copy has a bound local knife opening");
    repeated.victimPlaying=true;
    auto step=repeated.live.lineage;++step.step;
    repeated.victimOverride={890,head.name,step,12};
    Check(repeated.Apply(head)==Result::VictimReacting,"first named head flinch is confirmed on the infected");
    auto second=head;++second.phase.index;second.phase.previous=head.name;
    Check(repeated.Apply(second)==Result::Wait&&repeated.calls==1,"one native head flinch cannot satisfy a second signed contact");
    ++repeated.victimOverride.lineage.step;
    Check(repeated.Apply(second)==Result::VictimReacting&&repeated.calls==1,"a newly playing native reaction on the same target may confirm the second contact");
    auto third=second;++third.phase.index;
    ++repeated.victimOverride.lineage.id;
    repeated.exact=false;
    Check(repeated.Apply(third)==Result::Wait&&repeated.calls==1,"an unrelated native sequence cannot confirm an identically named flinch");
    std::cout<<"PASS r109 infected flinches and switchblade finisher after expired phases on both observers\n";
}
}
