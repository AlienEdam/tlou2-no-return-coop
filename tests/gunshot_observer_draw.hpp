#pragma once
#include "../src/gunshot_draw_watch.hpp"
#include "../src/clicker_wound_playback.hpp"

namespace gunshot_observer_tests {
namespace reaction=standalone::clicker_reaction;
namespace draw=standalone::gunshot_draw;
namespace player=standalone::player_draw;
using Id=draw::Id;
using draw::Fact;
using draw::Writer;
using reaction::Control;
using reaction::ControlRead;
using reaction::Presentation;
using gunshot_visual_tests::Check;
extern "C" std::uintptr_t __fastcall NR_TestCompletedPass(std::uintptr_t,std::uintptr_t);
extern "C" const unsigned char NR_TestEndReturn;
inline Id __fastcall End(Id a,Id b){return a==b?0x3344u:0u;}

// Use the same terminator trampoline as the game, with a fixture base-joint block.
// The command sample is supplied by the test. r280 did not retain that list.
inline Fact Evaluate(unsigned slot,Id frame,Id wanted,Id asset,bool correctBlock=true,bool otherRig=false){
    std::array<Id,58> body{};std::array<Id,28> rig{};std::array<Id,11> resource{};
    std::array<unsigned,2> hierarchy{0,7},data{0,7};std::array<Id,8> art{};
    const auto ptr=[](auto& object){return reinterpret_cast<Id>(object.data());};
    body[0x1c0/8]=ptr(rig);rig[0x28/8]=ptr(resource);rig[0xd8/8]=ptr(hierarchy);
    if(otherRig)data[1]=8;
    resource[0x50/8]=ptr(hierarchy);art[0x18/8]=asset;art[0x38/8]=ptr(data);
    const auto artPointer=ptr(art);
    std::array<std::uint32_t,10> words{0x20003,1,0x60007,0,
        static_cast<std::uint32_t>(artPointer),static_cast<std::uint32_t>(artPointer>>32),0,0,0x20004,0};
    struct List {Id words;unsigned reserved,count;} list{ptr(words),0,10};
    const auto skel=ptr(resource);draw::Watch watch{};watch.actor=ptr(body);watch.clip=wanted;watch.key.serial=22;Id end{};
    auto graph=draw::ReadGraph(watch,frame,reinterpret_cast<Id>(&skel),reinterpret_cast<Id>(&list),ptr(words)+4,false,end);
    Check(graph.rig==ptr(rig)&&end==ptr(words)+32,"bound command range, clip resource, matching rig and terminator resolved");
    const auto serial=player::NR_ProgramSerial[slot+2].fetch_add(1)+1;
    graph.serial=serial;graph.end=end;
    auto& observed=draw::watches[slot];observed.graph.store(graph);observed.coreWriteFrame=0;observed.uncertainFrame=0;
    player::NR_ProgramEnd[slot+2]=end;player::NR_WoundPrograms.fetch_or(1u<<slot);
    std::array<std::uint16_t,4> block{5,0,0,static_cast<std::uint16_t>(correctBlock?0:1)};
    std::array<Id,5> context{};context[4]=reinterpret_cast<Id>(block.data());
    auto input=reinterpret_cast<Id>(context.data());
    Check(!draw::Completed(slot,graph,ptr(rig),frame),"submitting a command is not an evaluated draw");
    Check(NR_TestCompletedPass(input,end)==0x3344,"stock return and both finalizer arguments preserved");
    Check(!draw::Completed(slot,graph,ptr(rig)+8,frame)&&!draw::Completed(slot,graph,ptr(rig),frame+1),"another rig or frame cannot take the completion");
    const auto visible=draw::VisibleOutput(slot,ptr(rig),frame,1,true);
    if(otherRig){
        draw::Evidence evidence;evidence.Draw(visible);
        Check(visible.clip==Fact::Unknown&&evidence.firstSymbolPresent==(correctBlock&&wanted==asset?frame:0)&&
              evidence.firstSymbolAbsent==(correctBlock&&wanted!=asset?frame:0)&&!evidence.contribution.frame,
              "completed graph reports the signed symbol independently of native wound eligibility");
    }
    const auto result=visible.clip;
    words[7]=std::bit_cast<std::uint32_t>(5.f);
    Check(!draw::Completed(slot,graph,ptr(rig),frame),"a reused or edited command buffer cannot certify the old list");
    words[7]=0;
    observed.coreWriteFrame.store(frame);
    const auto replaced=draw::VisibleOutput(slot,ptr(rig),frame,1,true);
    Check(replaced.writer==Writer::Core&&replaced.clip==Fact::Unknown,"a later core write prevents credit for the earlier graph");
    observed.coreWriteFrame=0;observed.uncertainFrame=frame;
    Check(draw::VisibleOutput(slot,ptr(rig),frame,1,true).clip==Fact::Unknown,"a partial core write leaves the drawn clip unknown");
    observed.uncertainFrame=0;
    draw::Disarm(slot);return result;
}
inline reaction::Key Wound(bool host){
    constexpr Id victim=17821508523882670250ULL;
    return {{3555746727298451833ULL,10151674795736592492ULL,2,1},{8646814886783720135ULL,0,victim,victim},1,host};
}
inline reaction::Witness Owner(){
    reaction::Witness w{};
    w.copyNumber=1;w.symbol=416287019957668597ULL;w.onset=421587703;w.firstTick=421587734;w.firstFrame=23832;
    w.generation=99001;w.index=2;w.candidates=3;w.zone=0;w.firstPhase=.00316428f;w.nativeStun=2;
    w.hasImpact=true;w.impactLocal={.0467127f,1.61565f,.243141f};return w;
}
inline void Replay(bool hostOrigin,bool finalized,bool synchronized=false){
    const auto key=Wound(hostOrigin);auto owner=Owner();const auto victim=key.target.guestId;
    auto book=std::make_unique<reaction::Ledger>();
    constexpr Id settled=322893906,close=322893984,drawn=322894000;
    if(synchronized){owner.onset=settled-24;owner.firstTick=settled-8;}
    const unsigned generation=92835;
    encounter_join::Digest secret{};secret[0]=132;
    auto send=[&](Id t){
        reaction::Key k;reaction::Witness w;
        Check(reaction::Decode(secret,reaction::Encode(secret,key,owner),k,w)&&k==key,"the exact shooter's wound decodes");
        book->Peer(k,w,t);++owner.copyNumber;
    };
    book->Wound(key,!hostOrigin,90,generation,50,{},0,settled,true);book->Settled(key,true);
    send(settled);send(settled+1);
    ControlRead control{Control::Solo,r238_tests::announce};r238_tests::Game game{victim,owner.symbol};
    reaction::Playback play{};draw::Evidence recorded{};unsigned offers{};
    auto script=[&](Id now,Id frame){
        book->Present(key.scope,now,[&](const reaction::Row& row){
            recorded=row.draw;
            play=reaction::PresentLayer(row,victim,now,synchronized?8.f:6.f,game,[]{return true;},[&]{return control;},
                [&]{return book->CanStart(key,owner.symbol,generation);},[&]{return frame;});
            if(!play.offeredNative&&draw::OfferNative(row,play,now)){++offers;play.offeredNative=true;}
            return play;
        });
    };
    script(settled,27179);
    Check(play.state==Presentation::Witness&&play.startedOnSolo&&game.starts==1&&play.submittedPhase>owner.firstPhase,
          "same signed clip starts once on the sole frenzy performer at the advanced owner phase");
    const auto slot=hostOrigin?31u:0u;
    const auto absent=Evaluate(slot,27181,owner.symbol,77);
    book->Draw(key,50,generation,owner.symbol,{27181,322893937,control.move,Writer::Peer,absent});
    book->Draw(key,50,generation+1,owner.symbol,{27182,322893953,control.move,Writer::Native,Fact::Yes});
    script(322893953,27182);
    Check(absent==Fact::No&&recorded.peerMissFrame==27181&&!recorded.contribution.frame&&offers==1&&
          book->AwaitingDraw(key,50,generation,owner.symbol,322893953,true),
          "one omitted peer output allows a native opportunity on the original living binding");
    owner.endTick=synchronized?close-8:421587890;send(close);send(close+1);script(close,27184);
    Check(play.state==Presentation::Witness&&!game.fades&&game.starts==1,"an early owner END leaves the accepted layer one bounded draw opportunity");
    const auto proof=Evaluate(slot,27185,owner.symbol,owner.symbol,finalized);
    book->Draw(key,50,generation,owner.symbol,{27185,drawn,control.move,Writer::Native,proof});
    game.phase=.035f;script(drawn+1,27185);
    if(finalized){
        Check(play.state==Presentation::Ended&&recorded.contribution.frame==27185&&recorded.contribution.tick-settled==94&&
              !book->AwaitingDraw(key,50,generation,owner.symbol,drawn+1,false)&&game.fades==1,
              "the first completed body graph releases only the submitted clip, 94 ms from the modeled receipt");
    }else{
        Check(play.state==Presentation::Witness&&!recorded.contribution.frame&&!game.fades,
              "a positive script phase and unfinished base program cannot certify the observer draw");
        script(settled+125,27187);
        Check(play.state==Presentation::Ended&&!recorded.contribution.frame&&game.fades==1,"unknown final output expires at the original deadline");
    }
    control={Control::PhysicalPair,11316190009178110787ULL};
    script(322896843,27357);send(322896859);script(322896859,27357);
    Check(offers==1&&game.starts==1&&game.fades==1,"the later physical grab and duplicate END cannot reacquire the wound");
    if(synchronized)Check(recorded.contribution.tick>=owner.firstTick&&recorded.contribution.tick-owner.firstTick==102,
                          "with a shared clock the first observer draw is 102 ms after the shooter evaluation");
    std::cout<<"gunshot observer fixture {\"hostShooter\":"<<(hostOrigin?"true":"false")<<",\"baseBlockCompleted\":"
             <<(finalized?"true":"false")<<",\"firstContributingFrame\":"<<recorded.contribution.frame
             <<",\"receiptToDrawMs\":"<<(recorded.contribution.tick?std::to_string(recorded.contribution.tick-settled):"null")
             <<",\"ownerToDrawMs\":"<<(synchronized?std::to_string(recorded.contribution.tick-owner.firstTick):"null")
             <<",\"starts\":"<<game.starts<<",\"fades\":"<<game.fades<<",\"nativeOpportunities\":"<<offers<<"}\n";
}
inline void ArchivedStaggers(){
    for(const auto& shot:gunshot_visual_tests::shots){
        if(shot.archive!=268||!shot.playedFrame)continue;
        const bool forward=shot.serial==1;
        const Id received=forward?294168171:294246640;
        const unsigned generation=forward?46763:71441;
        const reaction::Key key{{14080132693852782782ULL,5883634214816522355ULL,1,1},shot.target,shot.serial,false};
        auto owner=Owner();owner.symbol=shot.clip;owner.generation=forward?41422:64241;
        owner.onset=forward?392862593:392941062;owner.firstTick=forward?392862609:392941078;
        owner.firstFrame=shot.frame;owner.firstPhase=shot.phase;
        auto book=std::make_unique<reaction::Ledger>();
        book->Wound(key,true,90,generation,50,{},0,received,true);book->Settled(key,true);book->Peer(key,owner,received);
        r238_tests::Game game{shot.target.hostId,shot.clip};
        const ControlRead ctl=forward?ControlRead{Control::Solo,r238_tests::phantom}:ControlRead{Control::Free};
        auto script=[&](Id t){
            book->Present(key.scope,t,[&](const reaction::Row& r){
                if(t>received)Check(r.draw.contribution.tick==received+47&&r.draw.contribution.frame==shot.playedFrame,
                    "each archived observer render and 47 ms local debit-to-render interval survives replay");
                return reaction::PresentLayer(r,game.entity,t,5.f,game,[]{return true;},[&]{return ctl;},
                    [&]{return book->CanStart(key,shot.clip,generation);},[&]{return shot.playedFrame;});
            });
        };
        script(received);
        const auto fact=Evaluate(2,shot.playedFrame,shot.clip,shot.clip);
        book->Draw(key,50,generation,shot.clip,{shot.playedFrame,received+47,ctl.move,Writer::Native,fact});
        game.phase=game.startPhase;script(received+47);
        Check(game.starts==1&&fact==Fact::Yes,"r268 forward and right shots keep the exact clip, once");
    }
}
inline void Boundaries(){
    auto key=Wound(true);auto owner=Owner();
    auto book=std::make_unique<reaction::Ledger>();
    auto bind=[&](const reaction::Key& k,Id t){book->Wound(k,false,11,19,55,{},0,t,true);book->Settled(k,true);book->Peer(k,owner,t);};
    bind(key,1000);r238_tests::Game game{key.target.guestId,owner.symbol};
    ControlRead access{Control::Free};reaction::Playback result{};bool prior{};
    auto step=[&](const reaction::Key& k,Id t){
        book->Present(k.scope,t,[&](const reaction::Row& r){
            auto play=reaction::PresentLayer(r,game.entity,t,4.f,game,[]{return true;},[&]{return access;},
                [&]{return book->CanStart(r.key,owner.symbol,19);},[&]{return t;});
            if(r.key==k){result=play;prior=r.priorSameClip;}return play;
        });
    };
    step(key,1000);game.phase=.05f;step(key,1016);
    auto second=key;++second.serial;owner.onset+=32;owner.firstTick+=32;owner.firstFrame+=2;
    bind(second,1032);step(second,1032);
    Check(prior&&result.state==Presentation::Waiting&&game.starts==1,"a close second wound cannot borrow the older shot's still-playing symbol");
    game.phase=0;step(second,1048);
    Check(result.state==Presentation::Witness&&game.starts==2,"a clear layer admits one new start for the second shot");
    reaction::Row displaced{};displaced.key=second;displaced.peer=owner;displaced.playback=result;displaced.settledBullet=true;
    const auto retired=reaction::PresentLayer(displaced,game.entity,1051,2.f,game,[]{return false;},
        [&]{return access;},[]{return true;},[]{return 71u;});
    Check(retired.state==Presentation::Yielded&&retired.lastControl.kind==Control::TargetChanged&&!game.fades,
          "a recycled binding cannot receive a fade, a new start or a draw credit for its predecessor");
    owner.endTick=owner.firstTick+16;book->Peer(second,owner,1060);
    access={Control::PhysicalPair,11316190009178110787ULL};step(second,1064);
    Check(result.state==Presentation::Yielded&&!game.fades,"a live physical grab preempts the grace period without a write");
    auto stale=second;++stale.serial;owner.endTick=0;
    book->Wound(stale,false,11,19,55,{},0,1100,true);book->Settled(stale,true);
    book->Peer(stale,owner,1100+reaction::WitnessLifeMs+1);step(stale,1100+reaction::WitnessLifeMs+1);
    Check(result.state==Presentation::Unavailable&&game.starts==2,"a late witness cannot start on an old wound");
    auto blood=stale;++blood.serial;book->Wound(blood,false,11,19,55,{},0,1400,true);book->Settled(blood,true);
    step(blood,1416);Check(game.starts==2&&!game.fades,"a blood-only contact has no reaction or movement write");
    reaction::Row closed{};closed.peerAt=1500;closed.at=1500;closed.settledBullet=true;closed.peer=owner;
    closed.peer.endTick=owner.firstTick+32;game.phase=0;access={Control::Free};
    const auto late=reaction::PresentLayer(closed,game.entity,1501,2.f,game,[]{return true;},
        [&]{return access;},[]{return true;},[]{return 74u;});
    Check(late.state==Presentation::Ended&&game.starts==2,"an END-only delivery never creates a fresh flinch");
}
inline void Run(){
    standalone::gunshot_draw::Evidence seen{};
    standalone::gunshot_draw::Sample graph{45763,64731718};
    graph.observedSymbol=standalone::player_draw::Fact::No;
    seen.Draw(graph);
    Check(!seen.stockInsteadFrame,"absent witness alone cannot identify the competing clip");
    graph.observedStock=standalone::player_draw::Fact::Yes;
    seen.Draw(graph);
    Check(seen.stockInsteadFrame==45763,"completed graph distinguishes the local stock wound");

    const auto saved=player::NR_StockProgramEnd;const auto caller=player::NR_ProgramCaller.exchange(reinterpret_cast<Id>(&NR_TestEndReturn));
    player::NR_StockProgramEnd=&End;
    for(bool host:{false,true})for(bool finalized:{false,true})Replay(host,finalized);
    for(bool host:{false,true})Replay(host,true,true);
    Evaluate(0,44916,8767023311644097283ULL,8767023311644097283ULL,true,true);
    Evaluate(0,44917,8767023311644097283ULL,8784215275459398429ULL,true,true);
    Evaluate(0,44918,8767023311644097283ULL,8767023311644097283ULL,false,true);
    ArchivedStaggers();Boundaries();
    player::NR_StockProgramEnd=saved;player::NR_ProgramCaller=caller;
    std::puts("PASS r286 scoped gunshot reaches a completed observer draw after early END, both roles and occupied controls");
}
}
