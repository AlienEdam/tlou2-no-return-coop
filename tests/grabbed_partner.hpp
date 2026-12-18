#pragma once
#include "clicker_grab_roots.hpp"
#include "../src/bystander_lease.hpp"
#include "../src/victim_root.hpp"

namespace r233_tests {
using namespace standalone;
using namespace bystander;
// A player rig can exceed the infected rig limit. Model-space joints must be
// untouched; only previously warm attachment joints and core worlds are solved.
struct Rig {
    alignas(16) std::array<std::byte,64> prefix{};
    player_math::Matrix root{};
    std::array<std::uint64_t,8> mask{};
    std::array<std::array<float,3>,320> joints{};
    Rig(){mask.back()=0;mask[4]=1ull<<8;}
};
static_assert(offsetof(Rig,root)==64);
inline void* __fastcall Joint(void* root,unsigned i){
    auto& rig=*reinterpret_cast<Rig*>(reinterpret_cast<std::byte*>(root)-offsetof(Rig,root));
    rig.mask[i/64]|=1ull<<(i%64);
    for(unsigned k=0;k<3;++k)rig.joints[i][k]=rig.root[12+k]+rig.root[k]*float(i);
    return rig.joints[i].data();
}
inline Pose Apply(Rig& rig,const Pose& old,const Pose& wanted){
    const auto original=player_math::MatrixFrom({old.position,old.rotation},{1.04f,.98f,1.01f});
    rig.root=original;
    player_math::Pose basis{};
    Check(player_math::RigidRoot(rig.root,basis),"grab reads the displaced displayed root");
    const auto actual=pair_alignment::FromNative(basis.position,basis.rotation);
    player_math::Matrix corrected{};
    Check(victim_root::Rebase(original,actual,wanted,corrected),"grab keeps evaluated skeleton scale and facing");
    const victim_root::Buffers buffers{reinterpret_cast<std::uintptr_t>(&rig),reinterpret_cast<std::uintptr_t>(rig.mask.data()),320,6};
    Check(victim_root::Replace<512>(buffers,original,corrected,&Joint),"grab re-evaluates the grabbed partner's world joints");
    Check(rig.mask[0]==63&&rig.mask[4]==(1ull<<8)&&!rig.mask[1]&&
          std::abs(rig.joints[264][2]-(corrected[14]+264.f*corrected[2]))<.001f,"bound attachment follows its native joint");
    Check(player_math::RigidRoot(rig.root,basis),"grab reads back the visible root");
    return pair_alignment::FromNative(basis.position,basis.rotation);
}
inline void EscapeHandoffs(){
    wchar_t path[MAX_PATH]{};
    const auto length=GetEnvironmentVariableW(L"NR_R233_GRAB_EXITS",path,MAX_PATH);
    if(!length)return;
    Check(length<MAX_PATH,"escape replay path fits");
    std::ifstream file{std::filesystem::path(path)};
    Id action{},wire{};unsigned cases{};
    while(file>>action>>wire){
        std::array<Pose,3> poses{};
        for(auto& p:poses){
            for(unsigned i=0;i<3;++i)file>>p.position[i];
            for(auto& q:p.rotation)file>>q;
            Check(bool(file)&&ValidPose(p),"recorded clicker escape poses are valid");
        }
        const auto& [exit,firstTarget,later]=poses;
        Handback old{},escape{};old.from=escape.from=exit;
        ClickerEscapeOffset offset{};
        Pose ordinary{},corrected{};
        Check(old.Draw(firstTarget,1000,ordinary)&&escape.Draw(firstTarget,1000,corrected,false,&offset)&&
              r232_tests::Close(corrected,exit)&&r232_tests::Close(ordinary,exit),"both routes begin at the recorded visible exit");
        auto partial=firstTarget;
        for(unsigned i=0;i<3;++i)partial.position[i]=(exit.position[i]+firstTarget.position[i])*.5f;
        Check(escape.Draw(partial,1060,corrected,false,&offset)&&std::abs(offset.remainingPosition-.5f)<.001f,
              "only the remaining component of the original difference is corrected");
        Check(escape.Draw(exit,1120,corrected,false,&offset)&&r232_tests::Close(corrected,exit)&&offset.remainingPosition<.001f&&
              old.Draw(exit,1120,ordinary)&&!r232_tests::Close(ordinary,exit),"a returning native locator cannot receive the original offset twice");
        Check(escape.Draw(later,1250,corrected,false,&offset)&&r232_tests::Close(corrected,later)&&
              old.Draw(later,1250,ordinary)&&!r232_tests::Close(ordinary,later),"subsequent ordinary movement follows its own target");
        Check(escape.Draw(firstTarget,1350,corrected,false,&offset)&&r232_tests::Close(corrected,firstTarget),
              "reversing direction cannot resurrect the released correction");
        Check(!escape.Draw(later,2000,corrected,false,&offset),"the ordinary writer takes over at expiry");
        Handbacks handoffs;
        ReturnLocator slot{1,action,wire,77,33,{45,2,0},Destination::RunnerAI};
        slot.wire=wire;slot.glide=escape;slot.escape=offset;slot.provenance.target={11,77,77,0};handoffs.Arm(slot,1000.);
        bystander::Stage successor{};successor.action=wire+1;successor.stage=wire+1;successor.target=slot.provenance.target;
        handoffs.RouteToStream(1,successor,wire+1,77,slot.handle,slot.body);
        Check(!handoffs.Holds(Destination::RunnerAI,slot.body),"a succeeding signed move immediately displaces the sampled AI return");
        ++cases;
    }
    Check(file.eof()&&cases==2,"both recorded clicker escapes exercised");
    std::cout<<"PASS r233 clicker escape releases the original offset as ordinary navigation catches up, both recorded returns\n";
}
inline void Run(){
    EscapeHandoffs();
    Lease lease{};
    lease.scope=1;lease.action=lease.stage.action=7;lease.copy=31;lease.wire=34;lease.writer=Writer::Authored;
    lease.grabbedPlayerRig=r207_tests::Root(3,0,2,90);lease.grabRigThrough=120;
    Check(HasGrabRig(lease,31,120)&&!HasGrabRig(lease,31,121)&&!HasGrabRig(lease,30,119),"grab draw belongs to the current observer copy and sample");
    {
        Rig rig;
        const auto moved=r207_tests::Root(-2,1,4,-35);
        rig.root=player_math::MatrixFrom({moved.position,moved.rotation},{1,1,1});
        const auto before=rig.root;
        const auto render=[&]{
            if(HasGrabRig(lease,31,105))Apply(rig,moved,*lease.grabbedPlayerRig);
        };
        lease.gap.Miss(100);render();
        Check(rig.root==before&&lease.roles==3&&lease.grabbedPlayerRig,"paused grab moved the partner or lost its layers");
        lease.gap={};render();
        Check(rig.root!=before,"verified partner placement did not resume");
        std::puts("PASS r601 S7 displaced partner rig stays put during a gap and moves on verified recovery");
    }
    lease.roles=2;Check(!HasGrabRig(lease,31,100),"a released player layer cannot move its rig");lease.roles=3;
    lease.victim=1;Check(!HasGrabRig(lease,31,100),"a player execution is independent");lease.victim=0;
    lease.writer=Writer::OwnerStream;Check(!HasGrabRig(lease,31,100),"a signed stream exit returns the partner to ordinary placement");
    Rig check;
    const auto old=r207_tests::Root(1,0,5,-60),next=r207_tests::Root(0,0,8,135);
    Check(r232_tests::Close(Apply(check,old,next),next),"partner output follows its own measured grab root");
    wchar_t path[MAX_PATH]{};
    const auto length=GetEnvironmentVariableW(L"NR_R233_GRAB_RIG",path,MAX_PATH);
    if(!length)return;
    Check(length<MAX_PATH,"grab replay path fits");std::ifstream file{std::filesystem::path(path)};
    Id action{},stage{},wire{};unsigned rows{},oldMisses{};
    while(file>>action>>stage>>wire){
        std::array<Pose,4> poses{};
        for(auto& p:poses){
            for(unsigned i=0;i<3;++i)file>>p.position[i];
            for(auto& q:p.rotation)file>>q;
            Check(bool(file)&&ValidPose(p),"grab replay requires measured roots");
        }
        const auto& [previous,infected,oldObserver,following]=poses;
        oldMisses+=!r232_tests::Close(oldObserver,following);
        for(bool host:{false,true}){
            auto f=r232_tests::Example();f.move.action=action;f.move.stage=stage;f.sequence=wire-1;
            f.grabbedPlayer=previous;f.infected=infected;
            const auto received=r232_tests::Exchange(f,host);
            GrabPlacement placement;
            const auto target=placement.Draw(0,received.frame,true,true,oldObserver,oldObserver);
            Rig rig;
            Check(target&&r232_tests::Close(Apply(rig,oldObserver,*target),following),"grabbed partner matches the owner's next independent draw");
        }
        ++rows;
    }
    Check(file.eof()&&rows==65&&oldMisses==55,"both r232 grabs reproduced");
    std::cout<<"PASS r233 grabbed partner render and world joints on both observers, 65 next draws, 55 prior misses\n";
}
}
