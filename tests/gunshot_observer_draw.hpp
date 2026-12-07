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
inline Fact Evaluate(unsigned slot,Id frame,Id wanted,Id asset,bool correctBlock=true){
    const std::array<std::uint32_t,10> words{0x20003,1,0x60007,0,
        static_cast<std::uint32_t>(asset),static_cast<std::uint32_t>(asset>>32),0,0,0x20004,0};
    const auto end=reinterpret_cast<Id>(words.data()+8);
    const auto serial=player::NR_ProgramSerial[slot+2].fetch_add(1)+1;
    const auto fact=player::OutputLayer(words,[&](Id clip){return clip==wanted?Fact::Yes:Fact::No;},true);
    draw::Graph graph{serial,frame,71,Writer::Native,fact};
    player::NR_ProgramEnd[slot+2]=end;player::NR_WoundPrograms.fetch_or(1u<<slot);
    std::array<std::uint16_t,4> block{5,0,0,static_cast<std::uint16_t>(correctBlock?0:1)};
    std::array<Id,5> context{};context[4]=reinterpret_cast<Id>(block.data());
    auto input=reinterpret_cast<Id>(context.data());
    Check(!draw::Completed(slot,graph,71,frame),"submitting a command is not an evaluated draw");
    Check(NR_TestCompletedPass(input,end)==0x3344,"stock return and both finalizer arguments preserved");
    Check(!draw::Completed(slot,graph,72,frame)&&!draw::Completed(slot,graph,71,frame+1),"another rig or frame cannot take the completion");
    const auto result=draw::Completed(slot,graph,71,frame)?fact:Fact::Unknown;
    draw::Disarm(slot);return result;
}
inline reaction::Key Wound(bool host){
    constexpr Id victim=17821508523882670250ULL;
    return {{3555746727298451833ULL,10151674795736592492ULL,2,1},{8646814886783720135ULL,0,victim,victim},1,host};
}
inline reaction::Witness Owner(){
    reaction::Witness w{};
    w.symbol=416287019957668597ULL;w.onset=421587703;w.firstTick=421587734;w.firstFrame=23832;
    w.generation=99001;w.index=2;w.candidates=3;w.zone=0;w.firstPhase=.00316428f;w.nativeStun=2;
    w.hasImpact=true;w.impactLocal={.0467127f,1.61565f,.243141f};return w;
}
inline void Replay(bool hostOrigin,bool finalized){
    const auto key=Wound(hostOrigin);auto owner=Owner();const auto victim=key.target.guestId;
    auto book=std::make_unique<reaction::Ledger>();
    constexpr Id settled=322893906,close=322893984,drawn=322894000;
    const unsigned generation=92835;
    encounter_join::Digest secret{};secret[0]=132;
    auto send=[&](Id t){
        reaction::Key k;reaction::Witness w;
        Check(reaction::Decode(secret,reaction::Encode(secret,key,owner),k,w)&&k==key,"the exact shooter's wound decodes");
        book->Peer(k,w,t);
    };
    book->Wound(key,!hostOrigin,90,generation,50,{},0,settled,true);book->Settled(key,true);
    send(settled);send(settled+1);
    ControlRead control{Control::Solo,r238_tests::announce};r238_tests::Game game{victim,owner.symbol};
    reaction::Playback play{};draw::Evidence recorded{};unsigned offers{};
    auto script=[&](Id now,Id frame){
        book->Present(key.scope,now,[&](const reaction::Row& row){
            recorded=row.draw;
            play=reaction::PresentLayer(row,victim,now,6.f,game,[]{return true;},[&]{return control;},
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
    owner.endTick=421587890;send(close);send(close+1);script(close,27184);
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
    owner.endTick=owner.firstTick+16;book->Peer(second,owner,1060);
    access={Control::PhysicalPair,11316190009178110787ULL};step(second,1064);
    Check(result.state==Presentation::Yielded&&!game.fades,"a live physical grab preempts the grace period without a write");
    auto stale=second;++stale.serial;owner.endTick=0;
    book->Wound(stale,false,11,19,55,{},0,1100,true);book->Settled(stale,true);book->Peer(stale,owner,1300);step(stale,1300);
    Check(result.state==Presentation::Unavailable&&game.starts==2,"a late witness cannot start on an old wound");
    auto blood=stale;++blood.serial;book->Wound(blood,false,11,19,55,{},0,1400,true);book->Settled(blood,true);
    step(blood,1416);Check(game.starts==2&&!game.fades,"a blood-only contact has no reaction or movement write");
}
inline void Run(){
    const auto saved=player::NR_StockProgramEnd;const auto caller=player::NR_ProgramCaller.exchange(reinterpret_cast<Id>(&NR_TestEndReturn));
    player::NR_StockProgramEnd=&End;
    for(bool host:{false,true})for(bool finalized:{false,true})Replay(host,finalized);
    Boundaries();
    player::NR_StockProgramEnd=saved;player::NR_ProgramCaller=caller;
    std::puts("PASS r286 scoped gunshot reaches a completed observer draw after early END, both roles and occupied controls");
}
}
