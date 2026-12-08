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
    set(actor+0x130,LanRoot);set(actor+0x1d60,LanRoot);
    const anim::Matrix initial{1,0,0,0,0,1,0,0,0,0,1,0,LanRoot[0],LanRoot[1],LanRoot[2],1};
    set(instance+0x40,initial);
    motion::Actor who{room,5454861603677196160ull,guestId,guestId,0,38774,2,false,actor,body.handle.slot,instance,model};
    const auto flush=[&](motion::Journal& source,const char* seat){
        source.SetRoom({});
        source.Drain([&](const std::string& batch){
            if(!fixture.empty()){
                const auto directory=fixture/"writers"/seat;std::filesystem::create_directories(directory);
                std::ofstream out(directory/(std::string(seat)=="LAN"?"NoReturnStandalone.enemy-motion.11.22.jsonl":"NoReturnStandalone.enemy-motion.33.44.jsonl"),std::ios::binary);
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
    writes::Probe<ReplayRead> setter;
    ReplayRead::frame++;ReplayRead::us+=3100;
    setter.Begin(actor,false,"local pose",native::game+pin::RootLocalPoseReturn,reinterpret_cast<Id>(&PcLanding));
    set(actor+0x130,PcLanding);setter.End();
    Check(setter.call.beginUs&&setter.call.before==LanRoot&&setter.call.after==PcLanding&&
          setter.call.otherAtEntry==LanRoot&&setter.call.navigationResult==LanRoot,"observed body moves first under the surviving handle");
    auto landing=initial;std::copy(PcLanding.begin(),PcLanding.end(),landing.begin()+12);
    writes::Probe<ReplayRead> matrix;
    ReplayRead::us+=1600;
    matrix.Begin(instance+0x40,true,"frame group matrix commit",native::game+pin::JobMatrixReturn,reinterpret_cast<Id>(&landing[12]));
    set(instance+0x40,landing);matrix.End();
    const auto drawn=ReplayRead::Position(actor,true);
    Check(matrix.call.before==LanRoot&&matrix.call.submitted==PcLanding&&matrix.call.otherAtEntry==PcLanding&&
          drawn==PcLanding&&motion::Distance(*drawn,LanRoot)>21.58f,"completed matrix moves away from the independent LAN root");
    journal.Observe({who,18282,1016000,drawn,{},1,true,true,PcLanding,LanRoot});
    const auto changed=journal.writerChanges[1].load(),invalid=journal.writerInvalid.load();
    writes::Probe<ReplayRead> stale;
    stale.Begin(instance+0x40,true,"test store",0,reinterpret_cast<Id>(&initial[12]));
    set(actor+0x94,body.handle.generation+1);set(instance+0x40,initial);stale.End();
    Check(journal.writerChanges[1]==changed&&journal.writerInvalid==invalid+1,"a recycled handle cannot sign the matrix readback");
    flush(journal,"PC1");
    Check(!journal.WatchedRig(instance).handle,"closing a room retires the writer enrollment");
    motion::Journal host;host.SetRoom(room);host.Timing(true,100,151);host.Timing(true,2100,2151);
    who.host=true;who.generation=37598;
    for(unsigned i=0;i<7;++i)host.Observe({who,20000+i,1018000+i*16000,ReadEvaluated(LanRoot),{},-1,true,true});
    flush(host,"LAN");
    native::game=oldGame;en::scopeVersion=oldScope;native_join::practiceProfile=priorPractice;
    en::worldActive=wasActive;animEnemy::host=wasHost;
    std::cout<<"PASS r324 witnessed body and matrix writes reproduce the 21.586 m guest departure against LAN and reject a recycled handle\n";
}
}
