#pragma once
#include "enemy_motion.hpp"
#include "../src/enemy_motion_writers.hpp"

namespace enemy_motion_tests {
namespace writes=standalone::motion_writes;

// The independent LAN and PC1 rig samples bracket PC1 frames 18281-18282.
// Only the two candidate calls and their times are supplied by this fixture.
inline constexpr Point LanRoot{-89.4583206f,3.73300624f,187.001465f};
inline constexpr Point PcLanding{-83.881897f,3.73299694f,207.854294f};
struct ReplayRead {
    inline static Id frame{},us{};
    static Id Frame(){return frame;}
    static Id Time(){return ++us;}
    static std::optional<Point> Position(Id actor,bool matrix){
        return matrix?writes::NativeRead::Position(actor,true):writes::PointAt(actor+0x130);
    }
};
inline void WriterReplay(){
    const auto fixture=FixtureFolder();
    namespace en=standalone::enemies;
    namespace animEnemy=standalone::enemy_animation;
    namespace pin=standalone::retail::motion_writer;
    const auto wasActive=en::worldActive.exchange(true),wasHost=animEnemy::host.exchange(false);
    const auto priorPractice=native_join::practiceProfile.exchange(false);
    const auto oldScope=en::scopeVersion.exchange(73);
    const auto oldGame=native::game;native::game=0x140000000ull;
    auto& journal=motion::journal;
    const motion::Room room{31,42,1,1};
    NavigationActor body(0,38774);
    alignas(16) std::array<std::byte,0x200> rig{};
    const Id actor=body.Address(),instance=reinterpret_cast<Id>(rig.data());
    const Id resource=instance+0x100,model=actor+0x200,guestId=14514635994184636453ull;
    const auto set=[](Id address,const auto& value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));};
    set(actor+0xc0,guestId);set(actor+0x1b0,model);set(actor+0x1c0,instance);set(instance+0x28,resource);
    set(actor+0x12c,1.f); // identity rotation in the fixture's unparented BoundFrame
    set(actor+0x130,LanRoot);set(actor+0x1d60,LanRoot);
    const anim::Matrix initial{1,0,0,0,0,1,0,0,0,0,1,0,LanRoot[0],LanRoot[1],LanRoot[2],1};
    set(instance+0x40,initial);
    motion::Actor who{room,5454861603677196160ull,guestId,guestId,0,38774,2,false,actor,body.handle.slot,instance,model};
    const auto flush=[&](motion::Journal& source,const char* seat){
        source.SetRoom({});
        source.Drain([&](const std::string& batch){
            if(!fixture.empty()){
                const auto directory=fixture/"writers"/seat;std::filesystem::create_directories(directory);
                std::ofstream out(directory/(std::string(seat)=="LAN"?"NoReturnCoop.enemy-motion.11.22.jsonl":"NoReturnCoop.enemy-motion.33.44.jsonl"),std::ios::binary);
                out<<batch;out.close();Check(bool(out),"write captured writer fixture");
            }
            return true;
        });
    };
    journal.SetRoom(room);
    journal.Timing(false,100,102);journal.Timing(false,2100,2102);
    // The native handle still resolves when the last draw recorded an older body address and model.
    auto prior=who;prior.bodyAddress=actor+16;prior.model=model+16;
    ReplayRead::frame=18281;ReplayRead::us=1000000;
    journal.Observe({prior,ReplayRead::frame,ReplayRead::Time(),ReplayRead::Position(actor,true),{},1,true,true,LanRoot,LanRoot});
    ReplayRead::frame++;ReplayRead::us+=3100;
    using writes::Input;
    {
        const Id parentHandle=97;
        set(actor+0x108,parentHandle);
        writes::Probe<ReplayRead> local;
        local.Begin(actor,Input::Local,"local pose",native::game+pin::RootLocalPoseReturn,reinterpret_cast<Id>(&PcLanding));
        Check(local.call.beginUs&&local.call.submitted==PcLanding&&!local.call.submittedInWorld,
              "a parented local input cannot establish a world-space translation");
        set(actor+0x108,Id{});
        writes::Probe<ReplayRead> rebound;
        rebound.Begin(actor,Input::Local,"local pose",native::game+pin::RootLocalPoseReturn,reinterpret_cast<Id>(&PcLanding));
        set(actor+0x108,parentHandle);rebound.End();
        Check(rebound.call.beginUs&&!rebound.call.submittedInWorld,"a changed parent invalidates the original world-space comparison");
        set(actor+0x108,Id{});
    }
    const auto bodyStarts=journal.rootLocalMetreSteps.load(),matrixStarts=journal.jobMatrixMetreSteps.load();
    unsigned bodyCalls{},matrixCalls{};
    SetLastError(23);
    const auto returned=writes::AroundBody<ReplayRead>(actor,Input::Local,"local pose",native::game+pin::RootLocalPoseReturn,
        reinterpret_cast<Id>(&PcLanding),[&]{
            Check(GetLastError()==23,"incoming last error arrives at body setter");
            ++bodyCalls;set(actor+0x130,PcLanding);SetLastError(35);return Id{79};
        });
    Check(returned==79&&bodyCalls==1&&GetLastError()==35&&journal.rootLocalMetreSteps==bodyStarts+1&&
          ReplayRead::Position(actor,true)==LanRoot,"body setter returns stock exactly once while the rig is still at the prior draw");
    auto landing=initial;std::copy(PcLanding.begin(),PcLanding.end(),landing.begin()+12);
    ReplayRead::us+=1600;
    SetLastError(42);
    writes::AroundMatrix<ReplayRead>(instance+0x40,reinterpret_cast<Id>(landing.data()),true,native::game+pin::JobMatrixReturn,
        [&](Id destination,Id source,bool invalidate){
            Check(GetLastError()==42&&invalidate&&source==reinterpret_cast<Id>(landing.data())&&destination==instance+0x40,
                  "matrix writer preserves the actual destination, source and cache flag");
            ++matrixCalls;std::memcpy(reinterpret_cast<void*>(destination),reinterpret_cast<const void*>(source),sizeof(landing));
            SetLastError(51);
        });
    Check(GetLastError()==51&&matrixCalls==1&&journal.jobMatrixMetreSteps==matrixStarts+1,"matrix writer forwards stock once");
    const auto drawn=ReplayRead::Position(actor,true);
    Check(drawn==PcLanding&&motion::Distance(*drawn,LanRoot)>21.58f,"completed matrix moves away from the independent LAN root");
    journal.Observe({who,18282,1016000,drawn,{},1,true,true,PcLanding,LanRoot});
    const auto changed=journal.writerChanges[1].load(),invalid=journal.writerInvalid.load();
    writes::Probe<ReplayRead> stale;
    stale.Begin(instance+0x40,Input::Matrix,"test store",0,reinterpret_cast<Id>(&initial[12]));
    set(actor+0x94,body.handle.generation+1);set(instance+0x40,initial);stale.End();
    Check(journal.writerChanges[1]==changed&&journal.writerInvalid==invalid+1,"a recycled handle cannot sign the matrix readback");
    flush(journal,"PC1");
    Check(!journal.WatchedRig(instance).handle,"closing a room retires the writer enrollment");
    // Exercise the actual setter and matrix wrappers with the optional human trace off.
    set(actor+0x94,body.handle.generation);
    const auto optionalTrace=standalone::human_melee_trace::enabled.exchange(false);
    for(bool onHost:{false,true})for(unsigned family:{motion::Human,2u}){
        who.host=onHost;who.kind=family;animEnemy::host=onHost;
        set(actor+0x130,LanRoot);set(instance+0x40,initial);
        journal.SetRoom(room);ReplayRead::us+=20000;++ReplayRead::frame;
        journal.Observe({who,ReplayRead::frame,ReplayRead::Time(),LanRoot,{},-1,true,true});
        ++ReplayRead::frame;unsigned calls=0;
        SetLastError(17);
        const auto result=writes::AroundBody<ReplayRead>(actor,Input::World,"fixture world",native::game+234,
            reinterpret_cast<Id>(&PcLanding),[&]{
                Check(GetLastError()==17,"unchanged setter input");++calls;set(actor+0x130,PcLanding);SetLastError(18);return Id{87};
            });
        Check(result==87&&GetLastError()==18,"unchanged body result");
        writes::AroundMatrix<ReplayRead>(instance+0x40,reinterpret_cast<Id>(landing.data()),false,native::game+235,
            [&](Id dest,Id src,bool dirty){
                Check(GetLastError()==18&&!dirty&&dest==instance+0x40&&src==reinterpret_cast<Id>(landing.data()),"unchanged matrix inputs");
                ++calls;set(dest,landing);SetLastError(19);
            });
        Check(GetLastError()==19&&calls==2&&ReplayRead::Position(actor,true)==PcLanding,"stock writes run once");
        journal.Observe({who,ReplayRead::frame,ReplayRead::Time(),PcLanding,{},-1,true,true});
        journal.SetRoom({});std::string evidence;
        journal.Drain([&](const std::string& batch){evidence=batch;return true;});
        const auto position=evidence.find("\"pairMotion\":[");
        Check(position!=std::string::npos&&evidence.find("\"callerRva\":234",position)!=std::string::npos&&
              evidence.find("\"callerRva\":235",position)!=std::string::npos&&
              evidence.find("\"event\":\"next visible\"",position)!=std::string::npos,"always-on body and matrix evidence reaches the next visible draw");
    }
    standalone::human_melee_trace::enabled=optionalTrace;
    who.kind=2;
    std::puts("PASS r798 body and rig writers on host and guest human and infected actors with optional trace disabled");
    motion::Journal host;host.SetRoom(room);host.Timing(true,100,151);host.Timing(true,2100,2151);
    who.host=true;who.generation=37598;
    for(unsigned i=0;i<7;++i)host.Observe({who,20000+i,1018000+i*16000,ReadEvaluated(LanRoot),{},-1,true,true});
    flush(host,"LAN");
    native::game=oldGame;en::scopeVersion=oldScope;native_join::practiceProfile=priorPractice;
    en::worldActive=wasActive;animEnemy::host=wasHost;
    std::cout<<"PASS r324 witnessed body and matrix writes reproduce the 21.586 m guest departure against LAN and reject a recycled handle\n";
}
}
