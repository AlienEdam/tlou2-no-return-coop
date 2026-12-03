#pragma once
#include "src/r23_enemy_clip_checks.hpp"
#include "tests_r21_enemy_evaluation.hpp"
#include <future>

namespace r23_enemy_clip_fixture {
namespace c=standalone::r23_enemy_clip_checks;
namespace s=standalone::r23_enemy_search_scope;
namespace old=r21_enemy_evaluation_fixture;
namespace prior=standalone::r22_enemy_candidates;
namespace trace=standalone::runner_trace;
enum class Scenario {NoQuery,AttackerMissing,DefenderMissing,Geometry,Pass,WrongActor,Transient,Nested,Lost};
struct Fixture {
    alignas(16) std::array<std::uint8_t,0x4a60> params{},other{};
    alignas(16) std::array<std::uint8_t,0x90> move{};
    alignas(16) std::array<std::uint8_t,0x210> common{};
    std::array<std::uint8_t,0x28> attackerRole{},defenderRole{},set{};
    std::array<unsigned,5> args{};
    old::State* actors{};
    Scenario scenario{};
    bool nested{};
    unsigned stockCalls{},stockClips{};
};
inline Fixture* fixture{};
inline constexpr c::Id AttackClip=0x461,DefendClip=0x872,Move=0x113,Set=0x93a7aa3589e95703ULL;
inline std::uintptr_t At(const void* p){return reinterpret_cast<std::uintptr_t>(p);}
inline c::Byte Invoke(const void* params,bool worker){
    auto& g=*fixture;
    auto candidate=worker?&c::Can<true>:&c::Can<false>;
    return candidate(g.move.data(),&g.args[0],0x61,params,g.common.data(),&g.args[2],&g.args[3],&g.args[4],0x84,713,0x92);
}
inline c::Byte __fastcall StockClip(void* body,c::Id sid,const void* move,c::Byte flag){
    auto& g=*fixture;++g.stockClips;
    const auto expected=flag?g.actors->npc.address:g.scenario==Scenario::WrongActor?g.actors->host.address:g.actors->partner.address;
    Check(At(body)==expected&&sid==(flag?AttackClip:DefendClip)&&move==g.move.data()&&GetLastError()==697,
          "both stock has-clip sites receive the exact actor, clip, move, role and last error");
    if(!flag&&g.scenario==Scenario::Transient)old::Store(g.actors->partner.address+0x94,g.actors->partner.gen+1);
    SetLastError(1389);
    return (flag&&g.scenario==Scenario::AttackerMissing)||(!flag&&g.scenario==Scenario::DefenderMissing)?0:0xbe;
}
inline c::Byte __fastcall StockCan(const void* move,void* custom,c::Byte option,const void* params,const void* common,
                                  void* permutations,unsigned* selected,void* refs,c::Byte flag,unsigned ordinal,c::Byte job){
    auto& g=*fixture;++g.stockCalls;
    Check(move==g.move.data()&&custom==&g.args[0]&&option==0x61&&(params==g.params.data()||params==g.other.data())&&
          common==g.common.data()&&permutations==&g.args[2]&&selected==&g.args[3]&&refs==&g.args[4]&&flag==0x84&&
          ordinal==713&&job==0x92&&GetLastError()==751,"both production search paths forward the eleven native rater arguments");
    *selected=961;
    bool pass=g.scenario==Scenario::Pass||g.scenario==Scenario::Lost;
    if(g.scenario==Scenario::Nested&&!g.nested){
        g.nested=true;SetLastError(751);Invoke(g.other.data(),true);g.nested=false;
    }else if(g.scenario!=Scenario::NoQuery){
        SetLastError(697);
        auto tested=c::Clip<true>(reinterpret_cast<void*>(g.actors->npc.address),AttackClip,move,1);
        Check(tested==(g.scenario==Scenario::AttackerMissing?0:0xbe)&&GetLastError()==1389,"stock attacker result byte survives");
        if(tested){
            const auto actor=g.scenario==Scenario::WrongActor?g.actors->host.address:g.actors->partner.address;
            SetLastError(697);tested=c::Clip<false>(reinterpret_cast<void*>(actor),DefendClip,move,0);
            Check(tested==(g.scenario==Scenario::DefenderMissing?0:0xbe)&&GetLastError()==1389,"stock defender result byte survives");
            if(g.scenario==Scenario::Transient)old::Store(g.actors->partner.address+0x94,g.actors->partner.gen);
        }
    }
    if(g.scenario==Scenario::Lost)old::Store(g.actors->partner.address+0x94,g.actors->partner.gen+1);
    SetLastError(961);return pass?0xb7:0;
}
inline c::Byte __fastcall StockFind(void* params,void*){
    auto& g=*fixture;
    const auto candidate=[&](Scenario step,bool worker,c::Outcome expected){
        g.scenario=step;g.args[3]=0;g.args[2]=step==Scenario::NoQuery?0:3;
        old::Store(At(g.common.data())+0x1e8,step==Scenario::NoQuery?std::uintptr_t{}:At(g.params.data())+0x12b0);
        old::Store(At(g.common.data())+0x200,step==Scenario::WrongActor?g.actors->host.address:g.actors->partner.address);
        const auto before=c::outcomes[expected].load();
        const auto execute=[&]{
            SetLastError(751);const auto out=Invoke(params,worker);const auto error=GetLastError();
            Check(error==961&&g.args[3]==961&&out==(step==Scenario::Pass?0xb7:0),"a real evaluation preserves the rater output, byte and error state");
        };
        if(worker)std::async(std::launch::async,execute).get();else execute();
        Check(c::outcomes[expected]==before+1,"each qualified candidate records its matching stock result on the actual worker or caller");
    };
    candidate(Scenario::NoQuery,false,c::NoQuery);
    candidate(Scenario::AttackerMissing,false,c::AttackerMiss);
    candidate(Scenario::DefenderMissing,true,c::DefenderMiss);
    candidate(Scenario::Geometry,true,c::AfterChecks);
    candidate(Scenario::Pass,false,c::Accepted);
    candidate(Scenario::WrongActor,false,c::Unattributed);
    candidate(Scenario::Transient,true,c::Unattributed);
    candidate(Scenario::Nested,false,c::NoQuery);
    g.scenario=Scenario::Lost;
    const auto lost=c::bindingLost.load(),accepted=c::outcomes[c::Accepted].load();
    SetLastError(751);Check(Invoke(params,false)==0xb7&&GetLastError()==961,"retiring P2 preserves the stock candidate result");
    old::Store(g.actors->partner.address+0x94,g.actors->partner.gen);
    Check(c::bindingLost==lost+1&&c::outcomes[c::Accepted]==accepted,"a recycled participant cannot acquire an attributed clip verdict");
    return 1;
}
inline void __fastcall EvalFind(void*){
    auto& g=*fixture;Check(prior::Find(g.params.data(),nullptr)==1,"the original NPC finder still selects its move");
}
inline void RunBound(old::State& actors){
    auto storage=std::make_unique<Fixture>();auto& g=*storage;fixture=&g;g.actors=&actors;
    const auto p=At(g.params.data()),list=p+0x40;
    old::Store(list+0x49c0,2u);old::Store(list+0x1260,c::Byte{1});old::Store(list+0x140,actors.npc.Target());
    old::Store(list+0x1270+0x1260,c::Byte{2});old::Store(list+0x1270+0x140,actors.partner.Target());
    old::Store(p+0x4a30,At(g.set.data()));old::Store(At(g.set.data()),Set);old::Store(At(g.set.data())+0x10,6);
    old::Store(At(g.move.data()),Move);old::Store(At(g.move.data())+0x68,At(g.attackerRole.data()));
    old::Store(At(g.move.data())+0x70,At(g.defenderRole.data()));
    old::Store(At(g.attackerRole.data())+0x20,AttackClip);old::Store(At(g.defenderRole.data())+0x20,DefendClip);
    old::Store(At(g.common.data())+0x1e0,list);old::Store(At(g.common.data())+0x1f8,actors.npc.address);
    const auto oldCan=c::nativeCan;const auto oldClip=c::nativeClip;const auto oldFind=prior::originalFind;
    const auto oldEval=old::e::originalEvaluate;
    const bool enabled=trace::configured.load(),room=trace::inRoom.load();const auto runner=trace::subject.load();
    const auto previousCounter=s::searches.considered.exchange(0);
    const bool beforeEnabled=s::searches.enabled.exchange(true);
    Check(c::frames.Prepare()&&prior::attempts.Prepare(),"test allocates both real fiber-local observer slots");
    c::nativeCan=&StockCan;c::nativeClip=&StockClip;prior::originalFind=&StockFind;old::e::originalEvaluate=&EvalFind;
    trace::configured=true;trace::inRoom=true;trace::subject=actors.npc.id;actors.target=actors.partner.Target();
    old::e::Evaluate(reinterpret_cast<void*>(actors.npc.address));
    Check(g.stockCalls==10&&!s::searches.Any()&&!c::frames.Any(),"nested, joined worker and retired searches leave no live diagnostic subject");
    bool restored=false,early=false,wrong=false;
    for(const auto& row:c::buckets){
        const auto& e=row.evidence;
        if(row.count&&e.set==Set&&e.move==Move&&e.authoredReadable&&e.authoredAttacker==AttackClip&&e.authoredDefender==DefendClip&&
           e.attacker.passed&&e.defender.passed&&e.accepted&&e.common.permutations==c::Presence::Present&&
           e.common.attacker==prior::Runner&&e.common.defender==prior::P2&&e.common.attackerRow==c::Presence::Present&&
           e.common.defenderRow==c::Presence::Present)restored=true;
        if(row.count&&e.End()==c::NoQuery&&e.common.permutations==c::Presence::Empty&&e.common.defenderRow==c::Presence::Empty)early=true;
        if(row.count&&e.End()==c::Unattributed&&e.common.defender==prior::P1)wrong=true;
    }
    Check(restored,"authored clip names, both role results and the accepted stock move belong to the same candidate");
    const auto missing=c::ReadCommon(nullptr,nullptr,{});
    Check(early&&wrong&&missing.permutations==c::Presence::Unreadable&&missing.defender==prior::Unreadable,
          "empty permutations, absent role rows, a wrong physical P1 defender and unreadable data remain distinct");
    g.scenario=Scenario::Pass;const auto counted=c::outcomes[c::Accepted].load();
    SetLastError(751);Check(Invoke(g.params.data(),true)==0xb7&&c::outcomes[c::Accepted]==counted,"an unclaimed worker remains ordinary native code");
    s::Searches collision;collision.enabled=true;
    const auto subject=old::e::CurrentSubject(actors.npc.address,GetTickCount64());
    const auto ticket=collision.Begin(g.params.data(),subject,Set);
    const auto overlapping=collision.Begin(g.params.data(),subject,Set);
    const auto independent=collision.Begin(g.other.data(),subject,Set);
    Check(ticket&&overlapping&&!collision.Read(g.params.data())&&collision.Read(g.other.data()).serial==independent.serial,
          "two owners of one input cannot borrow it, while a distinct simultaneous input remains observable");
    collision.End(ticket);Check(!collision.Read(g.params.data()),"ending the first owner does not reactivate a nested address");
    collision.End(overlapping);collision.End(independent);
    collision.considered=8;const auto unsampled=collision.Begin(g.params.data(),subject,Set);
    collision.considered=15;const auto sampled=collision.Begin(g.params.data(),subject,Set);
    Check(!collision.Read(g.params.data()),"a sampled nested call cannot borrow an earlier unsampled search address");
    collision.End(sampled);Check(!collision.Read(g.params.data()),"the original unsampled address remains silent after the later caller exits");
    collision.End(unsampled);Check(!collision.Any()&&s::Searches::Sample(8)&&!s::Searches::Sample(9)&&s::Searches::Sample(16),"search sampling has deterministic bounds");
    s::Searches full;full.enabled=true;std::array<unsigned,9> keys{};std::array<s::Ticket,9> active{};
    for(unsigned i=0;i<keys.size();++i)active[i]=full.Begin(&keys[i],subject,Set);
    Check(!full.Read(&keys[1])&&full.capacity==1,"an untracked ninth concurrent address suppresses all attribution");
    full.End(active[0]);const auto secondOverflow=full.Begin(&keys[8],subject,Set);full.End(active[8]);
    Check(!full.Read(&keys[1]),"a descended overflow address cannot enter a newly free tracked slot until its last caller exits");
    full.End(secondOverflow);Check(full.Read(&keys[1]).serial==active[1].serial,"independent recorded addresses resume after overflow unwinds");
    for(unsigned i=1;i<8;++i)full.End(active[i]);
    c::frames.Close();prior::attempts.Close();c::nativeCan=oldCan;c::nativeClip=oldClip;prior::originalFind=oldFind;old::e::originalEvaluate=oldEval;
    trace::configured=enabled;trace::inRoom=room;trace::subject=runner;s::searches.enabled=beforeEnabled;s::searches.considered=previousCounter;fixture=nullptr;
}
}
inline void R23EnemyClipTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r23_enemy_clip_fixture::RunBound);}
