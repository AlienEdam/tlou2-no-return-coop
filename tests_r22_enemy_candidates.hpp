#pragma once
#include "src/r22_enemy_candidates.hpp"
#include "tests_r21_enemy_evaluation.hpp"

namespace r22_enemy_candidate_fixture {
namespace c=standalone::r22_enemy_candidates;
namespace eval=standalone::r21_enemy_evaluation;
namespace trace=standalone::runner_trace;
namespace old=r21_enemy_evaluation_fixture;
struct Game {
    alignas(16) std::array<std::uint8_t,0x4a60> params{},otherParams{};
    alignas(16) std::array<std::uint8_t,0x310> list{};
    alignas(16) std::array<std::uint8_t,0x28> moves{};
    std::array<std::uint8_t,3> output{},positions{},context{};
    int groups{},count{};
    unsigned findCalls{},gatherCalls{};std::uint8_t answer{};
    bool gather{},noise{},invalidate{},observingNoise{},staleDuringGather{};
    old::State* actors{};
};
inline Game* fixture{};
inline c::Id Count(c::Outcome o){return c::outcomes[o].load();}
inline std::uintptr_t At(void* pointer){return reinterpret_cast<std::uintptr_t>(pointer);}
inline void __fastcall StockGather(void* params,void* list,void* owner,void* positions,void* context){
    auto& g=*fixture;
    Check(params==(g.observingNoise?g.otherParams.data():g.params.data())&&owner==params&&list==g.list.data()&&
          positions==g.positions.data()&&context==g.context.data()&&GetLastError()==372,
          "the candidate observer forwards all five original gather arguments and entering last error");
    ++g.gatherCalls;
    old::Store(At(list)+0x300,g.groups);old::Store(At(list)+0x304,g.count);
    if(g.staleDuringGather)old::Store(g.actors->partner.address+0x94,g.actors->partner.gen+1);
    SetLastError(728);
}
inline std::uint8_t __fastcall StockFind(void* params,void* out){
    auto& g=*fixture;
    Check(params==g.params.data()&&out==g.output.data()&&GetLastError()==218,"the stock NPC finder receives its exact parameters and output");
    ++g.findCalls;
    if(g.noise){
        g.observingNoise=true;SetLastError(372);
        c::Gather(g.otherParams.data(),g.list.data(),g.otherParams.data(),g.positions.data(),g.context.data());
        Check(GetLastError()==728,"a different finder sharing a fiber retains its gather return state");g.observingNoise=false;
    }
    if(g.gather){
        SetLastError(372);c::Gather(params,g.list.data(),params,g.positions.data(),g.context.data());
        Check(GetLastError()==728,"gather output and native last error survive observation");
        if(g.staleDuringGather)old::Store(g.actors->partner.address+0x94,g.actors->partner.gen);
    }
    if(g.invalidate)old::Store(g.actors->partner.address+0x94,g.actors->partner.gen+1);
    g.output[0]=195;SetLastError(913);return g.answer;
}
inline void __fastcall EvalCallsFinder(void*){
    auto& g=*fixture;g.output[0]=0;SetLastError(218);
    const auto byte=c::Find(g.params.data(),g.output.data());const auto last=GetLastError();
    Check(byte==g.answer&&g.output[0]==195&&last==913,"the production observer preserves the full stock success byte and output writes");
}
inline void WhileBound(old::State& actors){
    auto memory=std::make_unique<Game>();auto& g=*memory;g.actors=&actors;fixture=&g;
    const auto prevEval=eval::originalEvaluate;const auto prevFind=c::originalFind;const auto prevGather=c::originalGather;
    const bool configured=trace::configured.load(),inRoom=trace::inRoom.load();
    const auto runner=trace::subject.load();
    trace::configured=true;trace::inRoom=true;trace::subject=actors.npc.id;
    Check(c::attempts.Prepare(),"candidate fixture prepares an independent fiber scope");
    eval::originalEvaluate=&EvalCallsFinder;c::originalFind=&StockFind;c::originalGather=&StockGather;
    actors.target=actors.partner.Target();
    const auto params=At(g.params.data()),list=params+0x40,set=At(g.moves.data());
    old::Store(list+0x49c0,2u);
    old::Store(list+0x1260,std::uint8_t{1});old::Store(list+0x140,actors.npc.Target());
    old::Store(list+0x1270+0x1260,std::uint8_t{2});old::Store(list+0x1270+0x140,actors.partner.Target());
    old::Store(params+0x4a30,set);const c::Id sixMoveSet=0x2a9f27f4a100f192ULL;
    old::Store(set,sixMoveSet);old::Store(set+0x10,6);
    const auto source=eval::CurrentSubject(actors.npc.address,GetTickCount64());
    const auto roles=c::ReadInputs(g.params.data(),source);
    Check(roles.participants==2&&roles.attacker==c::Runner&&roles.defender==c::P2&&roles.hasSet&&roles.setRead&&
          roles.setId==sixMoveSet&&roles.directMoves==6,"a real physical alias resolves the directed roles and usable stock resource ID");
    auto run=[&]{
        const auto found=g.findCalls,called=g.gatherCalls;
        eval::Evaluate(reinterpret_cast<void*>(actors.npc.address));
        Check(g.findCalls==found+1&&g.gatherCalls==called+unsigned(g.noise)+unsigned(g.gather),"each native call executes exactly once");
    };
    auto before=Count(c::BeforeGather);
    g.noise=true;run();Check(Count(c::BeforeGather)==before+1,"unrelated gather on the same fiber never masks a genuine pre-gather refusal");
    g.noise=false;g.gather=true;g.groups=1;g.count=0;before=Count(c::GatherEmpty);run();
    Check(Count(c::GatherEmpty)==before+1,"a nonempty requested set and actual empty gathered candidates are distinguishable");
    g.groups=65;before=Count(c::GatherUnreadable);run();
    Check(Count(c::GatherUnreadable)==before+1,"a corrupt stock group count stays distinct from a real zero gather");
    g.groups=1;g.count=6;before=Count(c::LaterRejected);run();
    Check(Count(c::LaterRejected)==before+1,"a failed stock return after six gathered candidates remains distinct");
    const auto beforeGather=Count(c::BeforeGather),laterRejected=Count(c::LaterRejected);
    before=Count(c::GatherUnreadable);g.staleDuringGather=true;run();g.staleDuringGather=false;
    Check(Count(c::GatherUnreadable)==before+1&&Count(c::BeforeGather)==beforeGather&&Count(c::LaterRejected)==laterRejected,
          "a matched gather with temporarily stale ownership is recorded without reading its six candidates");
    g.answer=0x9d;before=Count(c::Selected);run();Check(Count(c::Selected)==before+1,"a stock-selected move is counted once");
    bool joint=false;
    for(const auto& row:c::cases)if(row.calls&&row.result.selected&&row.result.inputs==roles&&row.result.groups==1&&row.result.candidates==6)joint=true;
    Check(joint,"participant roles, the selected resource, post-gather count and native outcome stay attached to the same attempt");
    old::Store(list+0x1270+0x140,actors.host.Target());
    Check(c::ReadInputs(g.params.data(),source).defender==c::P1,"a wrong physical defender is observable before candidate selection");
    old::Store(list+0x1270+0x140,actors.other.Target());
    Check(c::ReadInputs(g.params.data(),source).defender==c::Other,"an unrelated body with the physical partner's generation is not P2");
    auto invalid=actors.partner.Target();++invalid.generation;old::Store(list+0x1270+0x140,invalid);
    Check(c::ReadInputs(g.params.data(),source).defender==c::Unresolved,"a recycled participant record cannot appear live");
    old::Store(list+0x1270+0x140,actors.partner.Target());
    old::Store(list+0x49c0,5u);Check(c::ReadInputs(g.params.data(),source).attacker==c::Unreadable,"an out-of-range participant header never walks adjacent storage");
    old::Store(list+0x49c0,2u);
    g.invalidate=true;const auto lost=c::lost.load(),recorded=c::finished.load();run();
    Check(c::lost==lost+1&&c::finished==recorded,"a changed P2 generation inside the finder discards its attribution");
    old::Store(actors.partner.address+0x94,actors.partner.gen);g.invalidate=false;
    const auto entered=c::entered.load();trace::configured=false;run();trace::configured=true;
    standalone::guest_combat::activeHost=false;run();standalone::guest_combat::activeHost=true;
    actors.target=actors.host.Target();run();actors.target=actors.partner.Target();
    Check(c::entered==entered&&!c::attempts.Any(),"ordinary play, guest execution and stock P1-targeted attacks bypass practice capture");
    eval::originalEvaluate=prevEval;c::originalFind=prevFind;c::originalGather=prevGather;c::attempts.Close();
    trace::configured=configured;trace::inRoom=inRoom;trace::subject=runner;fixture=nullptr;
}
}
inline void R22EnemyCandidateTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r22_enemy_candidate_fixture::WhileBound);}
