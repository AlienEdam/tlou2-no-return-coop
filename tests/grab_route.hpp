// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/grab_route.hpp"
#include "reference_playback.hpp"

namespace grab_route_tests {
using namespace standalone;
namespace gr=grab_replay;
struct FaultScript:reference_playback_tests::Script {
    mutable std::array<unsigned,2> attempts{};
    bool failVictim{},allocationFailed{};
    template<class Current,class Ready> bool PlayLayer(gr::Id entity,gr::Id clip,const bystander::Pose* root,float at,float blend,Current current,Ready ready)const{
        if(allocationFailed||!current()||!ready())return false;
        ++attempts[Role(entity)];
        if(failVictim&&entity==ids[0])return false;
        return Script::PlayLayer(entity,clip,root,at,blend,[]{return true;});
    }
};
inline void FirstCommand(){
    using namespace bystander;
    const bool previous=gr::enabled;const auto peer=gr::peerScope.load();const auto saved=gr::receiver;
    for(bool host:{false,true})for(unsigned fault=0;fault<4;++fault)for(unsigned mode=0;mode<3;++mode){
        gr::enabled=mode!=0;gr::peerScope=mode==2?7:0;gr::receiver={};
        FaultScript api;
        for(auto& samples:api.channels)samples={{0,{}},{1,{}}};
        auto f=r232_tests::Example();
        f.referencePhases=LayerPhases{.4f,.5f};
        Channel tx(host),rx(host);
        const auto send=[&]{
            tx.Publish(7,100,f,true);
            tx.SendFrames(r232_tests::Link(host),7,101,r232_tests::Sign,[&](Bytes bytes){
                Check(rx.Receive(bytes,r232_tests::Link(!host),7,102,r232_tests::Verify,true,true,true,true,true,true),"reference packet");
            },true,true,true,true,true,true);
            auto row=rx.Pop(7);
            Check(row&&row->frame.referencePhases==f.referencePhases,"signed phase admission");
            ReferenceLayers layers;
            return layers.Draw(api,row->frame.move,api.ids,*row->frame.referencePhases,0,[]{return true;},
                               gr::OrdinaryGrab(row->frame.move),7);
        };
        if(!fault)(*f.referencePhases)[0]=-1;
        if(fault==1)api.lengths[1]=0;
        if(fault==2)api.channels[1].clear();
        if(fault==3)api.allocationFailed=true;
        Check(send()&&!api.attempts[1]&&!gr::receiver.issued,"preparation spent a command");
        ++f.sequence;(*f.referencePhases)[0]=.4f;api.lengths[1]=1;
        api.channels[1]={{0,{}},{1,{}}};api.allocationFailed=false;
        Check(!send()&&api.attempts==std::array<unsigned,2>{1,1},"complete frame could not start");
        if(mode){
            f.move.stage=++f.sequence;
            Check(send()&&api.attempts==std::array<unsigned,2>{1,1},"new proof repeated stock bite");
            f.move.ticket.allocation=f.move.stage=++f.sequence;
            Check(send()&&api.attempts==std::array<unsigned,2>{1,1},"allocation repeated stock bite");
            f.move.action=f.move.stage=++f.sequence;
            Check(!send()&&api.attempts==std::array<unsigned,2>{2,2},"next stock step refused");
        }
    }
    gr::enabled=previous;gr::peerScope=peer;gr::receiver=saved;
    std::puts("PASS r601 signed reference recovery after missing phase, duration, alignment and allocation");
}
inline void Run(){
    FirstCommand();
    for(bool deliverWait:{false,true}){
        gr::Receiver commands;
        gr::GrabStep step;
        auto f=r232_tests::Example();auto& s=f.move;
        const auto sample=[&](gr::Id wire,unsigned index){
            f.sequence=s.stage=s.ticket.allocation=wire;
            s.action=step.Observe(s.target,{9,index,3},wire,{21,22,7,8});
        };
        sample(41,2);Check(commands.Claim(7,s),"first command refused");
        sample(42,2);s.solved=false;
        if(deliverWait)Check(!commands.Available(7,s),"waiting proof reset command");
        sample(43,2);s.solved=true;++s.clips[1];
        Check(s.action==41&&!commands.Claim(7,s),"ordinary proof gap repeated infected command");
        sample(44,3);Check(s.action==44&&commands.Claim(7,s),"genuine successor refused");
        sample(45,2);sample(46,3);Check(!commands.Claim(7,s),"lineage regression reopened command");
        auto end=f;end.released=true;++end.sequence;
        Check(gr::EndsGrab(end,7,7,s,f.sequence),"matching release lost");
        end.move.ticket.generation={7,0};
        Check(gr::EndsGrab(end,7,7,s,f.sequence),"lost performer proof stranded writer");
        Check(commands.Bind(7,s.action,{21,22,7,8})&&commands.Owns(7,s.action,{21,22,7,8})&&
              !commands.Owns(7,s.action,{21,22,8,8})&&!commands.Owns(7,s.action,{21,22,7,9}),"END crossed actor change");
        Check(!commands.Bind(7,s.action,{21,22,7,9})&&commands.Retired(7,s.action),"replacement was allowed to retry");
        end.move=s;++end.move.target.occurrence;
        Check(!gr::EndsGrab(end,7,7,s,f.sequence),"foreign occurrence released");
        end.move=s;
        Check(!gr::EndsGrab(end,7,7,s,end.sequence),"newer writer released");
    }
    std::puts("PASS r601 one signed command across waiting proof and packet loss, genuine successor and scoped END");
    {
        gr::GrabStep step;
        const auto target=r232_tests::Example().move.target;
        const gr::GrabActors pair{21,22,7,8};
        Check(step.Observe(target,{9,2,3},41,pair)==41,"initial action missing");
        step.idle=true;
        Check(step.Observe(target,{},42,{})==41&&step.Observe(target,{9,2,3},43,pair)==41,"read loss reopened action");
        Check(step.Observe(target,{9,3,3},44,pair)==44,"successor after read loss refused");
        Check(step.Observe(target,{9,3,3},45,{21,22,8,8})==45,"new actor reused the previous action");
        step.idle=true;
        Check(step.Observe(target,{10,1,3},46,{21,22,8,8})==46,"new grab after idle refused");
        gr::Receiver route;
        route.Deny(7,46);
        auto s=r232_tests::Example().move;s.action=46;
        Check(route.Retired(7,46)&&!route.Claim(7,s)&&!route.issued,"physical fight could start");
        ++s.action;Check(route.Claim(7,s),"conflict blocked a different grab");
    }
    std::puts("PASS r601 stock identity across missing actors, verified replacement, idle successor and physical conflict");
    {
        gr::ControlGap gap;
        gap.Miss(1000);gap.Miss(1149);
        Check(!gap.Expired(1149)&&gap.Expired(1150),"repeated loss extended grace");
        gap={};gap.Miss(1200);
        Check(!gap.Expired(1349)&&gap.Expired(1350),"new loss after recovery");
        auto f=r232_tests::Example();
        auto data=r232_tests::Signed(bystander::Encode(r232_tests::Link(false),f,false,20,true,true,false,true,true,true,false));
        bystander::Channel rx(false);
        auto peerLink=r232_tests::Link(true);peerLink.at=1000;
        Check(rx.Receive(data,peerLink,7,1000,r232_tests::Verify,true,true,true,true,true,true,100),"timed packet");
        auto row=rx.Pop(7);
        Check(row&&row->Through(500)==1380&&bystander::FreshRunnerSample(*row,1380,120,500)&&
              !bystander::FreshRunnerSample(*row,1381,80,500),"later transit changed the receipt deadline");
        Check(row->Through(150)==1030&&!bystander::FreshRunnerSample(*row,1031,0,150),"reference expiry moved");
    }
    for(bool host:{false,true}){
        using namespace bystander;
        Channel rx(host);
        auto link=r232_tests::Link(!host);link.at=1000;
        auto f=r232_tests::Example();
        const auto send=[&](gr::Id wire,gr::Id at,unsigned queue,gr::Id transit){
            f.sequence=f.move.action=f.move.stage=wire;
            const auto bytes=r232_tests::Signed(Encode(r232_tests::Link(host),f,false,queue,true,true,host,true,true,true,false));
            Check(rx.Receive(bytes,link,7,at,r232_tests::Verify,true,true,true,true,true,true,transit),"batch receipt refused");
        };
        std::deque<Received> batch;
        send(41,1000,0,0);send(42,1032,20,125);
        rx.Drain(7,batch);
        send(43,1064,0,0);
        Check(batch.size()==2&&batch.back().at==1032&&FreshRunnerSample(batch.front(),1048,0,150)&&
              !FreshRunnerSample(batch.back(),1048,0,150),"drained receipt ages or queue boundary changed");
        rx.Drain(7,batch);
        Check(batch.size()==1&&batch.front().frame.sequence==43,"next batch lost or replayed a receipt");
    }
    std::puts("PASS r601 S8 and S9 both seats, receipt after entry, expired second packet and isolated next batch");
    std::puts("PASS r601 fixed receipt deadlines and bounded grace across repeated loss and recovery");
    {
        gr::Receiver route;
        auto f=r232_tests::Example();
        auto& s=f.move;
        s.victim=0;s.action=s.stage=f.sequence=41;s.seconds={3.f,3.f};s.reference={};
        FaultScript api;
        for(auto& samples:api.channels)samples={{0,{}},{1,{}}};
        bystander::ReferenceLayers layers;
        const auto draw=[&](gr::Id wire){
            return layers.Draw(api,s,api.ids,{.4f,.5f},0,[]{return true;},&route,7,wire);
        };
        Check(route.Bind(7,41,{21,22,7,8})&&!draw(41),"reference opening refused");
        layers={};api.animated=bystander::MissingLayers;
        Check(draw(42)&&api.sets==2,"a spent start alone allowed placement");
        route.KeepPosition(7,s,42);
        Check(draw(41)&&draw(42)&&api.sets==2,"an old packet resumed placement");
        s.reference.position[0]=2.f;
        Check(!draw(43)&&api.sets==4&&api.placed[0]==s.reference&&api.placed[1]==s.reference&&
              !layers.started[0]&&!layers.started[1],"fresh positions failed after timeout");
        f.released=true;f.sequence=44;
        route.CloseReference(7,f);
        Check(draw(45)&&api.sets==4&&api.attempts==std::array<unsigned,2>{1,1},"END reopened a reference draw");
    }
    std::puts("PASS r601 B7 fresh reference positions after timeout without another start, old samples and END stay silent");
    {
        auto f=r232_tests::Example();
        auto& s=f.move;s.action=s.stage=f.sequence=41;s.victim=0;
        gr::Receiver route;
        Check(route.Bind(7,41,{21,22,7,8})&&route.Claim(7,s,41),"spent command");
        auto late=s;late.stage=42;
        route.RejectPacket(7,late,42);
        Check(route.position.stage==41&&route.position.blocked==42,"late packet changed the verified stage");
        route.KeepPosition(7,s,41);
        Check(!route.ResumeReference(7,s,42)&&route.ResumeReference(7,s,43),"late packet or older draw reset the blocked packet number");
        route.KeepPosition(7,s,0);
        Check(!route.ResumeReference(7,s,42)&&!route.Available(7,s),"aborted draw lost the highest packet");
        const auto opening=s;
        for(unsigned i:{0u,1u}){
            s=opening;s.stage=42;++s.clips[i];
            Check(route.StreamInstead(7,s)&&!route.ResumeReference(7,s,43),"changed clip reused a start pose");
        }
        s=opening;f.released=true;f.sequence=43;
        route.CloseReference(7,f);route.KeepPosition(7,s,44);
        Check(!route.ResumeReference(7,s,45)&&route.Retired(7,41),"clear after END restored permission");
    }
    std::puts("PASS r601 B8 and B9 highest rejected packet survives repeated clears, changed clips cannot reuse poses, END wins");
    gr::Publications sent;
    gr::Cast selected{{14,15,16,17,{18,19},2},31,32,33,34,{10,4,3}};
    sent.Sent(7,{16,{10,3,3},{20,21}});
    Check(sent.Available(7,selected),"struggle prevented successor");
    sent.Sent(7,{16,selected.lineage,{0,19}});
    Check(!sent.Available(7,selected)&&sent.Available(8,selected),"partial ordinary publication admitted twice");
    for(bool partial:{false,true})for(bool fading:{false,true})for(unsigned order:{0u,1u,2u}){
        gr::Receiver route;
        FaultScript api;
        for(auto& samples:api.channels)samples={{0,{}},{1,{}}};
        auto s=r232_tests::Example().move;s.victim=0;s.seconds={3.f,3.f};s.stage=s.ticket.allocation=41;
        bystander::ReferenceLayers layers;
        api.failVictim=partial;
        const auto draw=[&](unsigned wire){
            if(route.Retired(7,wire))return;
            if(layers.Draw(api,s,api.ids,{.5f,.5f},0,[]{return true;},&route,7))layers={};
        };
        // Replay the retained START and a new proof edge for the same
        // allocation before testing END on both sides of the cut.
        draw(41);api.failVictim=false;
        if(!fading)api.animated=bystander::MissingLayers;
        draw(41);s.stage=42;layers={};draw(42);
        api.animated={.533f,.533f};draw(43);
        if(!order)layers={};
        route.Retire(7,44);
        if(order==1)layers={};
        draw(41);draw(43);
        if(order==2)layers={};
        draw(44);
        Check(api.attempts==std::array<unsigned,2>{1,1},"retained reference or phase correction repeated a command");
        Check(!route.Claim(7,s),"retired stock step replayed");
        s.action=s.ticket.allocation=s.stage=45;
        Check(route.Claim(7,s)&&route.Claim(8,s),"sequence cut leaked into a new step or scope");
        route.FailedRelease(8);
        Check(!route.Clean(8)&&route.Clean(9),"failed control restoration authorized handoff");
    }
    std::puts("PASS r601 ordinary publication exclusion, partial reference refusal, saved START, late phase, END ordering and cleanup");
}
}
