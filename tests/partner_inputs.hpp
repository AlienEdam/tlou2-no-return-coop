// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_draw_inputs.hpp"
#include "../src/partner_post_anim_velocity.hpp"
#include "../src/tw_player_state.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

namespace partner_input_tests {
namespace trace=standalone::partner_input;
namespace wire=standalone::tw_state;
using trace::Stage;
inline void Check(bool condition,const char* what){if(!condition)throw std::runtime_error(what);}
inline std::atomic<unsigned> diskDelay{};
inline void SlowStorage(){if(const auto delay=diskDelay.exchange(0))Sleep(delay);}
inline void Configure(){
    trace::capturePackets=&trace::CapturePackets;
    trace::captureDraws=&trace::CaptureDraws;
    trace::encodeDraws=&trace::EncodeDraws;
}
inline void Burst(){
    const auto dir=std::filesystem::temp_directory_path()/("partner-burst-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(dir);
    trace::prefix=dir/"incident";
    Configure();trace::Writer writer(SlowStorage);
    trace::Life id{42,10,20,3,32,14926,888,999,12,12};
    constexpr std::array groups{Stage::WireRoot,Stage::JointWrite,Stage::RootInput,Stage::CollisionRead,Stage::LegPlane,Stage::Guard};
    constexpr unsigned nan=0xffc00000;
    const std::array<unsigned,4> bad{nan,1,2,3};
    for(bool concurrent:{false,true}){
        ++id.generation;trace::Bind(id);++trace::frameNumber;
        const auto context=trace::Actor(id.actor);
        const auto now=GetTickCount64();
        // Fill all three histories at the archived 1,033-joint size.
        for(unsigned k=0;k<3;++k)for(unsigned i=0;i<63;++i){
            auto& bank=trace::banks[k][i];
            bank.header={context.epoch,now-32*i,100+i,id.actor,44+k,trace::Serial(),
                unsigned(k==0?Stage::DrawBefore:k==1?Stage::DrawAfter:Stage::JobInput),1033};
            for(unsigned j=0;j<1033;++j)for(unsigned lane=0;lane<12;++lane)
                bank.rows[j][lane]=0x3f000000u+((j*65537u+lane*193u+i*353u)&0x7fffffu);
        }
        for(auto& history:trace::history)for(unsigned i=0;i<trace::capacity;++i){
            auto& sample=history.rows[i].row;
            sample.epoch=context.epoch;sample.tick=now-i*15/8;sample.order=trace::Serial();sample.count=8;
        }
        const auto before=trace::fullHistories.load(),files=trace::files.load();
        std::array<double,6> times{};
        diskDelay=600;
        std::atomic<unsigned> ready{};
        std::atomic<bool> go{};
        const auto emit=[&](unsigned i){
            auto c=context;c.seq=500+i;
            if(concurrent&&i<5){++ready;while(!go.load())std::this_thread::yield();}
            const auto entered=std::chrono::steady_clock::now();
            trace::Observe(c,groups[i],bad.data(),4);
            times[i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-entered).count();
        };
        std::array<std::thread,5> threads;
        if(concurrent){
            for(unsigned i=0;i<5;++i)threads[i]=std::thread(emit,i);
            while(ready.load()!=5)std::this_thread::yield();
        }
        const auto start=std::chrono::steady_clock::now();
        if(concurrent){go=true;for(auto& thread:threads)thread.join();}
        else for(unsigned i=0;i<5;++i)emit(i);
        const auto row=trace::Latest();
        Check(row.sequence>=500&&row.sequence<505&&row.life==context.epoch&&row.generation==id.generation&&
            row.stage==unsigned(groups[row.sequence-500])&&row.order,"mixed status row");
        emit(5);
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        Check(trace::files==files&&trace::queued==files+6,"caller waited for simulated slow storage");
        std::ifstream journal(dir/"incident.triggers",std::ios::binary);
        for(unsigned i=0;i<6;++i){
            unsigned length{};journal.seekg((files+i)*4096);journal.read(reinterpret_cast<char*>(&length),4);
            Check(length&&length<=4092,"trigger missing before history flush");
            std::cout<<"callerMs "<<concurrent<<' '<<i<<' '<<times[i]<<" slowStorageMs 600\n";
        }
        writer.Drain();
        Check(trace::fullHistories==before+1&&trace::files==files+6&&!trace::errors,"duplicate frame history or missing trigger");
        std::cout<<"burst "<<concurrent<<" ms "<<elapsed<<" last "<<row.order<<" sequence "<<row.sequence<<" stage "<<row.stage<<"\n";
    }
    ++id.generation;trace::Bind(id);++trace::frameNumber;
    std::array<unsigned,8> local{};local[3]=nan;
    trace::Observe(trace::Actor(id.actor),Stage::LegLocal,local.data(),8);
    Check(trace::Latest().stage==unsigned(Stage::LegLocal)&&trace::queued==13,"raw local W incorrectly masked");
    ++trace::frameNumber;
    trace::Observe(trace::Actor(id.actor),Stage::BoundLocal,local.data(),8);
    writer.Drain();
    Check(trace::files==14&&trace::fullHistories==4,"later frame reused earlier history");
    std::cout<<"burstDirectory "<<dir.string()<<"\n";
    std::cout<<"PASS r527 sequential and simultaneous first events share one full history per frame with coherent status\n";
}
inline void Run(){
    const auto dir=std::filesystem::temp_directory_path()/("partner-input-test-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(dir);
    trace::prefix=dir/"incident";
    Configure();trace::Writer writer(SlowStorage);
    trace::Life id{42,10,20,3,32,14926,888,999,12,12};
    trace::Bind(id);
    constexpr unsigned nan=0xffc00000;
    const std::array<unsigned,4> delta{nan,nan,nan,nan};
    wire::Channel channel;const wire::Identity owner{{10,20,3},12,9};
    channel.Bind(42,owner.place,12);
    wire::Frame live{};live.ownerAlive=true;live.lifeStartSeq=1;
    const auto clean=wire::Encode(live);
    auto bad=clean;std::memcpy(bad.data(),&nan,4);
    wire::Header h{wire::Kind::State,owner,3999,90};
    Check(channel.Receive(h,clean,42,1000,1000.),"finite receive");
    ++h.seq;
    Check(!channel.Receive(h,bad,41,1001,1001.)&&!trace::files.load(),"foreign ticket");
    join_flow::Bytes32 key{};wire::Span opened;
    auto packet=wire::Wrap(h,false,key,bad);wire::Header signedHeader{};
    Check(wire::Open(packet,true,key,signedHeader,opened),"authenticated sample");
    Check(!channel.Receive(signedHeader,opened,42,1001,1001.),"wire acceptance changed");
    packet.back()^=1;
    Check(!wire::Open(packet,true,key,signedHeader,opened),"unauthenticated sample");
    writer.Drain();
    Check(trace::Latest().sequence==4000&&trace::Latest().stage==unsigned(Stage::WireRoot)&&trace::files==1,"first wire stage");
    auto context=trace::Actor(id.actor);
    trace::Joint priorJoint{};
    trace::Draw(context,Stage::DrawBefore,&priorJoint,1);
    auto relocated=id;relocated.actor=889;relocated.controller=990;trace::Bind(relocated);
    Check(!trace::Actor(id.actor).life.actor&&trace::Actor(relocated.actor).epoch==context.epoch,"relocation split life");
    context=trace::Actor(relocated.actor);
    std::array<unsigned,8> padding{};
    padding[3]=nan;
    trace::Observe(context,Stage::LegBound,padding.data(),8);
    trace::Observe(context,Stage::BoundWorld,padding.data(),8);
    Check(trace::files==1,"composed pose W took a latch");
    trace::Observe(context,Stage::LegPlane,delta.data(),4);
    trace::Observe(context,Stage::LegOrigin,delta.data(),4);
    writer.Drain();
    Check(trace::files==2&&trace::Latest().stage==unsigned(Stage::LegPlane),"wire obscured leg inputs or repeated within group");
    std::cout<<"PASS r527 composed pose W retains raw bits without taking a leg plane record\n";
    id=relocated;++id.generation;trace::Bind(id);context=trace::Actor(id.actor);
    std::array<trace::Joint,128> skeleton{};
    skeleton[8][3]=nan;skeleton[8][11]=nan;
    trace::Draw(context,Stage::DrawBefore,skeleton.data(),128);
    Check(trace::files==2,"padding mistaken for input");
    char* archive{};size_t length{};
    if(!_dupenv_s(&archive,&length,"NR_PARTNER_BANK_REPLAY")&&archive){
        const std::filesystem::path folder(archive);
        std::free(archive);
        std::array<trace::Joint,1033> rows{};
        for(unsigned life=1;life<=7;++life){
            std::ifstream input(folder/("bank"+std::to_string(life)+".bin"),std::ios::binary);
            input.read(reinterpret_cast<char*>(rows.data()),sizeof(rows));
            Check(input.good()&&input.peek()==EOF,"archived animation bank length");
            trace::lastBank[2]=0;
            trace::Draw(context,Stage::JobInput,rows.data(),static_cast<unsigned>(rows.size()));
            const auto bucket=static_cast<unsigned>(trace::lastBank[2].load());
            const auto& saved=trace::banks[2][bucket%trace::bankSlots];
            Check(saved.header.count==rows.size()&&std::equal(rows.begin(),rows.end(),saved.rows.begin())&&
                  trace::files==2,"archived bank lost or triggered a file");
        }
        std::cout<<"PASS r527 seven archived job banks retained byte for byte without triggering a file\n";
    }
    skeleton[13][1]=0xfffffed4;
    skeleton[21][2]=0xffffffff;
    trace::Draw(context,Stage::JobInput,skeleton.data(),128);
    skeleton[73][8]=nan;
    trace::Draw(context,Stage::DrawAfter,skeleton.data(),128);
    trace::Observe(context,Stage::LegJointBefore,delta.data(),4,73);
    Check(trace::files==2,"unevaluated rows acquired an input latch");
    trace::Observe(context,Stage::LegJoint,delta.data(),4,73);
    writer.Drain();
    Check(trace::files==3&&trace::Latest().stage==unsigned(Stage::LegJoint),"selected joint not captured");
    std::cout<<"PASS r527 unused bank rows retain history without obscuring wire, selected joint, collision or guard failures\n";
    namespace guard=standalone::post_anim_velocity;
    const auto assign=guard::assign,adjust=guard::adjust;const auto owns=guard::ownsPartnerController;
    guard::assign=[](uintptr_t,const guard::Vector*){SetLastError(46);};
    guard::adjust=[](uintptr_t,const guard::Vector*){SetLastError(47);};
    guard::ownsPartnerController=[](uintptr_t){return true;};
    namespace mem=native_join::native;
    const auto savedGame=mem::game;
    std::array<unsigned char,0x5100> localBody{};
    const unsigned localGeneration=7;
    const std::uintptr_t localController=1;
    std::memcpy(localBody.data()+0x94,&localGeneration,sizeof(localGeneration));
    std::memcpy(localBody.data()+0x50c0,&localController,sizeof(localController));
    std::uintptr_t localSlot[]{0,reinterpret_cast<uintptr_t>(localBody.data())};
    mem::Handle localSeat{reinterpret_cast<uintptr_t>(localSlot),localGeneration,0};
    mem::game=reinterpret_cast<uintptr_t>(&localSeat)-0x41227b0;
    const auto captured=std::bit_cast<guard::Vector>(delta);
    guard::Update(id.controller,&captured);guard::Update(id.controller,&captured);
    Check(GetLastError()==46&&trace::guards==2&&trace::queued==5&&trace::repeatGuards==1,"guard after joint fault");
    writer.Drain();
    id.generation++;trace::Bind(id);context=trace::Actor(id.actor);
    std::array<std::thread,4> workers;
    for(auto& worker:workers)worker=std::thread([&]{trace::Observe(context,Stage::LegOrigin,delta.data(),4);});
    for(auto& worker:workers)worker.join();
    writer.Drain();
    Check(trace::files==6,"concurrent first latch");
    unsigned records{};
    for(const auto& entry:std::filesystem::directory_iterator(dir)){
        if(entry.path().extension()==".triggers")continue;
        Check(entry.path().extension()==".json","unexpected incident file");
        std::ifstream f(entry.path());std::string json{std::istreambuf_iterator<char>{f},{}};
        Check(json.find("\"history\":[")!=std::string::npos&&json.find("4290772992")!=std::string::npos,"missing event payload");
        Check(json.find("\"poseBanks\"")!=std::string::npos&&json.find("\"animationPackets\"")!=std::string::npos,"missing history attachment");
        ++records;
    }
    Check(records==6&&!trace::errors,"flushed records");
    std::cout<<"PASS r518 signed wire inputs, partner life, joint outputs, concurrent first latch and first velocity guard\n";
    std::cout<<"incidentDirectory "<<dir.string()<<"\n";
    // An unchanged native generation can receive a new physical life interval.
    h.seq=4010;live.lifeStartSeq=4008;auto again=wire::Encode(live);
    Check(channel.Receive(h,again,42,1200,1200.),"new interval");
    const auto sameActor=trace::Actor(id.actor);
    ++h.seq;live.lifeStartSeq=4011;again=wire::Encode(live);std::memcpy(again.data(),&nan,4);
    Check(!channel.Receive(h,again,42,1201,1201.)&&trace::queued==7&&trace::Actor(id.actor).epoch>sameActor.epoch,"same-handle respawn did not rearm");
    trace::Bind({});trace::Bind(id);
    Check(trace::Actor(id.actor).epoch==sameActor.epoch+1,"temporary rebind split the same life");
    ++id.generation;trace::Bind(id);
    skeleton={};std::array<trace::Joint,512> large{};
    const auto start=std::chrono::steady_clock::now();
    for(unsigned frame=0;frame<20000;++frame){
        auto c=trace::Actor(id.actor);c.seq=frame;
        trace::lastBank[0]=0;trace::lastBank[1]=0;trace::lastBank[2]=0; // Charge both full-bank copies each synthetic frame.
        for(unsigned s=0;s<unsigned(Stage::Guard);++s)trace::Observe(c,static_cast<Stage>(s),skeleton[0].data(),8);
        for(unsigned command=0;command<64;++command)
            trace::Observe(c,Stage::DrawCommand,skeleton[0].data(),1,command);
        trace::Draw(c,Stage::DrawBefore,large.data(),512);trace::Draw(c,Stage::DrawAfter,large.data(),512);
        trace::Draw(c,Stage::JobInput,large.data(),512);trace::Draw(c,Stage::JobInput,large.data(),512);
    }
    const auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"r518 finite tracing us/frame (all stages, 64 command operands, four 512-joint observations and three bank copies): "<<elapsed/20000.<<"\n";
    const auto countFiles=[&]{
        unsigned count{};
        for(const auto& entry:std::filesystem::directory_iterator(dir))if(entry.path().extension()==".json")++count;
        return count;
    };
    const auto stops=guard::stopped.load();
    writer.Drain();
    const auto before=countFiles();
    const auto begin=std::chrono::steady_clock::now();
    trace::latestSeq=1;
    guard::Update(id.controller,&captured);
    const auto afterFirst=std::chrono::steady_clock::now();
    Check(trace::queued==9&&trace::Latest().stage==unsigned(Stage::CollisionRead),"first displacement and guard not synchronous");
    for(unsigned i=2;i<=1000;++i){
        trace::latestSeq=i;
        guard::Update(id.controller,&captured);
    }
    const auto end=std::chrono::steady_clock::now();
    mem::game=savedGame;
    guard::assign=assign;guard::adjust=adjust;guard::ownsPartnerController=owns;
    Check(trace::guards==1002&&trace::repeatGuards==1000&&guard::stopped==stops+1000,"guard burst counters");
    writer.Drain();
    Check(countFiles()==before+2&&trace::files==9&&!trace::errors,"guard burst file bound");
    const auto status=trace::Status();
    const auto rowPrefix="{\"stage\":\"r516 guard\",\"life\":"+std::to_string(trace::Actor(id.actor).epoch)+
        ",\"generation\":"+std::to_string(id.generation)+",\"sequence\":";
    auto pos=status.find("\"recentGuards\":[");
    Check(pos!=std::string::npos&&status.find("\"guardHits\":1002,")!=std::string::npos,"missing guard status");
    pos+=std::strlen("\"recentGuards\":[");
    for(unsigned i=969;i<=1000;++i){
        const auto row=rowPrefix+std::to_string(i)+",\"tick\":";
        Check(status.compare(pos,row.size(),row)==0,"guard ring order or identity");
        pos+=row.size();
        const auto next=status.find_first_not_of("0123456789",pos);
        Check(next>pos&&next!=std::string::npos,"missing guard tick");
        const std::string tail=std::string(",\"bits\":[4290772992,4290772992,4290772992,4290772992]}")+(i==1000?"]":",");
        Check(status.compare(next,tail.size(),tail)==0,"guard bits or ring size");
        pos=next+tail.size();
    }
    using Ms=std::chrono::duration<double,std::milli>;
    std::cout<<"r518 1000 guards total ms: "<<Ms(end-begin).count()<<", last 999 ms: "<<Ms(end-afterFirst).count()<<"\n";
    std::cout<<"PASS r518 1000 velocity stops, two committed triggers, last 32 repeats in status\n";
    ++id.generation;trace::Bind(id);context=trace::Actor(id.actor);
    for(auto& worker:workers)worker=std::thread([&]{trace::Observe(context,Stage::Guard,delta.data(),4);});
    for(auto& worker:workers)worker.join();
    writer.Drain();
    Check(trace::files==10&&trace::guards==1006&&trace::Latest().stage==unsigned(Stage::Guard),"combined first guard latch");
    trace::Context unbound{};unbound.life=id;++unbound.life.generation;
    for(unsigned i=0;i<2;++i)trace::Observe(unbound,Stage::Guard,delta.data(),4);
    writer.Drain();diskDelay=600;
    Check(trace::files==11&&trace::guards==1008,"unbound guard latch");
    // Eleven records precede these five fresh lives. Each adds one guard.
    for(unsigned i=0;i<5;++i){
        ++id.generation;trace::Bind(id);
        trace::Observe(trace::Actor(id.actor),Stage::Guard,delta.data(),4);
    }
    const auto repeats=trace::repeatGuards.load();
    ++id.generation;trace::Bind(id);context=trace::Actor(id.actor);
    trace::Observe(context,Stage::LegPlane,delta.data(),4);
    for(unsigned i=0;i<10;++i){
        context.seq=2000+i;
        trace::Observe(context,Stage::Guard,delta.data(),4);
    }
    writer.Drain();
    Check(trace::skippedHistories==3,"slow writer did not bound pending snapshots");
    const auto capped=trace::Status();
    Check(countFiles()==16&&trace::files==16&&!trace::errors&&trace::guards==1023&&trace::repeatGuards==repeats+9&&
          capped.find("\"recordCap\":16,\"recordsSuppressed\":2,")!=std::string::npos,"launch cap or counters");
    pos=capped.find("\"recentGuards\":[");
    Check(pos!=std::string::npos&&capped.find("\"guardHits\":1023,")!=std::string::npos,"post-cap guard count");
    const auto ringEnd=capped.find("}]",pos);
    Check(ringEnd!=std::string::npos,"missing post-cap ring end");
    for(unsigned i=1;i<10;++i){
        pos=capped.find("\"sequence\":"+std::to_string(2000+i)+",\"tick\":",pos);
        Check(pos<ringEnd,"post-cap guard absent or out of order");
    }
    std::cout<<"PASS r518 repeat guard history and hit count continue after the file cap\n";
    std::cout<<"PASS r518 concurrent combined first, unbound guard latch and 16-record launch cap\n";
    trace::Bind({});trace::prefix.clear();
}
}
