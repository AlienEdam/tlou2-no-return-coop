#pragma once
#include "anim.hpp"
#include "../src/lib/method6/enemy/face_catalog.hpp"
#include "../src/partner_layer_packages.hpp"

namespace partner_look_tests {
using namespace r259_anim_tests;
namespace motion=standalone::tw_movement;
inline void Bench(){
    namespace p=standalone::partner_packages;
    struct Backend {
        unsigned wants{};
        int LoadedNamed(const char*)const{return 0;}
        int WantNamed(const char* name){Need(std::string_view(name)=="anim-abby-workbench","wrong bench bank");++wants;return 1;}
    } backend;
    p::Monitor monitor;
    monitor.Bind(1,42,9);
    const auto token=monitor.Token(42,9);
    constexpr unsigned rig=0x4f0cc758u;
    for(const auto clip:{0x75ea4d317928bc99ULL,0x108d82ea5a21c76dULL,0xf1d3f8fdaf568f83ULL}){
        Need(!p::ExactPackage(clip,rig+1).name,"wrong source cannot request a bench bank");
        monitor.LookupResult(token,clip,rig,rig,false,1,p::ExactPackage);
    }
    monitor.Poll(token,10,backend,false);
    Need(!backend.wants,"package switch off");
    monitor.Poll(token,120,backend,true);
    monitor.Poll(token,240,backend,true);
    Need(backend.wants==1&&monitor.Snapshot().bankCount==1,"one stock request across idle and exit");
    unsigned banks=0;
    for(std::string_view name:nr_clip_packages::Names)if(name.find("-workbench")!=name.npos){
        Need(p::Allowed(name),"every catalogued playable bench bank");++banks;
    }
    for(auto name:{"anim-stranger-workbench","anim-ellie-workbenchfoo","anim-dina-npc-workbench","anim-joel-workbench-face"})
        Need(!p::Allowed(name),"reject unrelated banks");
    std::cout<<"PASS r607 one stock entry, idle and exit bank request, "<<banks<<" bench banks admitted\n";
}
inline void Buffered(bool encounter,bool latestValid,bool rebase){
    auto channel=std::make_unique<wire::Channel>();
    const wire::Identity owner{{31,41,encounter?1u:0u},0xf5b62291cabe518aULL,7};
    channel->Bind(71,owner.place,owner.look);
    motion::Options options{};options.rebase=rebase;options.fixedDelayMs=150.;motion::peer.Configure(options);
    for(unsigned seq=1;seq<=3;++seq){
        wire::Frame f{};f.ownerAlive=true;f.lifeStartSeq=1;
        if(seq<3||latestValid){
            f.spineValid=true;
            for(unsigned i=0;i<5;++i){
                const auto turn=Turn(float(5*seq));std::copy(turn.begin(),turn.end(),f.spine.begin()+4*i);
            }
            f.head={0x4f0cc758,0xc1cca4f4,{Turn(15),Turn(float(20*seq)),Turn(2)}};
        }
        const auto at=1000+seq*16;
        Need(channel->Receive({wire::Kind::State,owner,seq,at*1000ULL},wire::Encode(f,true),71,at,at),"hideout state");
        channel->PumpWith(71,owner.place,owner.look,[](auto,auto,auto){return true;},[](double t){return t;});
        motion::peer.Animation(seq,at,at+.01);
    }
    // Initial clock rebasing clears the pre-anchor movement sample.
    const unsigned selected=rebase?2u:1u;
    wire::Remote current{};motion::Display draw{};
    Need(channel->DrawPrepared(71,owner.place,owner.look,1049.,16.,current,draw)&&draw.buffered&&
         draw.sourceSeq==selected&&draw.upperSeq==selected&&!draw.vectorsInterpolated,"clock displays first recorded endpoint");
    if(encounter){
        Need(draw.vectorsValid==latestValid&&!current.headSample.stream,"encounter keeps TW fallback");
        if(latestValid)Need(draw.vectors[1]==Turn(15)[1],"ordinary newest spine unchanged");
    }else{
        Need(draw.vectorsValid&&draw.vectors[1]==Turn(5.f*selected)[1]&&current.head.rotation[1]==Turn(20.f*selected)&&
             current.headSample.lower==selected,"stock head and spine belong to the displayed frame even without newest vectors");
    }
    motion::peer.Configure({});channel->Disconnect();
}
inline void Run(){
    Bench();
    for(bool encounter:{false,true})for(bool newest:{false,true})for(bool rebase:{false,true})
        Buffered(encounter,newest,rebase);
    std::puts("PASS r607 buffered hideout keeps the selected head and spine together, encounter unchanged");
    constexpr std::uintptr_t base=0x140000000;
    player::ResetFrames();player::BindFrameSeats(nullptr);player::InstallFrames(base);player::FrameStart();
    join_flow::Bytes32 key{};key[0]=17;
    unsigned total=0;
    for(const auto& body:nr_face_catalog::Banks)for(const auto& viewer:nr_face_catalog::Banks)for(bool guest:{false,true}){
        Rig owner(10,body.skeleton,body.hierarchy,base),copy(20,body.skeleton,body.hierarchy,base),
            local(30,viewer.skeleton,viewer.hierarchy,base);
        const auto neck=body.skeleton==0x9a018a16u?7u:5u;
        wire::Frame frame{};frame.ownerAlive=true;frame.lifeStartSeq=1;
        player::OwnerSpine(Addr(owner.actor),frame.spine.data());
        const auto turn=Turn(guest?33.f:-29.f);
        owner.Set(neck,Turn(10));owner.Set(neck+1,turn);owner.Set(neck+2,Turn(3));
        player::OwnerPostFrame(Addr(owner.actor));
        Need(player::SolvedHead(Addr(owner.actor),frame.head,frame.spine.data()),"completed rig head");
        const auto seq=++total;
        const auto packet=wire::Wrap({wire::Kind::State,{{31,41,0},133,9},seq,1000+seq},guest,key,wire::Encode(frame,true));
        wire::Header header{};join_flow::Span bytes;wire::Frame decoded{};
        Need(wire::Open(packet,!guest,key,header,bytes)&&wire::Decode(bytes,decoded),"signed look sample");
        motion::Vectors viewerSpine{};
        player::OwnerSpine(Addr(local.actor),viewerSpine.data());
        const auto prior=local.rows;
        head::SampleKey sample{133,9,1,seq,seq,0};
        player::SentHead(sample,frame.head);
        player::ApplyFrame(Addr(copy.actor),decoded.spine.data(),0,&decoded.head,false,sample);
        player::PostFrame(Addr(copy.actor));
        Need(copy.Get(neck)==Turn(10)&&copy.Get(neck+1)==turn&&copy.Get(neck+2)==Turn(3)&&
            local.rows==prior&&copy.Get(neck+3)==Turn(0),"copy alone receives signed head on this rig pair");
    }
    const auto saved=player::HeadPoseStatus();
    Need(saved.find("\"hideoutTurns\":{\"sent\":")!=std::string::npos&&
        saved.find("\"rows\":[]")>saved.find("\"ownerSpecificBackpack\""),"both hideout pose histories recorded");
    const auto priorTrace=standalone::partner_input::enabled.exchange(false);
    player::SentHead({777,55,1,2,2,0},{});
    standalone::partner_input::enabled=priorTrace;
    Need(saved==player::HeadPoseStatus(),"trace off omits observations");
    player::ResetFrames();player::FrameStart();player::InstallFrames(0);
    std::cout<<"PASS r607 "<<total<<" signed rig and viewer combinations, both network directions\n";
}
}
