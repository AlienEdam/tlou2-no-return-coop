#pragma once
#include "../src/enemy_motion_journal.hpp"
#include <filesystem>
#include <fstream>

namespace enemy_motion_tests {
namespace motion=standalone::enemy_motion;
namespace anim=standalone::animation;
using motion::Id;
using motion::Point;

// The independent matrices are from LAN trace draw 49419 and PC1 post-pose
// draws 43642/43643 in the same r317 stalker occurrence. Fixture timing is controlled.
inline constexpr Point Host{-2.58946276f,1.57740641f,-238.325134f};
inline constexpr Point Before{-2.41192579f,1.58850884f,-238.213318f};
inline constexpr Point After{-12.0363302f,1.58840573f,-247.643616f};
inline Point ReadEvaluated(Point recorded){
    anim::Matrix world{1,0,0,0,0,1,0,0,0,0,1,0,recorded[0],recorded[1],recorded[2],1};
    standalone::tw_movement::Locator result{};
    const auto read=[&](std::uintptr_t address,auto& value){
        using T=std::remove_cvref_t<decltype(value)>;
        if constexpr(std::is_same_v<T,anim::Matrix>){
            if(address!=0x2040)return false;
            value=world;
        }else{
            if(address==0x11c0)value=0x2000;
            else if(address==0x2028)value=0x3000;
            else return false;
        }
        return true;
    };
    Check(anim::TraceSkeletonWith(0x1000,result,read),"evaluate the captured instance matrix");
    return result.position;
}
inline std::filesystem::path FixtureFolder(const wchar_t* variable=L"NR_ENEMY_MOTION_FIXTURE"){
    const auto length=GetEnvironmentVariableW(variable,nullptr,0);
    std::wstring fixture(length,L'\0');
    if(length){
        const auto copied=GetEnvironmentVariableW(variable,fixture.data(),length);
        Check(copied&&copied+1==length,"read paired fixture output path");
        fixture.resize(copied);
    }
    return fixture;
}
inline void Run(){
    motion::Batch owners;
    motion::Draw signedDraw{};
    signedDraw.hostRoot.owner="signed";
    signedDraw.hostRoot.writer="world position";
    signedDraw.hostRoot.phase="missing";
    signedDraw.hostRoot.signedBy="native participant";
    owners.draws.push_back(signedDraw);
    auto freeDraw=signedDraw;
    freeDraw.hostRoot.owner="ordinary";
    freeDraw.hostRoot.signedBy=nullptr;
    owners.draws.push_back(freeDraw);
    const auto json=owners.Encode(1);
    const auto gate=json.find("\"signedBy\":\"native participant\"");
    Check(gate!=std::string::npos&&json.find("\"signedBy\"",gate+1)==std::string::npos,
          "signed root draw carries only its own authority decision");
    std::puts("PASS signed root draw identifies its protection decision");
    const motion::Room room{17,29,1,2};
    motion::Actor who{room,5454861603677196160ull,14514635994184636453ull,14514635994184636453ull,0,57,2,false};
    const auto wrong=ReadEvaluated(After),owner=ReadEvaluated(Host);
    Check(motion::Distance(wrong,owner)>13&&motion::Distance(ReadEvaluated(Before),owner)<.25f,
          "other-seat rig distinguishes guest jump with matching body locators");
    const auto fixture=FixtureFolder();
    for(bool host:{true,false}){
        motion::Journal journal;
        journal.SetRoom(room);
        who.host=host;who.generation=host?82:57;
        journal.Timing(host,100,host?151:102);
        journal.Timing(host,2100,host?2151:2102);
        motion::Draw draw{who,0,0,{},{"no current navigation track","between evaluated jobs","stock navigation","host ordinary"},8,true,true};
        draw.body=owner;draw.wire=owner;
        for(unsigned i=0;i<6;++i){
            draw.frame=(host?49417u:43640u)+i;
            draw.us=1000000+(host?50000:0)+i*16000;
            draw.rig=host?owner:ReadEvaluated(i<3?Before:After);
            journal.Observe(draw);
        }
        if(!host)journal.Relocated({who,43644,1064000,"corroborated ordinary gap","no current navigation track",After,Before,Host});
        journal.SetRoom({});
        std::string failed,encoded;
        journal.Drain([&](const std::string& batch){failed=batch;return false;});
        journal.Drain([&](const std::string& batch){encoded=batch;return true;});
        Check(encoded==failed&&journal.Status().find("\"savedDraws\":6")!=std::string::npos,"retry preserves complete motion batch");
        if(!fixture.empty()){
            const auto dir=std::filesystem::path(fixture)/(host?"LAN":"PC1");
            std::filesystem::create_directories(dir);
            std::ofstream out(dir/(host?"NoReturnCoop.enemy-motion.11.22.jsonl":"NoReturnCoop.enemy-motion.33.44.jsonl"),std::ios::binary);
            out<<encoded;out.close();Check(bool(out),"write compiled paired fixture");
        }
    }
    std::cout<<"PASS r321 independent host and guest evaluated rigs expose the archived stalker jump with matching body locators\n";
    motion::Journal longRun;longRun.SetRoom(room);
    motion::Draw d{who,1,1000,Before,{},-1,true,true};
    unsigned batches{};
    for(unsigned f=1;f<=210000;++f){
        d.frame=f;d.us+=16000;longRun.Observe(d);
        if(f%3000==0)longRun.Drain([&](const auto& data){++batches;return data.back()=='\n';});
    }
    longRun.SetRoom({17,29,1,3});longRun.Observe(d);
    const auto status=longRun.Status();
    Check(batches==70&&status.find("\"savedDraws\":210000")!=std::string::npos&&
          status.find("\"observations\":210000")!=std::string::npos&&status.find("\"queueDrops\":0")!=std::string::npos,
          "dedicated motion journal spans 210000 draws and refuses the retired room");
    std::cout<<"PASS r321 whole encounter motion batches retain 210000 draws across drains and a failed write retries in order\n";
    motion::Journal quiet;quiet.saving=false;
    for(unsigned n=1;n<=7;++n){
        const motion::Room each{17,29,1,n};quiet.SetRoom(each);d.actor.room=each;
        for(unsigned f=1;f<=20000;++f){
            d.frame=f;d.us+=16000;quiet.Observe(d);
            if(f%500==0){quiet.Timing(false,double(f),double(f)+2);quiet.Relocated({d.actor,f,d.us,"test","test",Before,After,After});}
        }
        Check(quiet.CurrentRoom()==each,"rooms still open without a file writer");
    }
    // Check straight after each callback, before another draw can clear it.
    const auto edge=[&](motion::Journal& j){
        auto a=who;a.room={17,29,2,1};a.handle=5;a.rigAddress=0x1000;j.SetRoom(a.room);
        j.Observe({a,1,16000,Before,{},-1,true,true});
        const auto before=j.Waiting();
        j.PairEdge(a.host?a.hostId:a.guestId,a.handle,a.generation,1,16100,"hand-back","test",0);
        return j.Waiting()-before;
    };
    motion::Journal kept,idle;idle.saving=false;
    Check(edge(kept)>0&&edge(idle)==0&&idle.Waiting()==0,"a hand-back leaves a row only while recording");
    quiet.SetRoom({});
    Check(quiet.Waiting()==0&&quiet.Status().find("\"observations\":140000")!=std::string::npos&&
          quiet.Status().find("\"queueDrops\":0")!=std::string::npos,"no movement rows wait when nothing will save them");
    std::cout<<"PASS r813 140000 draws across seven rooms leave no queued rows while recording is off\n";
}
}
