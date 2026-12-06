#pragma once
// Included by tests_r17_victim_native.cpp to use the same harmless native rig
// and clip lookup as the one-victim interpreter regression.
#include "../src/runner_trace.hpp"
#include <iostream>
#include <memory>

namespace r17_commands_load {
namespace trace=standalone::runner_trace;
constexpr unsigned Actors=20,Frames=48;
using Roster=std::array<cmd::Actor,Actors>;
using Packets=std::array<cmd::Record,Actors>;
struct Timing {
    std::array<std::uint64_t,Frames> samples{};
    std::string Json()const{
        auto sorted=samples;std::sort(sorted.begin(),sorted.end());
        return "{\"median\":"+std::to_string(sorted[Frames/2])+",\"p95\":"+std::to_string(sorted[(Frames*95+99)/100-1])+
            ",\"max\":"+std::to_string(sorted.back())+"}";
    }
};
struct Restore {
    std::uint64_t scope{};
    bool armed{nr_census::armed.load()},play{nr_replay::on.load()},every{nr_replay::enemySendEveryList.load()};
    bool tracing{trace::configured.load()},room{trace::inRoom.load()};
    std::uint64_t subject{trace::subject.load()};unsigned used{trace::used};
    ~Restore(){
        cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
        nr_census::armed=armed;nr_replay::on=play;nr_replay::enemySendEveryList=every;
        trace::configured=tracing;trace::inRoom=room;trace::subject=subject;
        AcquireSRWLockExclusive(&trace::eventLock);trace::used=used;ReleaseSRWLockExclusive(&trace::eventLock);
    }
};
inline unsigned Receipts(const std::string& status,const char* label,const Roster& roster){
    const auto start=status.find(std::string("\"")+label+"\":[");
    if(start==std::string::npos)return 0;
    const auto end=status.find(']',start);const auto rows=status.substr(start,end-start);
    unsigned count{};
    for(const auto& actor:roster)
        if(rows.find("\"spawner\":"+std::to_string(actor.key.spawner)+",")!=std::string::npos)++count;
    return count;
}
inline void Run(bool traced){
    const auto scope=std::uint64_t{0x230010}+traced;
    auto hostRigs=std::make_unique<std::array<LocalRig,Actors>>();
    auto guestRigs=std::make_unique<std::array<LocalRig,Actors>>();
    Roster host{},guest{};
    Restore restore{scope};
    for(unsigned i=0;i<Actors;++i){
        const root::Key key{scope,30000u+100u*traced+i,0};
        host[i]={key,Address((*hostRigs)[i].actor),5000u+i,19,5,false,false,6000u+i};
        guest[i]={key,Address((*guestRigs)[i].actor),6000u+i,19,6,false,false,5000u+i};
    }
    nr_census::armed=true;nr_replay::on=true;nr_replay::enemySendEveryList=true;
    trace::configured=traced;trace::inRoom=traced;trace::subject=host[0].id;
    std::vector<Packets> packets(Frames);
    Timing sourceWork,receiverWork,drawWork;
    unsigned sent{},stored{},draws{};
    for(unsigned frame=0;frame<Frames;++frame){
        auto posted=host;
        // The book can reorder its compact list while the same native actors survive.
        if(frame>=Frames/2)std::reverse(posted.begin(),posted.end());
        const auto start=nr_replay::NowUs();
        cmd::SetActors(posted,true,scope,Count());cmd::Refresh(scope,Count());
        for(unsigned i=0;i<Actors;++i){
            const auto& actor=host[i];
            Require(nr_census::slots[i].spawner==actor.key.spawner&&nr_census::slots[i].role==1,
                "reordered twenty-enemy host roster keeps stable command slots");
            std::array<std::uint32_t,10> graph{nr_census::MakeCmd(nr_census::OpHeader,2),1,nr_census::MakeCmd(nr_census::OpClip,6),
                42,99,0,0,nr_replay::U(1.f+float(i)+float(frame)/Frames),nr_census::MakeCmd(nr_census::OpTerm,2),0};
            const auto t=nr_replay::NowUs();
            nr_replay::CaptureJob job(i);
            nr_replay::Publish(i,graph.data(),static_cast<std::uint32_t>(graph.size()),static_cast<std::uint32_t>(t));
            auto& packet=packets[frame][i];
            Require(cmd::Take(i,scope,t,packet)&&packet.spawner==actor.key.spawner&&!packet.episode,
                "each ordinary enemy supplies one fresh production command list per sample");
            cmd::Sent(packet);++sent;
        }
        sourceWork.samples[frame]=nr_replay::NowUs()-start;
    }
    // Rebind in normal roster order on the other simulated endpoint. Future
    // reorder tests below refer to physical identities rather than posting order.
    cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
    trace::subject=guest[0].id;
    for(unsigned frame=0;frame<Frames;++frame){
        auto posted=guest;
        if(frame>=Frames/2)std::rotate(posted.begin(),posted.begin()+7,posted.end());
        const auto start=nr_replay::NowUs();
        cmd::SetActors(posted,false,scope,Count());cmd::Refresh(scope,Count());
        for(unsigned i=0;i<Actors;++i){
            const auto& packet=packets[frame][i];const auto& actor=guest[i];
            Require(nr_census::slots[i].spawner==actor.key.spawner&&nr_census::slots[i].role==0,
                "each guest command permission still refers to the correct enemy after roster rotation");
            root::Pose position{};position.position[0]=static_cast<float>(i);
            const auto now=Count();const auto us=nr_replay::NowUs();
            Require(root::Push(actor.key,frame+1,packet.captureUs,position,now,us)&&cmd::Store(scope,packet),
                "the production receiver stores all twenty independent command and root timelines");
            ++stored;
        }
        cmd::Refresh(scope,Count());
        const auto drawStart=nr_replay::NowUs();
        for(unsigned i=0;i<Actors;++i){
            auto& rig=(*guestRigs)[i];auto skeleton=Address(rig.skel);
            std::array<std::uint32_t,128> words{};Job output{Address(words)};
            const auto lookup=[&](std::uint32_t skel,std::uint64_t clip){
                return skel==42&&clip==99?Address(rig.clip):std::uintptr_t{};
            };
            Require(nr_replay::TryReplay(i,Address(skeleton),Address(output),Count(),0,0,lookup,true)&&output.cursor>=2,
                "each of the twenty native interpreters commits an actual outgoing animation job");
            ++draws;
        }
        const auto ackStart=nr_replay::NowUs();
        cmd::Refresh(scope,Count());
        receiverWork.samples[frame]=drawStart-start+nr_replay::NowUs()-ackStart;
        drawWork.samples[frame]=ackStart-drawStart;
    }
    const auto status=cmd::Status();
    const auto source=Receipts(status,"sourceReceipts",guest),store=Receipts(status,"storeReceipts",guest),draw=Receipts(status,"drawReceipts",guest);
    Require(sent==Actors*Frames&&stored==sent&&draws==sent,"every ordinary production command is emitted, stored and drawn in both tracing modes");
    Require(source==(traced?Actors:0)&&store==source&&draw==source,
        "normal play skips detailed receipts and active tracing records every live enemy at all three stages");
    std::cout<<"r17_enemy_command_load {\"actors\":"<<Actors<<",\"frames\":"<<Frames<<",\"trace\":"<<(traced?"true":"false")
             <<",\"listsSent\":"<<sent<<",\"listsStored\":"<<stored<<",\"jobsDrawn\":"<<draws<<",\"actorsWithSourceReceipts\":"<<source
             <<",\"actorsWithStoreReceipts\":"<<store<<",\"actorsWithDrawReceipts\":"<<draw<<",\"sourceWorkerUs\":"<<sourceWork.Json()
             <<",\"receiverWorkerUs\":"<<receiverWork.Json()<<",\"interpreterUs\":"<<drawWork.Json()<<"}\n";
}
}
void R17EnemyCommandLoadUnits(){r17_commands_load::Run(false);r17_commands_load::Run(true);}
