// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/camera_history_writer.hpp"
#include "../src/camera_observers.hpp"

namespace camera_history_tests {
namespace h=standalone::camera_history;
namespace imp=standalone::impact;
namespace cam=standalone::r26_melee_camera;
namespace fc=finisher_camera_tests;
using h::Id;
using h::Kind;
using h::Event;
using imp::Site;
struct Link {unsigned run=4,encounter=1;bool host{};};
struct Move {Id episode=233,serial=234,name=700,hostId=10,guestId=11,spawner=3,ordinal=2;bool ended{};};
#include "camera_decision_checks.inl"
inline void Decisions(fc::native::State& actors){
    fc::Sample s{};fc::sample=&s;
    const auto stock=cam::nativeSet;cam::nativeSet=&fc::Stock;
    const auto was=standalone::guest_combat::activeHost.load();
    unsigned cases{};
    for(bool host:{false,true})for(unsigned i=0;i<4;++i)for(unsigned who=0;who<4;++who){
        standalone::guest_combat::activeHost=host;
        const auto player=who==0?actors.partner.address:who==1?actors.host.address:actors.other.address;
        std::array<std::uint8_t,0x120> controller{};
        std::memcpy(controller.data()+0x118,&player,sizeof player);
        const auto source=i==3?reinterpret_cast<Id>(controller.data()):player;
        s.selector=cam::mem::game+(who==3?0x358cda0:cam::MeleeSelector);
        std::array<Id,5> reference{};
        limb_read_tests::Pair tape;
        for(bool record:{false,true}){
            recorder_deadlines::LimbMode modeGuard(record);
            h::enabled=record;
            const auto before=s.calls;SetLastError(163);
            tape.Begin(record);
            h::Stage(Kind::Wire,21,Link{4,1,host},Move{},1000,999);
            auto* result=cam::SelectDirect(&s.screen,fc::File,59,fc::Caller,&s.selector,&s.blend,&s.start,source,i);
            const auto error=GetLastError();
            imp::Cast c{};c.ids={who==0?20ull:10ull,30};c.seats={1,2};c.lives={3,4};c.slots[0]=2;c.generations[0]=4;
            const auto decision=imp::Decide(imp::Role::Attacker,c,c,10,20,false,true);
            for(auto site:{Site::Set,Site::Reset,Site::Lock,Site::Animated,Site::BeforeMix,Site::Contribution,
                           Site::AfterMix,Site::ControllerBefore,Site::ControllerAfter,Site::Hit,Site::Shake,Site::Binding}){
                imp::Row row{};row.site=site;row.cast=c;row.reason=decision;row.skipped=decision==imp::Reason::Partner;
                h::Capture(row,true,site==Site::Hit,site==Site::Reset);
            }
            h::Stage(Kind::Poll,21,Link{4,1,host},Move{},1001,999);
            h::Stage(Kind::Handback,21,Link{4,1,host},Move{},1002,999);
            tape.End(limb_read_tests::Site::Script);
            const std::array<Id,5> got{reinterpret_cast<Id>(result),s.calls-before,error,unsigned(decision),s.selector};
            if(!record)reference=got;
            else Check(std::memcmp(reference.data(),got.data(),sizeof got)==0,"camera return, stock calls, last error, decision and selector identical");
            Check(who?(result==&s.result&&s.calls==before+1&&error==291):(!result&&s.calls==before&&error==163),"stock or skipped");
        }
        ++cases;
    }
    cam::nativeSet=stock;fc::sample=nullptr;standalone::guest_combat::activeHost=was;
#ifdef NR_LIMB_READ_TEST
    auto& totals=limb_read_tests::coverage[unsigned(limb_read_tests::Site::Script)];
    Check(totals.windows==cases&&totals.reads>0,"native read counter exercised");
    std::printf("PASS r743 %u decisions, %u native reads, zero extra, %zu identical decision bytes\n",
        cases,totals.reads,std::size_t(cases)*5*sizeof(Id));
#else
    std::printf("PASS camera history %u matched decisions (counter build required for read totals)\n",cases);
#endif
}
inline void Bounds(){
    h::Queue<8> q;h::Span span;
    Event e{};e.trigger=true;
    for(unsigned i=0;i<8;++i)Check(q.Push(e,100+i),"fill camera queue");
    Check(!q.Push(e,108)&&q.drops==1&&q.Get(0)->at==100,"reject overflow without overwriting");
    Check(!h::Drain(q,span,false,[](const auto&,Id,Id){return false;})&&q.tail==0,"failed write retains all cells");
    Check(h::Drain(q,span,false,[](const auto&,Id,Id){return true;})&&q.tail==8,"retry before reuse");
    q.closed=true;Check(!q.Push(e,111),"closed producer");
    std::printf("PASS camera history bounded to %zu bytes, failed-drain retry, overflow and shutdown\n",sizeof(h::queue));
}
inline void JumpRecord(){
    auto q=std::make_unique<h::Queue<4096>>();h::Span span;h::Jumps jumps;
    bool fail=true;
    const auto shown=[&](Id at,float x,Id scope,bool known=true){
        Event e{};e.kind=Kind::Shown;e.row.tick=at;e.row.scope=scope;e.row.known=known;
        e.row.after={{x,0,0},{0,0,0,1},64,true,true};e.extra.local={0,0,0};e.extra.partner={20,0,0};e.extra.flags=2|4;
        Check(q->Push(e,at),"view row");
    };
    const auto drain=[&](bool ending){return h::Drain(*q,span,ending,[&](const auto&,Id,Id){return !fail;},&jumps);};
    // Ordinary movement, a scene change, a long gap and an unreadable view are not cuts.
    for(Id t=1000;t<3000;t+=16)shown(t,2.f+.002f*float(t-1000)/16.f,7);
    shown(3000,90,8);shown(3600,2,8);shown(3616,60,8,false);shown(3632,2.1f,8);
    fail=false;Check(drain(true)&&!jumps.count&&jumps.text.empty(),"no cut in ordinary play");
    Event setter{};setter.kind=Kind::Setter;setter.row.tick=4990;setter.row.scope=8;Check(q->Push(setter,4990),"setter before the cut");
    shown(4992,2,8);shown(5008,19,8);shown(5024,19,8);shown(5240,19,8);shown(5300,19,8);
    Event trigger{};trigger.trigger=true;trigger.row.tick=5310;Check(q->Push(trigger,5310),"unrelated window");
    fail=true;Check(!drain(true),"window write refused");
    const auto once=jumps.text;
    Check(jumps.count==1&&once.starts_with("{\"jump\":")&&once.find("\"setter\"")!=std::string::npos,"cut keeps the request that preceded it");
    Check(jumps.rows==6&&once.find(",5240,")!=std::string::npos&&once.find(",5300,")==std::string::npos,"bounded rows around the cut");
    fail=false;Check(drain(true)&&jumps.text==once&&jumps.count==1,"retry does not repeat the cut");
    // A smooth move to the partner crosses the distance limit once.
    h::Jumps slow;Id order{};
    for(unsigned i=0;i<40;++i){
        Event e{};e.kind=Kind::Shown;e.order=++order;e.at=e.row.tick=9000+16*i;e.row.scope=8;e.row.known=true;
        e.row.after={{2.f+.5f*float(i),0,0},{0,0,0,1},64,true,true};e.extra.flags=2;slow.Visit(e);
    }
    Check(slow.count==1,"gradual departure from the local player recorded once");
    std::puts("PASS camera jumps kept outside the rolling window, with lead-in, retry and ordinary-play controls");
}
inline void Archive(const std::filesystem::path& folder){
    std::filesystem::create_directories(folder);
    h::enabled=true; // The archive has its own writer after the paired decision probes.
    h::queue.Commit(h::queue.head.load());h::written=0;h::discarded=0;
    unsigned seat{};
    auto add=[&](Id at,Kind k,Site s,bool trigger=false,Id episode=0,bool ended=false){
        Event e{};e.trigger=trigger;e.kind=k;e.release=ended;
        auto& r=e.row;r.tick=at;r.frame=at;r.render=at;r.site=s;r.scope=21+seat;r.room=1;r.run=4;r.host=seat!=0;
        r.direction=1;r.episode=episode;r.wire=episode?episode+1:0;r.seat=trigger?2:1;r.cast.seats={1,2};r.cast.lives={31,41};
        r.manager=88;r.index=0;r.controller=55;r.selector=0x358bd20;
        r.subject=trigger?20:10;r.target=30;r.known=true;r.cast.move=901;r.cast.action=320;r.cast.generation=12;
        if(s==Site::Set){r.skipped=trigger;r.result=trigger?0:55;e.extra.returned=r.result;}
        if(s==Site::Shake||s==Site::Contribution){r.cue=at%10000>=1260?97:96;r.anchor=22;r.request=s==Site::Shake?at:0;}
        if(s==Site::Contribution){e.extra.slot=4;r.parent=333;r.target=400;}
        if(s==Site::BeforeMix)r.request=333;
        if(s==Site::AfterMix)r.parent=333;
        if(k==Kind::Look){e.extra.flags=1;r.result=1;e.extra.pad=123;}
        if(k==Kind::Steer){e.extra.flags=1;r.scale=0.25f;}
        if(k==Kind::Shown||s==Site::AfterMix){
            r.after={{1,2,3},{0,0,0,1},64,true,true};r.stack=r.matches=true;
            e.extra.forward={0,0,1};e.extra.controllerLife=99;e.extra.managerLife=22;
            e.extra.pad=123;e.extra.flags=at%10000==1300?1:0;
        }
        Check(h::queue.Push(e,at),"capture scheduled row");
    };
    for(;seat<2;++seat){
        const Id t=10000*seat;
        add(t+499,Kind::Shown,Site::Render);add(t+500,Kind::Shown,Site::Render);
        h::Flush(folder,false);
        add(t+1000,Kind::Wire,Site::Binding,true,233);
        add(t+1010,Kind::Impact,Site::Binding,true,233);
        add(t+1050,Kind::Impact,Site::Set);add(t+1100,Kind::Impact,Site::Set,true);
        add(t+1150,Kind::Poll,Site::Binding,true,240);
        add(t+1170,Kind::Look,Site::Input);add(t+1180,Kind::Steer,Site::Input);
        add(t+1200,Kind::Impact,Site::Shake);add(t+1201,Kind::Impact,Site::BeforeMix);
        add(t+1202,Kind::Impact,Site::Contribution);add(t+1203,Kind::Impact,Site::AfterMix);
        add(t+1204,Kind::Shown,Site::Render);
        add(t+1260,Kind::Impact,Site::Shake);add(t+1270,Kind::Impact,Site::Contribution);
        add(t+1271,Kind::Impact,Site::AfterMix);
        add(t+1300,Kind::Shown,Site::Render);
        add(t+1400,Kind::Poll,Site::Release,true,240,true);
        add(t+1800,Kind::Wire,Site::Release,true,233,true);
        add(t+1900,Kind::Handback,Site::Release,true,233,true);
        add(t+3400,Kind::Shown,Site::Render);add(t+3401,Kind::Shown,Site::Render);
        h::Flush(folder,false);
    }
    for(unsigned i=0;i<40000;++i){
        add(20000+i,Kind::Shown,Site::Render);
        if(i%2048==0)h::Flush(folder,false);
    }
    h::Flush(folder,true);
    Check(h::finished&&h::queue.head==h::queue.tail&&!h::queue.drops&&!h::errors,"all history drained");
    std::puts("PASS camera history two directions, overlapping windows, lead-in, handback, death and 40000 later views");
}
struct SavedCase {
    unsigned host{},partner{},site{},skip{},target{};
    Id tick{},serial{};
};
inline std::vector<SavedCase> casesFromPlay;
inline std::array<std::vector<Id>,2> decisions;
inline void Replay(fc::native::State& actors){
    namespace locks=partner_melee_camera_tests;
    namespace ev=standalone::melee_camera_events;
    const auto savedHost=standalone::guest_combat::activeHost.load();
    const auto savedSet=cam::nativeSet;
    fc::Sample sample{};fc::sample=&sample;cam::nativeSet=&fc::Stock;
    sample.selector=cam::mem::game+cam::MeleeSelector;
    Check(cam::remoteUpdates.Prepare(),"camera test scope");
    limb_read_tests::Pair reads;
    for(const auto& c:casesFromPlay){
        standalone::guest_combat::activeHost=c.host!=0;
        auto& actor=c.partner?actors.partner:actors.host;
        locks::Event lock;
        lock.Pair(&actor,c.target?&actors.npc:nullptr);
        for(bool tracing:{false,true}){
            recorder_deadlines::LimbMode modeGuard(tracing);
            h::enabled=tracing;
            const auto before=sample.calls;
            struct Call {fc::Sample& sample;unsigned site;void* result{};};
            Call call{sample,c.site};
            reads.Begin(tracing);
            SetLastError(163);bool blocked{};
            if(c.site<2){
                cam::Request request{actor.address,cam::CameraPartner(actor.address)};SetLastError(163);
                cam::remoteUpdates.Within(&request,[](void* arg){
                    auto& x=*static_cast<Call*>(arg);auto& s=x.sample;
                    x.result=(x.site?cam::Select<true>:cam::Select<false>)(&s.screen,fc::File,59,fc::Caller,&s.selector,&s.blend,&s.start);
                },&call);
                blocked=!call.result;
            }else if(c.site==2){
                call.result=cam::SelectDirect(&sample.screen,fc::File,59,fc::Caller,&sample.selector,
                    &sample.blend,&sample.start,actor.address,0);
                blocked=!call.result;
            }else{
                blocked=locks::cam::PartnerOwns(lock.Current(),locks::cam::Role::Attacker);
                auto note=ev::Script(actor.id,{actor.id,c.target?actors.npc.id:0});
                note.action=lock.vm.reg[10];note.eventRow=lock.vm.reg[11];note.tested=1;
                ev::Finish(note,blocked);
            }
            const auto error=GetLastError();
            reads.End(limb_read_tests::Site::Dispatch);
            Check(blocked==(c.skip!=0),"camera decisions agree with retained role and result");
            auto& out=decisions[unsigned(tracing)];
            out.insert(out.end(),{c.tick,c.serial,Id(blocked),Id(sample.calls-before),Id(error),Id(call.result==&sample.result)});
        }
    }
    cam::remoteUpdates.Close();cam::nativeSet=savedSet;fc::sample=nullptr;
    standalone::guest_combat::activeHost=savedHost;
}
inline void Saved(const std::filesystem::path& folder){
    std::ifstream file(folder/"roles.txt");
    SavedCase c{};
    while(file>>c.host>>c.partner>>c.site>>c.skip>>c.target>>c.tick>>c.serial)casesFromPlay.push_back(c);
    if(casesFromPlay.empty())return;
    fc::native::NativeBoundary(&Replay);
    for(unsigned i=0;i<2;++i){
        std::ofstream stream(folder/(i?"on.bin":"off.bin"),std::ios::binary);
        stream.write(reinterpret_cast<const char*>(decisions[i].data()),std::streamsize(decisions[i].size()*sizeof(Id)));
        Check(stream.good(),"camera decision bytes");
    }
    Check(decisions[0]==decisions[1],"on/off saved gameplay bytes");
#ifdef NR_LIMB_READ_TEST
    auto& count=limb_read_tests::coverage[unsigned(limb_read_tests::Site::Dispatch)];
    Check(count.windows==casesFromPlay.size()&&count.reads>0,"saved decision read coverage");
    std::printf("PASS camera saved role replay %u decisions, %u counted reads, zero extra, %zu identical bytes\n",
        count.windows,count.reads,decisions[0].size()*sizeof(Id));
#else
    std::puts("PASS camera saved role replay on both seats");
#endif
}

inline void Run(const char* folder){
    const auto before=h::enabled;
    Bounds();JumpRecord();fc::native::NativeBoundary(&Decisions);
    OwnerBindings();
    fc::native::NativeBoundary(&Rescue);
    fc::native::NativeBoundary(&Selections);
    if(folder){
        std::filesystem::create_directories(folder);
        std::ofstream file(std::filesystem::path(folder)/"selections.txt");
        for(const auto& e:selectionRows)h::Encode(file,e);
        Check(file.good(),"wrapper camera rows written");
    }
    if(folder){Saved(folder);Archive(folder);}
    h::enabled=before;
}
}
