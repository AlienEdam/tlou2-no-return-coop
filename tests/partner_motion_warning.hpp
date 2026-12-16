// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <chrono>
#include "tw_root_commit.hpp"
#include "../src/partner_post_anim_velocity.hpp"

namespace movement_warning_tests {
namespace warn=standalone::motion_warning;
namespace tr=standalone::partner_input;
namespace gate=standalone::post_anim_velocity;
namespace live=standalone::partner_collision::native;
namespace mem=native_join::native;
inline void Check(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
inline void Admission(){
    using Vec=gate::Vector;
    static std::array<mem::Handle,2> seats;
    static std::uintptr_t slots[2][2]{};
    static std::array<unsigned char,0x5100> body[2]{};
    static std::array<unsigned char,0x600> control[2]{};
    static std::array<unsigned char,0xc00> table{};
    const auto oldGame=mem::game;
    mem::game=reinterpret_cast<uintptr_t>(seats.data())-0x41227b0;
    const auto set=[](auto& bytes,size_t at,auto v){std::memcpy(bytes.data()+at,&v,sizeof(v));};
    set(table,0xb30,mem::game+0xda7960);
    for(unsigned i=0;i<2;++i){
        slots[i][1]=reinterpret_cast<uintptr_t>(body[i].data());
        seats[i]={reinterpret_cast<uintptr_t>(slots[i]),i+3,0};
        set(body[i],0,reinterpret_cast<uintptr_t>(table.data()));
        set(body[i],0x94,seats[i].generation);
        set(body[i],0x50c0,reinterpret_cast<uintptr_t>(control[i].data()));
        set(control[i],0,mem::game+live::ControllerTable);
        set(control[i],0xb0,seats[i].slot);set(control[i],0xb8,seats[i].generation);
    }
    const auto c=reinterpret_cast<uintptr_t>(control[1].data());
    struct Lease {mem::Handle local,partner;unsigned ticket;struct Place{unsigned start;}place;};
    struct Session {unsigned ticket;};
    static Lease lease{seats[0],seats[1],15,{1}};
    static Session session{15};
    static unsigned checks{},flip{},assigns{},originals{},copies{};
    static Vec velocity{1,2,3,4};
    gate::ownsPartnerController=[](uintptr_t controller){
        if(++checks==flip){
            ++seats[1].generation;lease.partner=seats[1];
            std::memcpy(body[1].data()+0x94,&seats[1].generation,4);
            std::memcpy(control[1].data()+0xb8,&seats[1].generation,4);
        }
        gate::proof={live::LiveOwner(controller,[](uintptr_t a){
            return live::ActivePartner(a,&lease,&session,[]{return true;},[]{return true;});
        }),17,23};
        return gate::proof.owner.actor!=0;
    };
    gate::assign=[](uintptr_t,const Vec* v){velocity=*v;++assigns;};
    gate::adjust=[](uintptr_t,const Vec* v){velocity=*v;++originals;};
    tr::enabled=true;
    tr::Life id{1,2,3,4,seats[1].slot,seats[1].generation,slots[1][1],c};
    tr::Bind(id);
    const float bad=std::bit_cast<float>(0xffc00000u);
    const Vec invalid{bad,bad,bad,bad},healthy{1,2,3,4};
    const auto oldCapture=tr::capturePackets;
    tr::capturePackets=[](tr::Bytes&,const tr::Sample&){
        Check(assigns&&velocity==Vec{},"history ran before setter");++copies;
    };
    tr::frameNumber=71662;
    gate::Update(c,&invalid,0xa9ab5d);
    Check(assigns==1&&copies==1&&velocity==Vec{},"ordinary identity or deferred copy");
    ++tr::frameNumber;
    gate::Update(c,&invalid,0xba859c);
    Check(assigns==2&&velocity==Vec{}&&!originals,"landing did not preserve stop");
    tr::capturePackets=oldCapture;
    const auto clears=[](){
        unsigned n=0;
        for(auto& slot:tr::history[unsigned(tr::Stage::CollisionStore)].rows)if(slot.row.field==0xde7ab9){
            ++n;std::ostringstream out;tr::JsonRow(out,tr::Stage::CollisionStore,slot.row);
            Check(out.str().find("predicted clear")!=std::string::npos,"clear mislabeled");
        }
        return n;
    };
    Check(!clears(),"ordinary or landing marked a clear");
    gate::Update(c,&healthy,0xde7ab0);
    Check(clears()==1&&velocity==healthy,"healthy jump clear");
    gate::Update(c,&invalid,0xde7ab0);
    Check(clears()==2&&velocity==Vec{},"stopped jump clear");
    const auto before=assigns;
    gate::Update(reinterpret_cast<uintptr_t>(control[0].data()),&invalid);
    ++seats[1].generation;gate::Update(c,&invalid,0xba859c);--seats[1].generation;
    set(control[1],0xb8,98u);gate::Update(c,&invalid);set(control[1],0xb8,seats[1].generation);
    set(control[1],0,uintptr_t{});gate::Update(c,&invalid);set(control[1],0,mem::game+live::ControllerTable);
    const auto admitted=[&]{return live::WarningOwner(c,slots[1][1],seats[1],slots[0][1]);};
    Check(admitted(),"valid warning owner rejected");
    set(body[0],0x50c0,c);gate::Update(c,&invalid);
    Check(!admitted(),"physical alias admitted to warning");
    set(body[0],0x50c0,uintptr_t{});Check(!admitted(),"missing physical controller");
    set(body[0],0x50c0,reinterpret_cast<uintptr_t>(control[0].data()));
    ++session.ticket;gate::Update(c,&invalid);--session.ticket;
    flip=checks+2;gate::Update(c,&invalid,0xba859c);
    Check(assigns==before&&originals==8&&checks==flip,"physical, stale, type or reused generation admitted");
    tr::Bind({});mem::game=oldGame;
    std::cout<<"PASS r540 persistent controller, live seats, generation switch, deferred history and single predicted jump clear\n";
}
inline void ReplaySamples(){
    using namespace warn;
    Replay replay{};
    ReplayDraw d{{4,5,6,7,1},8,9,10,11,1,{100,0}};
    const auto evaluate=[&](const auto& words){
        return RootClips(words,unsigned(std::size(words)),[](const unsigned*,float&){return false;},
            replay,[](Id operand,bool capture){
                const auto base=capture?10u:20u;
                return operand==base?0:operand==base+1?1:-1;
            });
    };
    const unsigned older[]{0x20003,2,0x60007,0,33,0,0,0x3f400000,0x40022,0,10,0,
                           0x40021,0,20,0,0x20004,0};
    const unsigned fresh[]{0x20003,2,0x60007,0,11,0,0,0x3e800000,0x60007,0,22,0,1,0x3f000000,
        0x60008,0,1,0,1,0x3e800000,0x40022,0,11,0,0x40021,0,21,0,0x40021,1,20,0,
        0x60008,0,1,0,1,0x3f000000,0x20004,0};
    unsigned repeat[]{0x20003,2,0x40021,0,21,0,0x40021,1,20,0,0x60008,0,1,0,1,0x3f000000,0x20004,0};
    const auto verify=[](Clips c,float old){
        Check(c.count==3&&!c.partial,"two-store replay incomplete");
        const auto& a=c.clip[2];const auto& b=c.clip[1];const auto& z=c.clip[0];
        Check(a.asset==11&&a.phase==.25f&&a.weight==.75f*(1-old)&&a.store==2&&a.sample==120&&
              b.asset==22&&b.phase==.5f&&b.weight==.25f*(1-old)&&b.store==2&&
              z.asset==33&&z.phase==.75f&&z.weight==old&&z.store==1&&z.sample==100,"wrong pose contribution");
    };
    replay.Advance(d,0);Check(evaluate(older).count==1,"first capture");
    ++d.key.frame;++d.serial;d.time[1]=120;replay.Advance(d,1);verify(evaluate(fresh),.5f);
    ++d.key.frame;++d.serial;replay.Advance(d,2);verify(evaluate(repeat),.5f);
    repeat[15]=0x3e800000;verify(evaluate(repeat),.25f);
    const auto saved=replay;
    for(unsigned i=0;i<9;++i){
        replay=saved;auto next=d;++next.serial;++next.key.frame;
        switch(i){
        case 0:++next.owner;break;case 1:++next.rig;break;case 2:++next.key.actor;break;
        case 3:++next.key.life;break;case 4:++next.resource;break;case 5:++next.key.generation;break;
        case 6:++next.epoch;break;case 7:++next.serial;break;
        }
        Check(!replay.Advance(next,i==8?0:d.serial),"phase history survived reset");
        const auto missing=evaluate(repeat);
        Check(!missing.count&&missing.partial,"reused unconfirmed pose");
    }
    replay=saved;++d.serial;++d.time[0];replay.Advance(d,3);
    const auto partial=evaluate(fresh);
    Check(partial.partial&&partial.count==2&&partial.clip[0].weight==.125f&&partial.clip[1].weight==.375f,
          "missing capture credited an unrelated slot");
    const unsigned empty[]{0x20003,1,0x2000d,0,0x20004,0};
    Frame r{};ProgramSample(r,evaluate(empty),0);
    std::ostringstream out;Encode(out,r,"final");
    Check(out.str().find("\"clipStatus\":\"empty\",\"clips\":[]")!=std::string::npos,"unmarked empty clips");
    std::cout<<"PASS r540 fresh and repeated replay weights, missing stores, identity breaks and explicit empty clips\n";
}
inline void WarningWake(const std::filesystem::path& dir){
    tr::enabled=true;tr::prefix=dir/"wake";
    static std::binary_semaphore published{0};
    static std::atomic<bool> once{};
    once=false;
    tr::Writer writer([]{
        if(once.exchange(true))return;
        tr::Sample hit{};hit.epoch=91;hit.order=92;hit.bad=7;
        tr::Save({},tr::Stage::MotionInput,hit,true,93,0);
        published.release();
    });
    Check(bool(writer.spool),"warning wake writer");
    // Wake with no incident. Publish in the writer immediately before its ready scan.
    warn::wake.release();
    Check(published.try_acquire_for(std::chrono::seconds(5)),"warning wake missed");
    tr::Writer::Drain();
    Check(writer.spool->journalFlushes==1&&std::filesystem::exists(dir/"wake.92.json"),"incident not flushed");
    std::cout<<"PASS r540 incident arriving during warning wake flushed with its ready job\n";
}
extern "C" {
    void NrVelocityAdjust(gate::Controller,const gate::Vector*);
    void NrVelocitySet(gate::Controller,const gate::Vector*);
    void NrVelocitySelected(float,gate::Controller,gate::Controller);
    extern void* NrVelocityTargets[7];
}
inline void Operations(){
    using namespace warn;
    static std::array<unsigned char,0x600> body{};
    const auto c=reinterpret_cast<uintptr_t>(body.data());
    const auto old1=NrVelocityTargets[1],old2=NrVelocityTargets[2];
    gate::ownsPartnerController=[](uintptr_t){return true;};
    gate::assign=NrVelocitySet;
    gate::Stock set=[](uintptr_t address,const Vec* v){std::memcpy(reinterpret_cast<void*>(address+0x5a0),v,sizeof(Vec));};
    gate::Stock adjust=[](uintptr_t address,const Vec* v){
        NrVelocitySelected(.016f,0,0);
        std::memcpy(reinterpret_cast<void*>(address+0x5a0),v,sizeof(Vec));
        if((*v)[0]==13)++tr::frameNumber;
    };
    NrVelocityTargets[1]=reinterpret_cast<void*>(set);NrVelocityTargets[2]=reinterpret_cast<void*>(adjust);
    tr::Bind({1,2,3,4,5,6,7,c});
    const Vec healthy{3,2,1,0},bad{NAN,0,0,0},plain{8,0,0,0},late{13,0,0,0};
    for(bool stopFirst:{true,false}){
        ++tr::frameNumber;
        const auto key=tr::KeyFor(tr::Controller(c));Begin(key,1,5,7);
        NrVelocityAdjust(c,stopFirst?&bad:&healthy);
        NrVelocityAdjust(c,stopFirst?&healthy:&bad);
        NrVelocitySet(c,&plain);
        const auto& ops=current.operations;
        const auto& ok=ops[stopFirst];const auto& stop=ops[!stopFirst];
        Check(current.operationCount==3&&current.conversions==2&&ok.method==2&&ok.physics==.016f&&
              (ok.present&Physics)&&ok.delta==healthy&&ok.velocityOut==healthy&&stop.method==1&&
              (stop.flags&Stopped)&&!(stop.present&Physics)&&std::isnan(stop.delta[0])&&stop.velocityOut==Vec{}&&
              (ops[2].flags&IndependentSet)&&ops[2].velocityIn==ops[1].velocityOut&&ops[2].velocityOut==plain&&
              !(ops[2].present&(Physics|Conversion)),"mixed velocity operations");
        std::ostringstream json;Encode(json,current,"final");
        Check(json.str().find("\"operations\":[{")!=std::string::npos&&
              json.str().find("\"method\":2")!=std::string::npos,"lost operation in warning");
        NrVelocityAdjust(c,&late);Check(current.operationCount==3,"late velocity crossed tick");
        auto next=key;++next.frame;Begin(next,1,5,8);
        Edit(key,[](Frame&){Check(false,"late job accepted");});
        const auto first=StartJob(current,{next,.01f}),second=StartJob(current,{next,.02f});
        Check((current.present&JobClock)&&current.animationSeconds==.01f,"clock from later job");
        Desired(current,{},Pose{2},second);Step(current,Pose{.1f},first);
        Check(!(current.present&Target)&&(current.present&Result)&&(current.flags&ExtraJob),"cross-job target");
        Operation op{};op.method=1;op.flags=Stopped;op.caller=0xba859c;Commit(current,op);
        for(int i=0;i<4;++i)Commit(current,Operation{});
        Check(current.operationCount==4&&(current.operations[0].flags&Landing)&&(current.flags&Overflow),"operation cap");
    }
    NrVelocityTargets[1]=old1;NrVelocityTargets[2]=old2;tr::Bind({});
    std::cout<<"PASS r540 independent conversion and setter rows, both stop orders, job identity and late return\n";
}
inline void CacheOutcomes(){
    using namespace warn;
    namespace rc=standalone::tw_player_root_commit;
    tw_root_commit_tests::Fixture f;
    const auto actor=tw_root_commit_tests::Address(f.actor);
    tr::Bind({1,2,3,4,f.seats[1].slot,f.generation,actor,91});
    const auto start=[&]{
        ++tr::frameNumber;Begin(tr::KeyFor(tr::Actor(actor)),1,f.seats[1].slot,8);
    };
    const native_join::Body want{{2,3,4,1,0,0,0,1}},other{{7,8,9,1,0,0,0,1}};
    Check(f.Authorize(want),"cache test frame");
    start();FinishPlacement(current,"held");
    Check((current.flags&PlacementRefused)&&!current.cacheOutcome,"placement counted as cache block");
    start();f.Commit();Check(current.cacheOutcome==CacheSame,"same cache pose");
    start();f.held=true;f.Commit();f.held=false;
    Check(current.cacheOutcome==CacheRejected,"rejected cache");
    start();AcquireSRWLockExclusive(&rc::admissionLock);f.Commit();ReleaseSRWLockExclusive(&rc::admissionLock);
    Check(current.cacheOutcome==CacheBusy,"busy cache");
    start();f.Compete(other);f.Commit();Check(current.cacheOutcome==CacheCorrected,"corrected cache");
    start();++rc::networkSetDepth;f.Commit();--rc::networkSetDepth;
    Check(current.cacheOutcome==CacheOwn,"own cache");
    start();f.handleSlot[1]=0;f.Commit();
    Check(current.cacheOutcome==CacheBlocked&&!(current.flags&PlacementRefused),"cache counted as placement");
    tr::Bind({});
    std::cout<<"PASS r540 separate placement, blocked, busy, rejected, unchanged, corrected and own cache outcomes\n";
}
inline void Run(){
    using namespace warn;
    const auto dir=std::filesystem::temp_directory_path()/("movement-warning-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(dir);
    ReplaySamples();WarningWake(dir);tr::prefix=dir/"partner";
    {
        // The aggregate runner may already have exercised the launch cap.
        tr::recordRequests=0;
        for(auto& cell:tr::histories)cell.store({});
        tr::Writer writer;
        Check(bool(writer.spool),"motion writer unavailable");
        Admission();
        Key k{100,4,61,71,0};
        const unsigned program[]{0x60007,0,21,0,0,0x3f000000,0x60007,0,42,0,1,0x3f800000,
                                 0x60008,0,1,0,1,0x3e800000};
        const auto row=[&](float x,bool pair=false,Id jumps=0){
            ++k.frame;Begin(k,19,31,k.frame*16);
            const auto clips=RootClips(program,18,[](const unsigned*,float&){return false;});
            Edit(k,[&](Frame& r){
                warn::Network(r,k.frame/2,r.tick-5,jumps,false,pair,false);
                ProgramSample(r,clips,1.f);
                Pose target{float(k.frame),0,0,1};const auto job=StartJob(r);Desired(r,{},target,job);
                Step(r,Pose{x,0,0,1},job);
            });
        };
        unsigned masked[]{0x60007,0,21,0,0,0x3f000000,0x60007,0,42,0,1,0x3f800000,
                          0xc0009,0,1,0,1,0,0,0,0,0,0,0};
        const auto maskedClips=RootClips(masked,24,[](const unsigned*,float& fraction){fraction=.25f;return true;});
        Check(maskedClips.count==2&&maskedClips.clip[0].weight==.25f&&
            RootClips(masked,24,[](const unsigned*,float&){return false;}).partial,"root feather or missing marker");
        constexpr unsigned iterations=20000;
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<iterations;++i)row(.05f);
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        Check(!reserved&&current.roots.count==2&&current.roots.clip[0].weight==.25f&&
            current.roots.clip[1].previousWeight==.75f&&current.previous[0]==float(k.frame-1),"ordinary trace or root phases");
        std::cout<<"r540 warning fixture us/update "<<us/iterations<<" over "<<iterations<<" updates\n";
        const auto triggerStart=std::chrono::steady_clock::now();
        row(4,true,1);
        const auto triggerUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-triggerStart).count();
        std::cout<<"r540 warning prefix us "<<triggerUs<<" frame bytes "<<sizeof(Frame)<<" reserved bytes "<<sizeof(windows)+sizeof(history)<<'\n';
        Check(reserved==1&&windows[0].count==129&&(current.flags&Teleport)&&
            (current.flags&PairChange)&&(current.flags&Repeated),"spawn prefix and markers");
        row(.14f,false,1);row(-.16f,false,1);row(.19f,false,1);row(-.21f,false,1);
        Check(reserved==2&&current.reversals==3&&current.reason==Reversing,"sustained reversal after teleport");
        for(unsigned i=0;i<35;++i)row(.01f,false,1);
        Check(windows[1].tail==33&&windows[1].completion[32].key.frame==iterations+37,"tail length");
        row(INFINITY);Check(reserved==2&&(current.reason&Invalid),"life cap");
        ++k.life;row(.18f);row(-.19f);row(.21f);++k.actor;row(-.22f);
        Check((current.flags&Relocated)&&!current.reversals&&used==128,"relocation continuity");
        k.frame+=2;row(.25f);Check((current.flags&Gap)&&!current.reversals,"gap");
        row(NAN);Check(reserved==3&&current.reason==Invalid,"first nonfinite");
        auto foreign=k;++foreign.actor;Edit(foreign,[](auto&){throw std::runtime_error("wrong actor");});
        const auto lost=dropped.load();
        {Lock lock;Edit(k,[](auto&){throw std::runtime_error("waited");});}
        Check(dropped==lost+1,"busy publication not counted");
        ++k.life;row(.75f);Check(!current.reason,"inclusive threshold");
        row(.18f);row(-.19f);++k.life;row(.20f);
        Check(!current.reversals&&(current.flags&Load)&&!(current.present&Previous),"new life inherited comparison");
        for(unsigned i=0;i<8;++i){++k.life;row(.76f);}
        Check(reserved==8,"launch limit");
        Finish(true);Operations();CacheOutcomes();
    }
    Check(!errors&&windows[0].sent==34&&windows[1].sent==34,"writer did not drain");
    std::cout<<"warningDirectory "<<dir.string()<<'\n';
    std::cout<<"PASS r540 early motion, 128 before and 32 after, replay, pairing, relocation, gaps, caps and nonblocking drops\n";
}
}
