#pragma once
#include "grabbed_partner.hpp"

namespace r234_tests {
using namespace standalone;
using namespace bystander;

inline Pose ReadPose(std::istream& input){
    Pose p{};
    for(unsigned i=0;i<3;++i)input>>p.position[i];
    for(auto& q:p.rotation)input>>q;
    Check(bool(input)&&ValidPose(p),"valid independently measured Shipyard locator");
    return p;
}
inline void Run(){
    auto last=r232_tests::Example().move;
    auto next=last;++next.stage;++next.ticket.allocation;
    last.ticket.observedVictimPhase=.4f;next.ticket.observedVictimPhase=.5f;
    const std::array<float,2> live{.44f,.45f};
    Check(ContinuingGrabLayers(last,next,live),"live layers continue through a lineage refresh");
    auto other=next;other.target.occurrence++;
    Check(!ContinuingGrabLayers(last,other,live),"another infected has its own animation");
    other=next;++other.action;Check(!ContinuingGrabLayers(last,other,live),"new grab acquires both layers");
    other=next;other.ticket.observedVictimPhase=.1f;Check(!ContinuingGrabLayers(last,other,live),"a real loop restart is played");
    other=next;++other.ticket.generation[1];Check(!ContinuingGrabLayers(last,other,live),"recycled performer reacquires its layer");
    Check(!ContinuingGrabLayers(last,next,{-1.f,.4f})&&!ContinuingGrabLayers(last,next,{.5f,1.f}),"absent and finished local layers reacquire");
    Check(!ContinuingGrabLayers(last,next,{0.f,0.f})&&!ContinuingGrabLayers(last,next,{.48f,.02f}),
          "stalled or out-of-step local performer is resynchronized");
    Lease lease{};lease.scope=7;lease.action=last.action;lease.stage=last;lease.wire=last.stage;lease.copy=17;lease.copyId=34;lease.playerHandle={13,7,0};
    auto edge=r232_tests::Example();edge.move=next;edge.sequence=next.stage;
    Check(SameGrabExit(lease,7,edge,17,lease.playerHandle,34)&&!SameGrabExit(lease,8,edge,17,lease.playerHandle,34)&&
          !SameGrabExit(lease,7,edge,17,{13,8,0},34),"return matches the same room and the same partner generation");
    const auto upright=r207_tests::Root(1,1,1,0);
    auto tilted=upright;tilted.rotation={.38268343f,0,0,.92387953f};
    FendOffDraw separate{upright,1150};
    Check(!separate.Follow(upright,tilted),"a differing roll or pitch cannot qualify by yaw alone");
    wchar_t path[MAX_PATH]{};
    const auto size=GetEnvironmentVariableW(L"NR_R234_FEND_OFF",path,MAX_PATH);
    if(!size)return;
    Check(size<MAX_PATH,"Shipyard fixture path");
    std::ifstream input{std::filesystem::path(path)};
    char kind{};Id action{},wire{};std::optional<bystander::Stage> previous;
    unsigned stages{},kept{},edges{};
    while(input>>kind>>action>>wire){
        if(kind=='G'){
            auto stage=r232_tests::Example().move;stage.action=action;stage.stage=wire;
            input>>stage.ticket.allocation>>stage.ticket.generation[0]>>stage.ticket.generation[1]>>stage.move>>stage.enemyMove>>stage.clips[0]>>stage.clips[1];
            input>>stage.seconds[0]>>stage.seconds[1];
            stage.reference=ReadPose(input);
            std::array<float,2> phases{};bool expected{};
            input>>stage.ticket.observedVictimPhase>>phases[0]>>phases[1]>>expected;
            const bool keep=previous&&ContinuingGrabLayers(*previous,stage,phases);
            Check(bool(input)&&keep==expected,"recorded stage acquires or continues the two exact live clips");
            ++stages;kept+=keep;previous=stage;
        }else{
            Check(kind=='E',"known replay record");
            const auto measured=ReadPose(input),owner=ReadPose(input),reset=ReadPose(input),ordinary=ReadPose(input);
            Check(Degrees(Yaw(reset)-Yaw(owner))>150.f,"old handoff reproduces the wrong release direction");
            for(bool host:{false,true}){
                auto f=r232_tests::Example();f.move.action=action;f.move.stage=wire-1;f.sequence=wire;
                f.grabbedPlayer=measured;f.infected=measured;
                const auto received=r232_tests::Exchange(f,host);
                FendOffDraw exit{*received.frame.grabbedPlayer,1150};
                Check(exit.Follow(measured,ordinary)&&r232_tests::Close(exit.pose,ordinary),"handoff selects the current owner movement");
                r233_tests::Rig rig;
                const auto shown=r233_tests::Apply(rig,reset,exit.pose);
                Check(std::hypot(shown.position[0]-owner.position[0],shown.position[1]-owner.position[1],shown.position[2]-owner.position[2])<.05f&&
                      Degrees(Yaw(shown)-Yaw(owner))<.1f,"rendered fend-off agrees with independently measured owner");
                ReturnLocator slot{7,action,wire-1,34,17,{13,7,0},Destination::PlayerStream};
                slot.wire=wire;slot.glide.from=measured;slot.fendOff=FendOffDraw{measured,1150};Handbacks handoff;
                const auto oldScope=scopeLive;scopeLive=+[](Id s){return s==7;};
                const auto oldLife=returnBodyAlive;returnBodyAlive=+[](const ReturnLocator& slot){return slot.entity==34;};
                handoff.Arm(slot,1000);
                Pose presented{};
                Check(handoff.Draw(Destination::PlayerStream,17,1030,ordinary,presented)&&presented==ordinary&&
                      handoff.GrabReturn(17,1030)->pose==ordinary,"ordinary movement and the attachment draw use the same owner transform");
                Check(handoff.GrabReturn(17,1149)&&!handoff.GrabReturn(17,1151)&&!handoff.GrabReturn(16,1100),"signed return expires and cannot draw another actor");
                Check(!handoff.Draw(Destination::PlayerStream,17,1151,ordinary,presented)&&!handoff.Armed(),"ordinary writer retires the bounded return");
                handoff.Arm(slot,2000);handoff.Cancel(17);
                Check(!handoff.Armed(),"superseding action retires the player's last grab draw");
                scopeLive=oldScope;returnBodyAlive=oldLife;
            }
            ++edges;
        }
    }
    Check(input.eof()&&stages==69&&kept==63&&edges==4,"two complete Shipyard grabs including their true segment changes");
    std::cout<<"PASS r234 both clicker grabs, 63 continuing layers and four fend-off draws on both observers\n";
}
}
