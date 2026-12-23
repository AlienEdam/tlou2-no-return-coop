#pragma once
#include "../src/pair_direction.hpp"
#include "../src/engaged_interrupt.hpp"
#include "../src/melee_submission.hpp"
#include "../src/solo_continuation.hpp"
#include "../src/host_motion_timing.hpp"
#include "../src/bystander_lease.hpp"

#include "fight_draw.hpp"
#include "fight_writer.hpp"

namespace shared_melee_tests {
inline void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline void Roots(){
    fight_draw::Run();
    namespace ht=standalone::host_timing;
    namespace dir=standalone::pair_direction;
    namespace by=standalone::bystander;
    using U=std::uint64_t;
    // M001, M013 and M263. The after rig is a stress target, not proof of the writer.
    struct Step {U frame,before,after;unsigned generation;std::array<float,3> shown,goal;};
    const Step steps[]={
        {29396,260681433784ULL,260681449810ULL,41282,{-73.1024933f,0.0435575284f,136.962341f},{-73.7689896f,0.0490241572f,136.505249f}},
        {37190,522271506274ULL,522271530993ULL,204577,{14.2248526f,2.29701924f,-249.302246f},{13.5296049f,2.27962565f,-246.435074f}},
        {11131,893161760351ULL,893161775335ULL,22624,{402.345398f,1.74519384f,232.781464f},{399.8172f,1.74608254f,234.664154f}}
    };
    namespace root=standalone::enemies::host_root;
    namespace motion=standalone::host_motion;
    using O=motion::Owner;
    const bool wasMatched=standalone::enemies::matchedTiming.exchange(true);
    fight_draw::Restarts();
    fight_draw::MissedReadings();
    fight_draw::PendingAction();
    fight_draw::CheckTransitions();
    fight_draw::ReleaseTimes();
    fight_draw::Takeovers();
    fight_draw::NativeExits();
    fight_draw::WriterChanges();
    fight_draw::HumanReturns();
    unsigned trials{};
    for(const auto& step:steps)for(unsigned frames=2;frames<=6;++frames)for(U interval:{8000u,16000u,20000u}){
        const ht::Pose a{step.shown},goal{step.goal},b=motion::Blend(a,goal,.5);
        enum class Case {Unseen,Visible,Same,Death,Recycled};
        for(auto kind:{Case::Unseen,Case::Visible,Case::Same,Case::Death,Case::Recycled}){
            root::State s;
            s.body.generation=step.generation;
            for(unsigned i=0;i<frames;++i){
                const auto frame=step.frame+i,at=step.before+i*interval;
                const bool first=!i||kind==Case::Same;
                const auto owner=first?O::Signed:O::Attached;
                const root::PairSource source=first?root::PairSource{root::ByEnemy,43}:root::PairSource{nullptr,43,1};
                Check(!root::Select(s,frame,owner,false,at,at,false,source).Ready(),
                      "ordinary writer yields to each pair");
                if(!i)s.timed.Draw(frame,at,a,root::ByEnemy);
                if(i+1==frames&&!first&&kind!=Case::Unseen)s.timed.Draw(frame,at,b,"attached");
            }
            const auto frame=step.frame+frames,now=step.before+frames*interval;
            if(kind==Case::Death){
                Check(!root::Select(s,frame,O::Dead,false,now,now).Ready()&&!s.timed.handback.drawFrame&&
                      !s.timed.pair.held&&!s.timed.pair.seed.frame,"death retires the draw without a living return");
                continue;
            }
            if(kind==Case::Recycled){
                auto next=s.body;++next.generation;s.NewBody(next,now,root::State::Generation);
            }
            Check(s.stream.Push({goal,1,now,0,static_cast<std::uint32_t>(now)}),"fresh ordinary target");
            auto chosen=root::Select(s,frame,O::Ordinary,true,now,now);
            if(root::PrepareReturn(s,chosen,now))root::WrittenReturn(s,now);
            const auto expected=kind==Case::Same?a:kind==Case::Visible?b:goal;
            Check(chosen.Ready()&&chosen.pose==expected&&s.timed.handback.started==unsigned(expected!=goal)&&
                  bool(s.returnWriter)==(expected!=goal),
                  "only the final pair can return its own visible draw");
        }
        ++trials;
    }
    standalone::enemies::matchedTiming=wasMatched;
    Check(trials==45,"all direct switches");
    std::puts("PASS r796 45 direct pair switches each unseen, visible, same pair, death and recycled body");
    for(auto step:steps)for(unsigned gap:{1u,2u,4u}){
        root::State s;auto& p=s.timed;
        root::PairFrame(s,{root::ByEnemy,43});p.OwnerTookOver(true);
        ht::Pose from{step.shown},to{step.goal},out{};
        p.Draw(step.frame,step.before,from,root::ByEnemy);
        root::Release(s,step.after);root::Release(s,step.after);
        motion::Choice choice{to,motion::Phase::Fresh};
        Check(root::PrepareReturn(s,choice,step.after)&&choice.pose==from,"last displayed rig on release");
        root::WrittenReturn(s,step.after);out=choice.pose;
        Check(!root::PrepareReturn(s,choice,step.after)&&p.handback.started==1,
              "first available ordinary draw starts at the last displayed rig once");
        p.handback.Draw(step.frame+gap,step.after,out);
        Check(p.handback.Apply(step.frame+gap+1,step.after+16000,to,out)&&ht::Distance(out,from)<=.097,
              "return retains speed bound");
        root::PairFrame(s,{root::ByEnemy,44});p.OwnerTookOver(true);
        root::Release(s,step.after+32000);
        Check(!root::PrepareReturn(s,choice,step.after+32000),"new owner requires its own draw");
        p.Reset();Check(!p.handback.drawFrame&&!p.handback.active,"death or generation clears handback");
    }
    const dir::Target t{9,2,71,72};
    for(bool firstHost:{false,true}){
        dir::Table claims{};
        for(unsigned i:{0u,1u})claims[i]={{9,2,71,72,12,30+i,1},{90,12,13},900,100+U(firstHost!=bool(i))};
        dir::Arbiter arb;arb.Update(claims,300);
        dir::Verdict v{19,arb.winners};
        Check(v.BlocksCopy(19,firstHost,t,300,12,90,13)&&!v.BlocksCopy(19,!firstHost,t,300,12,90,13)&&
            !v.BlocksCopy(19,firstHost,t,300,13,90,13),"one winner per verified body");
        claims[firstHost]={};arb.Update(claims,301);
        Check(!arb.winners[!firstHost].Live(301),"losing action cannot take over on release");
    }
    by::Lease live{};live.scope=7;live.action=44;live.stage.action=44;live.stage.stage=3;live.wire=20;
    by::Frame end{};end.released=true;end.move=live.stage;end.sequence=21;
    Check(!by::StaleRelease(&live,7,end),"current release");
    end.move.action=43;Check(by::StaleRelease(&live,7,end),"earlier owner returned after a new start");
    end.move=live.stage;end.move.stage=2;Check(by::StaleRelease(&live,7,end),"reversed stages");
    end.move=live.stage;end.sequence=19;Check(by::StaleRelease(&live,7,end),"late END");
    // Reuse the same writer twice, even within a render. Action 43's END
    // must neither resurrect its draw nor cancel action 44's return.
    for(bool attached:{false,true})for(bool visible:{false,true}){
        root::State s;auto& p=s.timed;
        const auto source=[&](U id){return attached?root::PairSource{nullptr,98,id}:root::PairSource{root::ByEnemy,id};};
        const ht::Pose old{steps[0].shown},fresh{steps[1].shown},goal{steps[1].goal};
        root::PairFrame(s,source(43));p.OwnerTookOver(true);p.Draw(10,10000,old,"first");
        root::PairFrame(s,source(44));p.OwnerTookOver(true);
        Check(!p.handback.drawFrame,"same-frame start retires the previous saved pose");
        if(visible)p.Draw(11,26000,fresh,"second");
        end.move.action=43;end.sequence=22;
        Check(by::StaleRelease(&live,7,end),"late END cannot end the newer pair");
        root::PairFrame(s,source(44));p.OwnerTookOver(true);root::Release(s,58000);
        motion::Choice choice{goal,motion::Phase::Fresh};
        Check(root::PrepareReturn(s,choice,58000)==visible&&(!visible||choice.pose==fresh),
              "new action and recycled physical action require their own draw");
    }
    auto paths=std::make_unique<by::Handbacks>();
    by::ReturnLocator prior{7,43,1,72,99,{9,12},by::Destination::RunnerAI};
    prior.wire=19;prior.before="authored pair";paths->Arm(prior);
    live.infected=99;live.enemyId=prior.entity;live.infectedHandle=prior.handle;
    live.writer=by::Writer::OwnerStream;paths->Take(live);
    paths->Arm(prior);
    Check(!paths->Armed(),"delayed old return cannot arm after acquisition");
    by::Handbacks rerouted;rerouted.Arm(prior);
    rerouted.RouteToStream(7,live.stage,20,prior.entity,prior.handle,prior.body);
    Check(!rerouted.Armed(),"a different action cannot recycle an earlier origin");
    const auto status=paths->Status();
    Check(!paths->Armed()&&status.find("\"writerBefore\":\"authored pair\",\"writerAfter\":\"signed root\"")!=std::string::npos,
        "new signed owner cancels old return with both writers");
    std::puts("PASS r796 M001 M013 M263 single pair, displayed return, missed frames, reversed release and new owner");
}
inline void Priority(){
    namespace sp=standalone::stage_priority;
    namespace eg=standalone::engaged;
    namespace guard=standalone::melee_strike_guard;
    using U=sp::Id;
    struct Record {U sample,wire,episode,enemyEpisode,enemyMove,opening,enemy,contact,phase,previous,root,move,next;};
    const Record rows[]={
        {2,55,55,1439,4623212711015069337ULL,237193479,237193500,237193915,0,0,5445057215834501014ULL,5445057215834501014ULL,5190906844903851199ULL},
        {12,26,26,56,9756071935502482190ULL,164721102,164721125,164721555,0,0,7411017368737249061ULL,7411017368737249061ULL,15041604139033387766ULL},
        {30,360,360,1341,13356335755643405976ULL,528772024,528772140,528772555,0,0,9341395218488342177ULL,9341395218488342177ULL,8511374504711642671ULL},
        {239,97,97,723,12957493432186870226ULL,217036767,217036890,217037095,0,0,8252344058067961991ULL,8252344058067961991ULL,7586610886346300319ULL},
        {239,106,97,723,18296753120680104019ULL,217037667,217037828,217038027,9,7586610886346300319ULL,8252344058067961991ULL,4707701861936775425ULL,5601690147915474280ULL},
        {240,86,86,710,10331054382303572373ULL,217030662,217030890,217031146,0,0,5450999780754023009ULL,5450999780754023009ULL,6718723743053772015ULL}
    };
    const sp::Target target{3,1,41,42};
    for(const auto& r:rows)for(unsigned variant=0;variant<9;++variant){
        auto d=std::make_unique<sp::Decisions>();d->Route(r.sample,true);
        sp::Edge edge{{11,21,1,31,2,35,8},r.root,r.previous};
        const U start=variant==1?r.enemy:r.opening;
        d->Received(r.sample,target,r.episode,r.phase,r.move,start+5,0,variant==2?0:5);
        const auto first=d->Decide(r.sample,target,r.wire,r.episode,r.phase,r.move,r.enemyEpisode,r.enemyMove,
                                   r.enemy,start+6,4,edge);
        Check(first.winner()==(variant==1?sp::Winner::Enemy:variant==2?sp::Winner::Unknown:sp::Winner::Partner),
              "earliest verified comparison, native tie and missing transit");
        if(variant==3)++edge.identity.enemyGeneration;
        if(variant==4)d->AttackEnded(r.sample,target,r.enemyEpisode);
        if(variant==5)d->Released(r.sample,target);
        if(variant==6)d->PlayerEnded(r.sample,target,r.episode,r.wire+1,r.phase,r.move,r.root);
        if(variant==7)d->PlayerEnded(r.sample,target,r.episode,r.wire-1,r.phase,r.move,r.root);
        edge.previous=r.move;
        d->Received(r.sample,target,r.episode,r.phase+1,r.next,r.contact+5,0,5);
        const auto next=[&]{return d->Decide(r.sample,target,r.wire+1,r.episode,r.phase+1,r.next,r.enemyEpisode,
                                              r.enemyMove,r.enemy,r.contact+6,9,edge);};
        if(variant==8){
            ++edge.previous;Check(next().winner()==sp::Winner::Unknown,"unproved successor");--edge.previous;
        }
        const auto result=next();
        Check(result.winner()==((variant==0||variant>=7)?sp::Winner::Partner:sp::Winner::Enemy)&&
            result.partnerGeneration==9&&result==next(),"exact continuation carries only the first comparison");
        d->PlayerEnded(r.sample,target,r.episode,r.wire+2,r.phase,r.move,r.root);
        Check(d->Find(r.sample,true,target.hostId,r.contact+7).through!=0,"late earlier phase END ignored");
    }
    for(U wire:{1u,2u,3u,4u,5u})for(U ready:{499u,500u,501u}){
        bool issued=false;unsigned submits=0;
        const auto arrival=wire+1000;
        for(U age:{0u,498u,499u,500u,500u,501u})
            if(standalone::signed_stage::InWindow(arrival,arrival+age)&&
               !guard::Missing(age>=ready?91:0,12,33)&&guard::ClaimStart(&issued))++submits;
        Check(submits==unsigned(ready<=500)&&guard::Missing(91,0,33)&&guard::Missing(91,12,0),
            "original copy inventory deadline, definition and one native submission");
    }
    for(bool owner:{false,true})for(auto stage:{eg::Stage::Pair,eg::Stage::Hold,eg::Stage::LethalFinisher}){
        eg::Ledger ledger;ledger.Edge(target,owner,0,4,stage,100,100);
        ledger.Edge(target,!owner,1,5,eg::Stage::LethalFinisher,110,110);
        ledger.Edge(target,owner,2,5,eg::Stage::Dodge,111,111);
        const auto w=ledger.Snapshot()[0];
        Check(w.target==target&&w.ownerHost==owner&&w.committed&&eg::Suppress(w,!owner,eg::Input::Finisher,true)&&
              !eg::Suppress(w,owner,eg::Input::Melee,false),"even a lethal finisher preserves committed roles");
        ledger.Edge(target,owner,0,4,eg::Stage::End,115,115);
        Check(!ledger.Snapshot()[0].target,"exact owner release");
    }
    // M047. The release from the entry must not clear the following struggle.
    const eg::Target held{8410816843716098218ULL,4,8419388689906294947ULL,8419388689906294947ULL};
    eg::Ledger escape;
    escape.Edge(held,true,2,145,eg::Stage::Hold,145,145);
    escape.Edge(held,true,2,145,eg::Stage::End,151,151);
    escape.Edge(held,true,2,152,eg::Stage::Hold,152,152);
    escape.Edge(held,true,2,145,eg::Stage::End,151,153);
    Check(escape.Snapshot()[0].hold,"M047 late entry END cannot free the ongoing struggle");
    escape.Edge(held,true,2,152,eg::Stage::End,165,165);
    escape.Edge(held,true,2,166,eg::Stage::Escape,166,166);
    escape.Edge(held,true,2,166,eg::Stage::End,181,181);
    Check(!escape.Snapshot()[0].target,"M047 ordinary escape leaves the role free");
    std::puts("PASS r796 M001 inventory waits and M002 M012 M030 M239 M240 ordered winners, release and commitment");
}
inline void Continuation(){
    using namespace standalone::victim_roots;
    using R=SoloResult;
    // M008 signed edges. Native allocations and role fields are fixture inputs.
    constexpr std::uint64_t root=3179902780999363454ULL,strike=10331054382303572373ULL;
    const SoloEdge opening{2557,2557,root,0,root};
    const SoloEdge first{2557,2562,root,root,strike,1,standalone::r97_melee::SoloStrike{23,900,61,6,7,14,15,8,true}};
    auto repeat=first;repeat.serial=2563;
    auto end=repeat;end.serial=2564;
    const Action prior{71,root,{62,10,3},33},live{72,strike,{62,11,3},34};
    Check(SoloDecision({},prior,first,false,live,true,true)==R::Reject,"missing predecessor");
    Check(SoloDecision(opening,prior,first,false,prior,true,false)==R::Wait,"ordered predecessor still running");
    SoloWindow window;
    Check(window.Begin(first,1000,1001),"first wait");
    window.pending=true;
    Check(window.Due(1097)&&window.Begin(repeat,1097,1097)&&window.first==1000,"repeat inherits first receipt");
    window.pending=true;
    Check(!window.Begin(first,1000,1100)&&window.Due(1500)&&!window.Due(1501)&&
          !window.Begin(repeat,1097,1501),"reordered sample and expiry");
    auto changed=live;++changed.lineage.id;
    Check(SoloDecision(opening,prior,first,false,changed,true,true)==R::Reject&&
          SoloDecision(opening,prior,first,false,live,false,true)==R::Reject&&
          SoloDecision(opening,prior,first,false,live,true,false)==R::Reject,"sequence, physical victim or role conflict");
    auto missing=first;++missing.phase;
    Check(SoloDecision(opening,prior,missing,false,live,true,true)==R::Reject,"no synthesized phase");
    Check(SoloDecision(opening,prior,first,false,live,true,true)==R::Adopt&&
          SoloDecision(first,live,repeat,false,live,true,true)==R::Repeat&&
          SoloDecision(first,live,end,true,live,true,true)==R::Release,"one adoption, coalesced repeat and matching END");
    auto next=end;next.role->step++;next.role->previousGeneration=15;next.role->actionGeneration=16;
    next.phase=2;next.previous=strike;next.name=200;
    Check(first.Before(next),"second signed continuation");
    ++next.role->bodyGeneration;Check(!first.Before(next),"owner generation replaced");
    --next.role->bodyGeneration;++next.role->sequence;Check(!first.Before(next),"owner sequence changed");
    changed=live;++changed.generation;
    Check(SoloDecision(first,live,end,true,changed,true,true)==R::Reject&&
          SoloDecision(first,live,end,true,{},true,true)==R::Reject,"END cannot release a replacement or missing role");
    window.End(end);Check(!window.Begin(repeat,1100,1200),"late repeat cannot resurrect a released continuation");
    std::puts("PASS r796 M008 E2562 E2563 E2564 verified predecessor, bounded retry, one adoption and exact END");
}
}
