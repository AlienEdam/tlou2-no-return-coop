#pragma once
#include "../src/player_shot_events.hpp"
#include "../src/player_shot_sound.hpp"
#include <stdexcept>
namespace player_shot_sound_tests {
namespace gun=standalone::player_shot_sound;
namespace shot=standalone::player_shots;
inline void Run(){
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    constexpr gun::Id beretta=0xf5363301a2ac71a0ULL,npc=0x077e5be855a581d0ULL,
        suppressed=0x4dde5999c20a9af1ULL,quietNpc=0xddbee004d0a8fa81ULL,vepr=0x9ce8a54c948b7081ULL;
    check(gun::DischargeSite(0x118457b)&&gun::DischargeSite(0x118487e)&&!gun::DischargeSite(0x1184570)&&
          gun::KeepConstructor(0x1184570,17)&&gun::KeepConstructor(0x1184873,17)&&gun::KeepConstructor(42,beretta)&&
          !gun::KeepConstructor(42,17)&&gun::Named(beretta)&&gun::Named(suppressed)&&!gun::Named(17),
          "both discharges and named alternate constructors retain the original cue");
    const auto loud=gun::For(beretta),quiet=gun::For(suppressed);
    check(gun::ListenerCue(beretta)&&gun::ListenerCue(suppressed)&&gun::ListenerCue(0x37135f011e5da9dcULL)&&
          !gun::ListenerCue(npc)&&!gun::ListenerCue(0xab328fc9f631540fULL)&&!gun::ListenerCue(17),
          "partner first-person mix yields to its owner spatial cue; stock NPC or buddy spatial audio remains eligible");
    check(loud.cue[0]==npc&&loud.Has(beretta)&&quiet.cue[0]==quietNpc&&quiet.Has(suppressed)&&
          !quiet.Has(npc)&&!quiet.Has(beretta)&&!loud.Has(quietNpc)&&!gun::SameCue(beretta,suppressed),
          "the pistol preserves its suppressed or unsuppressed bank");
    check(gun::SameCue(beretta,npc)&&gun::For(vepr).cue[0]==0x87805aaa90c4fcdfULL&&gun::For(17).count==1,
          "retail alternate bank and original-only authenticated cue");
    for(const auto local:{gun::Ptr{1},gun::Ptr{2}}){
        const auto remote=gun::Ptr{3}-local;
        const auto holder=[&](gun::Ptr item){return item==10?local:item==20?remote:item==30?gun::Ptr{3}:gun::Ptr{};};
        auto resolve=[&](gun::Ptr a,gun::Ptr b){return gun::Shooter(a,b,local,remote,holder);};
        check(resolve(10,0).actor==local&&resolve(10,local).gun==10&&resolve(local,10).gun==10&&
              resolve(20,0).actor==remote&&resolve(0,remote).actor==remote,"both perspectives resolve gun-bound and direct owner descriptors");
        check(!resolve(10,remote).actor&&!resolve(local,20).actor&&!resolve(30,local).actor&&
              !resolve(30,0).actor&&!resolve(0,0).actor,"conflicting or unrelated ownership cannot originate a player gunshot");
    }
    struct Origin {int bind{};std::uint64_t binding{};bool Same(const Origin& o)const{return bind==o.bind;}};
    struct Local {Origin context;int shooter;shot::Event event;std::uint64_t at;bool pairedSource{};};
    struct Point {Origin context;int shooter;gun::Point point;std::uint64_t at;};
    Local source{{1,7},4,{},1000};
    source.event.origin=1;source.event.start={1,2,3};
    const auto fallback=source;
    const std::array<Point,6> candidates{{
        {{1,7},5,{9,0,0},1000},{{2,7},4,{8,0,0},1000},{{1,8},4,{7,0,0},1000},
        {{1,7},4,{6,0,0},1029},{{1,7},4,{4,0,0},978},{{1,7},4,{5,0,0},1005}}};
    gun::MatchMuzzle(source,candidates);
    check(source.event.start==gun::Point{5,0,0}&&source.event.origin==2,"the nearest muzzle across either callback order belongs to this body and binding");
    source=fallback;gun::MatchMuzzle(source,std::span<const Point>(candidates).first(4));
    check(source.event.start==fallback.event.start&&source.event.origin==1,"a late or unrelated muzzle preserves the gun locator");
    check(!gun::SourceExpired(1001,1000)&&!gun::SourceExpired(1000,1350)&&gun::SourceExpired(1000,1351),
          "a newly posted sample survives a frame timestamp taken before its capture");
    source.event.cue=beretta;source.event.nativeDischarge=true;
    auto second=source;second.at+=3;
    std::array<Local,2> rapid{source,second};
    auto general=source;general.at=1002;general.event.nativeDischarge=false;
    check(gun::MergeSources(rapid,general)&&rapid[1].pairedSource&&!rapid[0].pairedSource&&
          gun::MergeSources(rapid,general)&&rapid[0].pairedSource&&!gun::MergeSources(rapid,general),
          "overlapping stock notifications pair once per physical shot even in reverse time order");

    shot::SoundAttempt attempt{};unsigned issues{},queries{};gun::State live=gun::State::Pending;
    auto checked=[&](gun::Ptr entry,unsigned gen){++queries;check(entry==481&&gen==7,"poll only the originally returned process");return live;};
    auto pending=[&](gun::Id id,bool attached,gun::Ptr& entry,unsigned& generation){
        ++issues;check(id==npc&&!attached,"the first sound is spatialized at the muzzle");entry=481;generation=7;return gun::State::Pending;
    };
    check(!gun::Advance(loud,attempt,checked,pending)&&!gun::Advance(loud,attempt,checked,pending)&&issues==1&&queries==1,
          "an unresolved sound does not issue again while waiting for its bank");
    live=gun::State::Ready;
    check(gun::Advance(loud,attempt,checked,pending)&&issues==1&&queries==2,"a ready pending process completes the shot once");
    attempt={};issues=0;queries=0;live=gun::State::Failed;
    check(!gun::Advance(loud,attempt,checked,pending),"stock sound can be pending at send time");
    auto next=[&](gun::Id sid,bool attached,gun::Ptr&,unsigned&){
        ++issues;check(!attached&&sid==loud.cue[1],"expired process advances to the next correct world-space bank");return gun::State::Ready;
    };
    check(!gun::Advance(loud,attempt,checked,next)&&issues==1&&queries==1&&attempt.bank==loud.Size(),
          "retiring an accepted sound never starts another bank");
    attempt={};issues=queries=0;
    check(!gun::Advance(loud,attempt,checked,pending,false)&&gun::Advance(loud,attempt,checked,next,false)&&
          issues==2&&queries==1,"unnumbered playback keeps the original retry after a lost process");
    for(const auto cue:{0x0eb01351acc125e3ULL,0x5558c6b83b1f0042ULL}){
        const auto legacy=nr_feedback::ThirdPersonShot(cue);
        check(legacy!=cue&&gun::ReplicaCue(cue,false)==legacy&&gun::For(cue,false).cue[0]==legacy&&
              gun::ReplicaCue(cue,true)==cue&&gun::For(cue,true).cue[0]==cue,"legacy and numbered bank order");
    }
    rapid={source,second};rapid[0].event.objectId=71;rapid[1].event.objectId=72;
    general.event.objectId=71;
    check(gun::MergeSources(rapid,general)&&rapid[0].pairedSource&&!rapid[1].pairedSource,
          "a second stock route stays with its owner even when another shot was closer");
    general.event.objectId=73;
    check(!gun::MergeSources(rapid,general),"do not merge two known discharges");
    std::puts("PASS r749 unnumbered bank and retry behavior, separate numbered stock descriptors");
    attempt={};issues=0;
    const auto only=gun::For(17);
    auto fallbackBank=[&](gun::Id sid,bool attached,gun::Ptr&,unsigned&){++issues;check(sid==17,"untabled native cue preserves identity");return attached?gun::State::Ready:gun::State::Failed;};
    check(gun::Advance(only,attempt,checked,fallbackBank)&&issues==2,"original-only cue retries on the remote emitter after the world bank refuses");
    for(const auto sourceCue:{0x0eb01351acc125e3ULL,0x7f78ccea55960a84ULL}){
        const auto glock=gun::For(sourceCue);
        const auto other=sourceCue==0x0eb01351acc125e3ULL?npc:0x3190f7dadbaf65e1ULL;
        check(glock.fallback==other&&!gun::SameCue(sourceCue,other),"available observer pistol preserves suppressor choice without conflating gun ownership");
        attempt={};queries=issues=0;live=gun::State::Pending;
        auto residentBeretta=[&](gun::Id sid,bool attached,gun::Ptr& entry,unsigned& generation){
            if(issues==0){check(glock.Has(sid)&&!attached,"Jesse first uses his own spatial Glock bank");++issues;entry=481;generation=7;return gun::State::Pending;}
            const auto current=issues++;
            if(sid==other){check(current==glock.count*2&&!attached,"all own world and attached banks precede the fallback");return gun::State::Ready;}
            check(glock.Has(sid)&&attached==(current>=glock.count),"each exact bank uses the intended remote origin");return gun::State::Failed;
        };
        check(!gun::Advance(glock,attempt,checked,residentBeretta)&&!gun::Advance(glock,attempt,checked,residentBeretta)&&
              issues==1&&queries==1&&!glock.UsedFallback(attempt.bank),"pending Glock audio never issues the fallback");
        live=gun::State::Failed;
        check(!gun::Advance(glock,attempt,checked,residentBeretta)&&issues==1&&attempt.bank==glock.Size(),
              "an accepted Glock cannot fall back on a lost handle");
        attempt={};issues=0;
        auto refusedGlock=[&](gun::Id sid,bool attached,gun::Ptr&,unsigned&){
            ++issues;check(sid==other||glock.Has(sid),"only the authored bank or its spare");
            return sid==other&&!attached?gun::State::Ready:gun::State::Failed;
        };
        check(gun::Advance(glock,attempt,checked,refusedGlock)&&issues==glock.count*2+1&&glock.UsedFallback(attempt.bank),
              "Jesse is audible on an observer with only the matching loud or suppressed Beretta bank");
    }
    attempt={};issues=0;
    const auto dry=gun::For(0x0eb01351acc125e3ULL);
    const auto refused=[&](gun::Id,bool,gun::Ptr&,unsigned&){++issues;return gun::State::Failed;};
    for(unsigned frame=0;frame<20;++frame)check(!gun::Advance(dry,attempt,checked,refused),"all banks refused the shot");
    check(issues==dry.Size()&&attempt.bank==dry.Size()&&!attempt.entry,
          "an exhausted plan is terminal across the full packet lifetime and never repeats a refused native call");
}
}
