// SPDX-License-Identifier: GPL-3.0-only
// Engine reads for a registered bite. Include the production source commit,
// release and signed channels in the same VM that runs the protected retry.
using namespace standalone::bystander;
namespace clips=bystander::clips;
namespace terminal_tracks=standalone::terminal_tracks;
using Action=standalone::victim_roots::Action;
struct Pair {Actor attacker{},defender{};Id attackerBody{},defenderBody{};};
Id ownerBodies[2]{},traceOwnerPublished{};
#include "source.inl"
namespace pd {
auto StageController(Actor a,Id body){return tracks::Current(a,body,body==10);}
}
auto SampleDisplayed(const clips::Script&,const Stage&,Pair,Action,Action,Id,PlacedPhases& shown,unsigned* mask){
    *mask=3;return shown.phase;
}
bool RunnerEscape(const Stage&){return false;}
void MeasureTerminal(auto...){}
int Traced(Pair){return 0;}
namespace evidence {
struct Journal {
    std::optional<MeasuredTerminal> OwnerMeasurement(auto...){return {};}
    void Writer(auto...){}
} journal;
}
namespace enemies {
struct Channel {nr_enemy::Link Raw(){return room.link;}} channel;
}
nr_enemy::Link traceKillLink{};
void (*traceKillStage)(const nr_enemy::Link&,Id,const Frame&,bool){};
void (*watchRunnerFinish)(void*,const nr_enemy::Link&,Id,Id,const Frame&,bool){};
#include "ordinary_release.inl"

void PublishOrdinary(Id now){
    if(coop_revive_target::frame.mask)return;
    const auto& link=room.link;
    const Id scope=1,body=10,infected=20,sampledAt=now;
    const Pair actors{player,npc,body,infected};
    const Action move=*tracks::Current(player,body,true),referenceEnemy=*tracks::Current(npc,infected,false);
    const bool change=!source.last.sequence,promoted=false;
    const Id start=change?now:source.start,playerClip=111,authoredOther=222;
    MoveReference reference{};
    auto f=source.last;
    f.sequence=++sourceSequence;
    auto& stage=f.move;
    if(change){
        stage.target={7,link.host?31u:45u,link.host?45u:31u,3};
        stage.action=stage.stage=stage.ticket.allocation=f.sequence;
        stage.ticket.generation={move.generation,referenceEnemy.generation};
        stage.move=move.name;stage.enemyMove=referenceEnemy.name;
        stage.clips={playerClip,authoredOther};stage.seconds={duration,duration};stage.solved=true;
    }
    PlacedPhases lastPlaced{};
    lastPlaced.clip=stage.clips;lastPlaced.phase={.2f,.3f};
    f.referencePhases=lastPlaced.phase;
#include "publish.inl"
}
