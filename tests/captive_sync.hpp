#pragma once
#include "../src/captive_native.hpp"
namespace captive_tests {
namespace c=standalone::carry;
namespace n=standalone::carry::native;
namespace prior=hostage_tests;
namespace sp=standalone::stage_priority;
using c::U;
using c::Winner;
inline void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline constexpr U runner=8419395286976064213ULL;
inline constexpr c::Life life{8410816843716098218ULL,2,runner,runner};
inline constexpr c::Start start{life,216,216,14273599936566834602ULL,1204718,16202,101766,123125};
inline constexpr c::Attack attack{life,99,466094155127524713ULL,499582843,73522};

inline void Orders(bool host){
    constexpr U local=499583418;
    auto grab=start;
    if(host)grab.born=local;
    c::accepted={{life,10,6,47,867,0,216},22,14,216,start.move,101766,16202,123125};
    c::Receipt mirrored{{life,10,83,725,101766,0,99},16,20933,99,attack.move};
    Check(c::Confirmed(mirrored,attack,mirrored.npc,16,20933),"signed 99 still attacking the partner");
    auto reused=mirrored.npc;
    ++reused.generation;
    Check(!c::Confirmed(mirrored,attack,reused,16,20933)&&!c::Confirmed(mirrored,attack,mirrored.npc,16,20934),"reused enemy or player");
    ++mirrored.move;
    Check(!c::Confirmed(mirrored,attack,mirrored.npc,16,20933),"another attack");
    for(const U at:{attack.born,local,local+1}){
        for(const bool delayed:{false,true}){
            auto hostile=attack;hostile.born=at;
            const auto expected=at<=local?Winner::Enemy:Winner::Partner;
            sp::Decisions decisions;
            decisions.Route(10,true);
            decisions.Received(10,c::Target(life),216,0,start.move,local+3,0,3.);
            const auto v=decisions.Decide(10,c::Target(life),216,216,0,start.move,99,attack.move,at,local+14,123125);
            Check(v.winner()==expected&&start.Matches(v),"r666 priority and exact allocation");
            c::Received remote{};remote.frame.tick=grab.born+64;remote.origin=local+64;remote.until=local+180;
            n::State game{10};
            if(host){game.entry.hold.start=grab;game.entry.opening=true;}
            else remote.frame.hold.start=grab;
            c::Frame outgoing{local+65};
            if(host)remote.frame.attacks[0]=hostile;
            else outgoing.attacks[0]=hostile;
            if(delayed){
                c::Frame initial{local+16};initial.attacks=outgoing.attacks;
                n::Judge(initial,{},game);
                Check(!initial.localWinner&&!initial.ruling.winner,"missing decision is not a win");
            }
            n::Judge(outgoing,remote,game);
            const auto winner=host?static_cast<Winner>(outgoing.localWinner):outgoing.ruling.For(grab);
            Check(winner==expected,"one first-start winner on either seat");
            Check(c::Decide(grab,hostile,0,0,v)==expected,"late signed priority");
            auto stale=v;stale.partnerGeneration++;
            Check(!grab.Matches(stale),"old action generation");
            stale=v;++stale.wire;Check(!grab.Matches(stale),"different stage");
            n::Entry entry{};entry.opening=true;entry.player.generation=123125;entry.hold.start=grab;entry.winner=winner;
            int exits{};
            auto exit=[&]{++exits;return true;};
            Check(!n::Exit(entry,[]{return false;},exit),"reverse or replaced action cannot exit");
            const auto accepted=n::Exit(entry,[]{return true;},exit);
            Check(accepted==(expected==Winner::Enemy)&&!n::Exit(entry,[]{return true;},exit)&&
                exits==int(expected==Winner::Enemy),"only the losing action exits once");
            entry.exited=false;entry.opening=false;
            Check(!n::Exit(entry,[]{return true;},exit),"ordinary move untouched");
        }
    }
    Check(c::Decide(grab,attack,local,0,{})==Winner::Unknown,"unknown start protects existing fight");
    std::puts("PASS r676 attack 99 and grab 216, 575 ms, inverse, tie, late, reverse and matched exit");
}

inline void Transport(bool host){
    c::Channel a,b;
    const U base=1205900;
    nr_enemy::Link l{101,202,1,1,base,true,host,true},r=l;r.host=!host;
    const auto rx=[&](const auto& bytes,U at){r.at=at;return b.Receive(bytes,r,10,at,prior::Verify);};
    Check(prior::Send(a,l,10,base).empty(),"no capability, no packet");
    a.Connect(10,base);b.Connect(10,base);
    Check(rx(prior::Send(a,l,10,base),base),"initial echo");
    Check(a.Receive(prior::Send(b,r,10,base+2),l,10,base+3,prior::Verify),"peer challenge");
    c::Frame frame{base+100};frame.hold={start,base+100,0,{{0,0,.35f}},{{14,2,-269}}};
    if(host)frame.localWinner=U(Winner::Partner);
    a.Publish(10,frame);
    const auto first=prior::Send(a,l,10,frame.tick);
    auto bad=first;bad.back()^=1;
    Check(!rx(bad,base+101)&&rx(first,base+101),"invalid signature, live link after entry END");
    auto held=b.Read(10);
    Check(held.Holding(base+101)&&held.Holding(base+225)&&!held.Holding(base+226)&&!rx(first,base+110),"stale or duplicate cannot refresh");
    c::Receipt accepted{{life,10,6,47,867,0,216},22,14,216,start.move,101766,16202,123125};
    Check(accepted.Matches(held.frame.hold.start),"proof joined to accepted start");
    auto different=start;++different.holderGen;
    Check(!accepted.Matches(different),"different holder");
    different=start;++different.npcGen;Check(!accepted.Matches(different),"different captive");
    different=start;++different.episode;Check(!accepted.Matches(different),"different episode");
    different=start;++different.life.ordinal;Check(!accepted.Matches(different),"different life");
    auto refresh=[&](U at){
        l.at=at;Check(a.Receive(prior::Send(b,r,10,at),l,10,at+1,prior::Verify),"echo refresh");
    };
    refresh(base+125);
    frame.tick=base+132;a.Publish(10,frame);
    Check(rx(prior::Send(a,l,10,frame.tick),base+133)&&b.Read(10).Holding(base+133)&&
        !b.Read(10).Holding(base+226),"missed link neither ends nor renews the sample");
    frame.tick=frame.hold.sample=base+165;a.Publish(10,frame);
    const auto renewal=prior::Send(a,l,10,frame.tick);
    frame.tick=frame.hold.end=base+196;a.Publish(10,frame);
    const auto lost=prior::Send(a,l,10,frame.tick);
    refresh(base+205);
    frame.tick=base+228;a.Publish(10,frame);
    Check(rx(prior::Send(a,l,10,frame.tick),base+229)&&!rx(lost,base+230)&&!rx(renewal,base+231),"lost release repeated, older samples refused");
    Check(!b.Read(10).Holding(base+229)&&b.Read(10).frame.hold.world==frame.hold.world,"shared endpoint survives loss");
    frame.tick=frame.hold.sample=base+262;frame.hold.end=0;a.Publish(10,frame);
    Check(!rx(prior::Send(a,l,10,frame.tick),base+263),"old number cannot reopen");
    ++frame.hold.start.wire;frame.tick=frame.hold.sample=base+300;a.Publish(10,frame);
    const auto late=prior::Send(a,l,10,frame.tick);
    Check(rx(late,base+475)&&!b.Read(10).Holding(base+475),"delayed packet has no fresh echo");
    b.Connect(11,base+480);Check(!b.Read(10).Fresh(base+480),"new room");
    frame.hold.relative.position[0]=99;
    Check(!c::Valid(frame,host),"invalid formation");
    l.at=r.at=base+1024;
    prior::m::Messages tx(true),roots(true);
    prior::m::Move end{0,life.spawner,life.host,life.guest,prior::m::StandingFrontEntry,0,2,true,false,true};
    Check(tx.Publish(10,base+1024,end)==1,"publish attack END");
    auto queue=[&](auto b){return roots.Receive(b,r,10,base+1028,prior::Verify);};
    tx.Send(l,10,base+1024,prior::Sign,queue);
    Check(roots.EndedThrough(10,c::Target(life))==1&&roots.IncomingLoad(10).depth==1,"END visible before Take");
    std::puts("PASS r676 signed hold, accepted start, missed read, loss, replay, delayed echo, life, release and reconnect");
}
inline void Crossed(){
    for(U t:{499583417,499583418,499583419}){
        n::State st{10};
        st.entry.hold.start=start;st.entry.hold.start.born=499583418;st.entry.opening=true;
        auto guest=start;guest.episode=guest.wire=103;
        c::Received in{};in.frame.hold.start=guest;in.origin=t+10;in.frame.tick=guest.born+10;in.until=t+100;
        c::accepted.episode=c::accepted.npc.wire=guest.wire;
        c::Frame out{t+11};n::Judge(out,in,st);
        Check((out.localWinner==U(Winner::Partner))==(t>=499583418)&&
              (out.ruling.For(guest)==Winner::Partner)==(t<499583418),"one crossed-grab winner");
        in.origin+=12;n::Judge(out,in,st);
        Check((out.localWinner==U(Winner::Partner))==(t>=499583418)&&
              (out.ruling.For(guest)==Winner::Partner)==(t<499583418),"no second winner from jitter");
    }
    n::State st{10};st.entry.opening=true;st.entry.hold.start=start;st.entry.hold.start.born=1207128;
    c::Frame out{1207144};c::Received in{{1207140,{start,1206640}},1207233,1207140};
    c::accepted.episode=c::accepted.npc.wire=start.wire;
    st.ruling={start,{},U(Winner::Partner)};
    n::Judge(out,in,st);
    Check(out.localWinner==U(Winner::Partner)&&!out.ruling.winner,"504 ms old proof cannot beat a new opening");
    in.frame.hold.sample=in.frame.hold.end=1207140;n::Judge(out,in,st);
    Check(out.localWinner==U(Winner::Partner)&&!out.ruling.winner,"release cannot win");
    c::accepted={};in.frame.hold.end=0;n::Judge(out,in,st);
    Check(!out.ruling.winner,"no guest win without accepted start");
    std::puts("PASS r676 crossed grabs, one winner on both clocks, stable through jitter");
    st={10};st.entry.opening=true;st.entry.hold.start=start;st.entry.hold.start.born=10000;
    n::ObserveOwner(st.entry,10,{},10400);
    c::accepted={{life,10,6,47,867,0,216},22,14,216,start.move};in={{10956,{start}},11045,10956};
    in.frame.hold.start.born=10928;out={10960};n::Judge(out,in,st);
    Check(st.entry.hold.end==10400&&!out.localWinner&&out.ruling.For(in.frame.hold.start)==Winner::Partner,"interrupted opening lost");
    c::accepted={};
    std::puts("PASS r676 interrupted at 400 ms before shield, guest wins at 928 ms");
    std::puts("PASS r676 504 ms expired hold, release and missing host acceptance");
}
inline void Motion(){
    c::Return join;
    const c::Pose release{{13.8615961f,2.10238385f,-269.797791f}};
    auto priorPose=release;
    const c::Pose old{{12.3128319f,2.01849103f,-270.343292f}};
    Check(std::abs(c::Gap(old,release)-1.64416567f)<.0001f,"archived frames 22807 and 22808");
    join.Set(216,release);
    for(U f=1;f<=32;++f){
        auto shown=join.Next(f,old,priorPose);
        Check((f!=1||shown==release)&&c::Gap(priorPose,shown)<=.10003f,"no ordinary jump after release");
        Check(join.Next(f,old,shown)==shown,"only one step per frame");
        priorPose=shown;
    }
    Check(priorPose==old&&!join.active,"return completes");
    for(float distance:{.01f,.2f,.5f,.8f,1.5f,1.64f,2.9f}){
        auto observer=release;observer.position[2]+=distance;
        join.Set(216,release);
        Check(join.Next(1,observer,observer)==observer,"no pullback after knockdown");
        for(unsigned i=0;i<32;++i){
            const auto next=c::Step(observer,release);
            Check(c::Gap(next,observer)<=.10003f,"bounded release on observer");
            observer=next;
        }
        Check(observer==release,"same position on both seats");
    }
    std::puts("PASS r676 release from shared position, 1.64 m stale target and repeated writers bounded at 10 cm");
}
inline void LinkedStages(){
    namespace pd=standalone::player_dodge;
    namespace mt=standalone::r97_melee;
    constexpr U target=8419401884045833479ULL;
    constexpr c::Life key{8410816843716098218ULL,8,target,target};
    constexpr U intro=16652579235020410818ULL,entry=9961879836088219238ULL;
    constexpr U scope=8,seen=525895046,held=27515375;
    pd::Pair pair{};
    pair.attacker={{22,17112,0},41};pair.defender={{47,52715,0},target};
    pair.peer=target;pair.enemy.book=6;
    mt::Move first{181,key.spawner,target,target,intro,0,8,false,false,false,181,true};
    pd::Mirror play{scope,181};
    play.pair=pair;play.last=first;play.lastSignedPlayback=181;
    play.accepted={31,intro,{},702};
    pd::ReceivedStage received{scope,first,pair,525893078};
    c::accepted={};pd::captiveStages={};
    auto m=first;m.name=entry;
    m.performers=mt::NativePair{{entry,5,172919,0},{entry,6,172919,1}};
    m.partnerRelative=standalone::paired_body::Anchor{{{0,0,0,1},{0,0,0,1}},1,71055,126810};
    for(U wire=182;wire<=192;++wire){
        m.serial=wire;m.phase={intro,wire==182?intro:entry,static_cast<unsigned>(wire-181)};
        pd::Waiting pending{m,wire==182?525893546ULL:525894687ULL};
        pd::Replay request{{},scope,m,pair};
        request.link.host=true;request.unified=true;request.nativePlayerAttack=true;
        Check(pd::PrepareSignedStage(play,pending,request,received),"ordered guest successor");
        pd::captiveStages.Note(play,received,true);
    }
    auto end=m;end.ended=true;end.serial=193;end.partnerRelative.reset();end.playedMs=1954;
    Check(!play.End(scope,end,pair)&&play.lastSignedPlayback==181,"entry END cannot mark the expired phase as played");
    const c::Start grab{key,181,192,entry,27513875,71055,126810,172919};
    c::Received peer{{held,{grab,held}},seen+125,seen};
    n::State receiver{scope};
    const auto judge=[&](c::Received packet,U now){
        c::Frame out{now};n::Judge(out,packet,receiver);return out.ruling.For(packet.frame.hold.start);
    };
    Check(!c::accepted.Matches(grab)&&judge(peer,seen)==Winner::Partner,"positive guest shield joined to confirmed opening");
    for(U wire=182;wire<=192;++wire){
        auto at=peer;at.frame.hold.start.wire=wire;
        Check(n::HoldReceipt(receiver,at,seen),"exact bound successor retained");
    }
    auto missing=peer;missing.frame.hold.sample=0;
    Check(judge(missing,seen)==Winner::Unknown&&judge(peer,seen+125)==Winner::Unknown,"no win on opening or stale shield");
    auto released=peer;released.frame.hold.end=held;
    Check(!n::HoldReceipt(receiver,released,seen),"cannot start a copy on release");
    for(auto field:{&c::Start::episode,&c::Start::wire,&c::Start::move,&c::Start::holderGen,&c::Start::npcGen,&c::Start::actionGen}){
        auto changed=peer;++(changed.frame.hold.start.*field);
        Check(!n::HoldReceipt(receiver,changed,seen),"mismatched signed stage or source generation");
    }
    auto wrong=peer;++wrong.frame.hold.start.life.ordinal;
    Check(!n::HoldReceipt(receiver,wrong,seen),"new occurrence");
    receiver.copy.retired=192;
    Check(!n::HoldReceipt(receiver,peer,seen),"retired guest hold");
    receiver.copy={};
    c::Frame contested{seen};contested.attacks[0]={key,99,attack.move,seen-1800,52715};
    n::Judge(contested,peer,receiver);
    Check(contested.ruling.For(grab)==Winner::Enemy,"earlier attack still wins");
    const auto reject=[&](pd::Mirror a,pd::ReceivedStage b){
        pd::CaptiveStages stages{};stages.Note(a,b,true);
        Check(!stages.Find(scope,grab),"unconfirmed or unrelated opening");
    };
    auto lost=play;lost.accepted={};reject(lost,received);
    lost=play;lost.lastSignedPlayback=0;reject(lost,received);
    lost=play;lost.closed=true;reject(lost,received);
    lost=play;++lost.pair.defender.handle.generation;reject(lost,received);
    lost=play;++lost.scope;reject(lost,received);
    auto changed=received;changed.move.partnerRelative.reset();reject(play,changed);
    changed=received;changed.move.performers.reset();reject(play,changed);
    changed=received;std::swap(changed.move.performers->player.role,changed.move.performers->infected.role);reject(play,changed);
    // A host owner sends a witnessed move without the guest-only placement extension.
    received.move.name=nr_runner::Sid("meatshield-knee-grab-forward");
    received.move.performers.reset();received.move.partnerRelative.reset();
    received.move.phase={intro,intro,1};received.move.serial=182;
    pd::captiveStages={};pd::captiveStages.Note(play,received,false);
    auto host=peer;host.frame.hold.start.wire=182;host.frame.hold.start.move=received.move.name;
    missing=host;missing.frame.hold.sample=0;
    Check(n::HoldReceipt(receiver,host,seen)&&!n::HoldReceipt(receiver,missing,seen),"host follow-up needs a live shield too");
    pd::captiveStages={};c::accepted={};
    std::puts("PASS r685 confirmed opening and signed follow-up need a live infected shield on either seat");
}
inline void Placement(bool host,unsigned family,U pool){
    using namespace paired_melee_hit_tests;
    namespace root=standalone::enemies::host_root;
    namespace st=standalone::shield_trace;
    const auto h=st::Holder(mem::Player(0));
    Check(h.state==st::Yes&&h.family==family&&h.zero==st::No,"physical living shield");
    const bool human=family==2;
    const root::Map m{h.victim.live,h.id,0,0,0,h.victim.generation,0,0,h.victim.slot};
    const auto attached=[&]{return root::StockShield(m,human);};
    const auto sample=[&]{
        prior::cap::Tick(&pool,GetTickCount64(),[](void*,const nr_enemy::Key&){return nr_enemy::Binding{};});
    };
    sample();
    Check(attached()==!host,"only the physical guest yields ordinary movement");
    if(host)return;
    Check(!root::StockShield(m,!human),"other family");
    auto changed=m;++changed.generation;
    Check(!root::StockShield(changed,human),"replaced victim");
    changed=m;++changed.handle;Check(!root::StockShield(changed,human),"different slot");
    changed=m;++changed.id;Check(!root::StockShield(changed,human),"different identity");
    changed=m;++changed.actor;Check(!root::StockShield(changed,human),"unrelated body");
    StartHealth(pool,0);Check(!attached(),"death before the next sample");StartHealth(pool,73);
    st::verified=false;Check(!attached(),"reader disabled");st::verified=true;
    Put(h.link.live+0x94,h.link.generation+1u);
    Check(!attached(),"reused outer handle before the next sample");
    sample();Put(h.link.live+0x94,h.link.generation);
    Check(!attached(),"an unknown observation cannot bridge a placement");
    sample();Check(attached(),"fresh living link");
    Put(h.link.live+0x250,mem::Handle{});
    Check(!attached(),"released before the next sample");
    Put(h.link.live+0x250,mem::Handle{h.victim.slot,h.victim.generation});
    c::Return resume;
    const c::Pose target{{1.389f,0,0}};
    c::Pose live{};
    for(U frame=1;frame<=24;++frame){
        if(frame==3)Put(h.link.live+0x94,h.link.generation+1u);
        if(frame==4)Put(h.link.live+0x94,h.link.generation);
        if(frame==6)Put(h.link.live+0x250,mem::Handle{});
        sample();
        Check(attached()==(frame<6&&frame!=3),"continuous link with one missed sample");
        if(attached()){resume.Restart();live.position[1]+=.02f;continue;}
        const auto next=resume.Next(frame,target,live);
        Check((frame!=3&&frame!=6)||next==live,"miss and release start at the current body");
        Check(c::Gap(live,next)<=.10001f&&resume.Next(frame,target,next)==next,"one bounded shield step per frame");
        live=next;
    }
    Put(h.link.live+0x250,mem::Handle{h.victim.slot,h.victim.generation});
    Check(live==target&&!resume.active&&!resume.wire,"living shield returns without a signed win");
    prior::cap::Tick(nullptr,GetTickCount64());
    Check(!attached(),"inactive service");
}
inline void Run(){
    LinkedStages();
    for(bool host:{false,true}){Orders(host);Transport(host);}
    Crossed();Motion();
    c::Received grant{};grant.Grant({start,{},U(Winner::Partner)},2048);
    grant.Grant({},2080);
    Check(grant.Until(start)==2148,"silence cannot revoke or extend a sent lease");
    grant.Grant({start,{},U(Winner::Partner)},2112);
    auto next=start;++next.wire;
    Check(grant.Until(start)==2212&&!grant.Until(next),"only the matching grab renews");
    std::puts("PASS r676 100 ms win survives a missed reply and renews only the same grab");
    for(bool host:{true,false})prior::Physical(host,Placement);
    std::puts("PASS r705 guest stock shield placement, both families, release and reuse between samples");
    std::puts("PASS r705 living human and infected shield return, missed sample and repeated writers");
}
}
