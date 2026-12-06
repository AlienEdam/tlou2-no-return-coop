#pragma once
#include "../src/animation_refusals.hpp"
#include "../src/melee_camera_events.hpp"

namespace r201_tests {
namespace events=standalone::melee_camera_events;
namespace cameras=standalone::r26_melee_camera;
namespace cmd=standalone::r97_commands;
namespace roots=standalone::r97_roots;
namespace mem=native_join::native;
using Id=std::uint64_t;
using r21_enemy_evaluation_fixture::Store;

inline std::vector<std::uint8_t> Frame(unsigned skeleton){
    std::vector<std::uint8_t> bytes{0x48};
    for(const auto field:{skeleton,19u,68u})
        for(unsigned i=0;i<4;++i)bytes.push_back(static_cast<std::uint8_t>(field>>(i*8)));
    bytes.push_back(0xff); // Valid rig with an invalid command version.
    return bytes;
}
inline void Animation(bool evidence){
    const auto body=std::make_unique<r80_pose_test::Body>(true);
    constexpr roots::Key key{20143,4213,2};
    const auto now=GetTickCount64(),us=standalone::r97_players::Micros();
    cmd::Actor actor{key,body->map.actor,body->map.id,54,body->generation,false,false,111,{71,72,1,1,1},0,true};
    auto bind=[&](bool on){cmd::SetActors(on?std::span<const cmd::Actor>(&actor,1):std::span<const cmd::Actor>{},false,key.scope,now);cmd::Refresh(key.scope,now);};
    cmd::Record r{};r.spawner=key.spawner;r.ordinal=key.occurrence;r.captureUs=1032000;
    auto send=[&](unsigned sequence,std::vector<std::uint8_t> payload,cmd::Arrival expected=cmd::Arrival::Refused){
        r.sequence=sequence;r.payload=std::move(payload);
        Check(cmd::ReceiveAuthenticated(key.scope,r,{},now+sequence)==expected,"actual ordinary receiver outcome");
    };
    bind(false);
    send(1,Frame(9001));send(2,Frame(9002));
    bind(true);
    for(unsigned i=0;i<3;++i)Check(roots::Push(key,i+1,1000000+16000*i,{},now-32+i*16,us-32000+i*16000),"warm r201 fixture clock");
    send(3,{0x48});send(4,Frame(9003));send(5,Frame(r80_pose_test::OtherBody));
    send(6,{0x4a});
    send(7,{0x49},cmd::Arrival::Stored);send(7,Frame(9004));
    actor.ownedHere=true;bind(true);send(8,Frame(9005));
    actor.ownedHere=false;bind(true);
    // Ending an observed victim phase sets the completion watermark without advancing the ordinary stream.
    cmd::Participant player{47,body->map.actor+16,3};
    cmd::Phase phase{key,52,actor.peerId,actor.id,actor.actor,actor.generation,false,player};
    phase.key.episode=12;
    cmd::SetActors(std::span<const cmd::Actor>(&actor,1),false,key.scope,now,player);
    cmd::Refresh(key.scope,now,phase);cmd::Refresh(key.scope,now+1);
    send(9,Frame(r80_pose_test::OtherBody));
    r.completed=12;send(10,Frame(9006));send(11,{0x48});
    bind(false);
    const auto bytes=cmd::Status();
    Check(bytes.find("\"unwrapFailure\":")!=std::string::npos&&bytes.find("bad command encoding")!=std::string::npos&&
          bytes.find("no current slot for occurrence")!=std::string::npos,"ordinary status describes both unbound and decoder failures");
    if(evidence)std::cout<<"r201 animation "<<bytes<<'\n';
    using namespace standalone::animation_refusals;
    Journal journal;standalone::animation_refusals::Sample example{};
    example.tick=12;example.scope=4;example.detail="fixture";
    for(unsigned i=0;i<35;++i){example.occurrence=i;example.sequence=i+1;journal.Add(Reason::Sequence,example,true);}
    journal.Add(Reason::Binding,example,false);
    auto snap=journal.Read();const auto seq=static_cast<unsigned>(Reason::Sequence);
    Check(snap.used==32&&snap.reasons[seq].first.sequence==1&&snap.reasons[seq].last.sequence==35&&
          snap.reasons[seq].count==35&&snap.overflow[seq]==3&&snap.noBinding[0]==1,"bounded occurrence attribution reconciles after capacity");
}
struct GuestScene : host_hit_fixture::Roster {
    bool dead{};
    ej::EnemyReading ReadEnemy(Id id)const{return dead&&id==6736?ej::EnemyReading{false,true}:reading;}
};
inline void GuestRoster(bool evidence){
    auto book=std::make_unique<ej::EnemyBook>();
    book->Configure(ej::Role::Join,true,ej::EnemyFollow::Off);book->Link(5,true);book->EnterStandaloneEncounter();
    GuestScene scene;
    for(Id id:{4213,6736,6453}){
        const auto key=book->NaturalSpawn(201).key;
        Check(book->RecordSpawn(key,77,id,ej::WaveSpawnRecipe,false,1100),"guest generated fixture enemy");
    }
    scene.now=1400;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
    ej::EnemyPage page{};
    Check(book->Build(1410,true,72,71,page)&&page.count==3,"guest live page includes three actors");
    page.role=ej::Role::Host;page.sender=71;page.receiver=72;book->Receive(page,1420);
    scene.dead=true;scene.now=1800;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
    const auto live=book->Json();book->Link(5,false);book->Link(0,false);const auto retained=book->Json();
    Check(retained.find("\"retained\":true")!=std::string::npos&&retained.find("\"paired\":3")!=std::string::npos&&
          retained.find("\"nativeDead\":1")!=std::string::npos&&!book->Local(4213).key&&
          !book->Build(2000,true,72,71,page),"teardown keeps a status-only guest snapshot");
    book->Link(0,false);Check(book->Json()==retained,"repeated teardown preserves the guest snapshot");
    book->Link(6,true);book->EnterStandaloneEncounter();const auto fresh=book->Json();
    Check(fresh.find("\"retained\":false")!=std::string::npos&&fresh.find("\"spawned\":0")!=std::string::npos,"new live guest roster starts empty");
    if(evidence)std::cout<<"r201 guest-live "<<live<<"\nr201 guest-ended "<<retained<<"\nr201 guest-new "<<fresh<<'\n';
}
struct Body {
    alignas(16) std::array<std::uint8_t,0x5540> bytes{};
    std::array<Id,2> slot{};
    Id address=reinterpret_cast<Id>(bytes.data());
    mem::Handle handle{};
    Body(Id id,unsigned generation){
        slot[1]=address;handle={reinterpret_cast<Id>(slot.data()),generation};
        Store(address+0x80,handle.slot);Store(address+0x94,generation);Store(address+0xc0,id);
    }
};
inline std::array<float,4>* rotation{};
inline unsigned setCalls{};
inline void* __fastcall StockSet(void* camera,const char*,unsigned,const char*,const void*,const void*,const void*){
    Check(GetLastError()==37,"camera preserves the incoming last error");
    ++setCalls;*rotation={0,.70710678f,0,.70710678f};SetLastError(81);return camera;
}
inline void __fastcall UpdateSet(void*,std::uintptr_t){
    SetLastError(37);cameras::Select<false>(rotation,nullptr,0,nullptr,nullptr,nullptr,nullptr);
    *rotation={0,0,0,1};
    SetLastError(37);cameras::Select<true>(rotation,nullptr,0,nullptr,nullptr,nullptr,nullptr);
}
inline bool LockStock(void*,const Id*,unsigned,Id* result,void*,Id){
    Check(GetLastError()==37,"look-lock forwards the incoming last error");
    ++setCalls;*rotation={0,.70710678f,0,.70710678f};*result=73;SetLastError(81);return false;
}
inline void ScriptLocks(Id base,Body& local,Body& partner,Body& target){
    namespace callbacks=partner_melee_camera_tests;
    namespace lock=standalone::partner_melee_camera;
    if(callbacks::records.empty())return;
    const auto object=base+lock::DisableObject;
    Check(VirtualAlloc(reinterpret_cast<void*>(object&~Id{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture command object");
    Store(object+8,base+lock::DisableNative);
    callbacks::Event e;bool found=false;
    for(const auto& rec:callbacks::records){
        callbacks::Load(e,rec);const auto* form=lock::AtCameraCommand(e.Current());
        if(form&&form->role==lock::Role::Attacker){found=true;break;}
    }
    Check(found,"recorded attacker look-lock template");
    for(Body* owner:{&local,&partner}){
        e.handles={owner->handle,target.handle,{},{}};
        Store(e.vm.reg[10]+0x1108,e.handles);
        mem::Read(owner->address+0xc0,e.vm.reg[1]);mem::Read(target.address+0xc0,e.vm.reg[2]);e.vm.reg[12]=object;
        const auto prior=setCalls;*rotation={0,0,0,1};SetLastError(37);
        const bool skipped=lock::Dispatch<&LockStock>(reinterpret_cast<void*>(object),&e.vm.reg[49],1,&e.vm.reg[12],reinterpret_cast<void*>(object),lock::CallFfReturn);
        const auto error=GetLastError();
        Check(owner==&partner?(skipped&&error==37&&e.vm.reg[12]==0&&prior==setCalls):
                              (!skipped&&error==81&&e.vm.reg[12]==73&&prior+1==setCalls),"archived script lock preserves stock and skipped decisions");
    }
}
inline void Camera(bool evidence){
    struct Region {void* data=VirtualAlloc(nullptr,0x92c0000,MEM_RESERVE,PAGE_NOACCESS);
        ~Region(){if(data)VirtualFree(data,0,MEM_RELEASE);}} region;
    const auto base=reinterpret_cast<Id>(region.data);
    Check(base!=0,"reserve owned camera fixture");
    for(Id offset:{0x41227b0u,events::CameraHandles}){
        Check(VirtualAlloc(reinterpret_cast<void*>((base+offset)&~Id{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"commit fixture globals");
    }
    const auto previousBase=mem::game;
    const auto host=standalone::guest_combat::activeHost.load(),world=standalone::enemies::worldActive.load(),allowed=native_join::shared.actorAllowed.load();
    auto previousSet=cameras::nativeSet;auto previousUpdate=cameras::nativeUpdate;mem::game=base;
    Body local{standalone::r21_enemy_evaluation::PlayerId,10},partner{standalone::r21_enemy_evaluation::PartnerId,11},target{8242,12},camera{20,13},action{21,14};
    Store(local.address,base+standalone::tw_player_locator::PlayerVtable);Store(partner.address,base+standalone::tw_player_locator::PlayerVtable);
    Store(base+0x41227b0,local.handle);Store(base+0x41227c0,partner.handle);
    alignas(16) std::array<std::uint8_t,0xc0> component{},type{};
    std::array<float,4> initial{0,0,0,1};
    const auto componentPtr=reinterpret_cast<Id>(component.data()),typePtr=reinterpret_cast<Id>(type.data());
    Store(camera.address+0x88,componentPtr);Store(componentPtr+8,typePtr);
    Store(componentPtr+0x61,std::uint16_t{0x101});Store(typePtr+0x28,Id{1});
    Store(base+events::LocatorTypeBit,0u);Store(base+events::CameraHandles,camera.handle);
    rotation=reinterpret_cast<std::array<float,4>*>(component.data()+0x80);Store(componentPtr+0x80,initial);
    alignas(16) std::array<std::uint8_t,0x150> controller{};
    const auto ctl=reinterpret_cast<Id>(controller.data());
    const auto pair=[&](Body& actor){
        Store(actor.address+0x3108,ctl);Store(ctl,base+standalone::tw_player_paired::ControllerTable);
        Store(ctl+0x118,actor.address);Store(ctl+0x130,action.handle);
        Store(action.address+0x1108,actor.handle);Store(action.address+0x1118,target.handle);
    };
    cameras::nativeSet=&StockSet;cameras::nativeUpdate=&UpdateSet;
    standalone::enemies::worldActive=true;native_join::shared.actorAllowed=true;
    Check(cameras::remoteUpdates.Prepare(),"prepare fiber-local camera requester");
    for(bool hostPc:{false,true}){
        standalone::guest_combat::activeHost=hostPc;
        for(Body* owner:{&local,&partner}){
            const bool remote=owner==&partner;pair(*owner);
            *rotation=initial;auto prior=setCalls;
            SetLastError(37);cameras::Update(nullptr,owner->address);
            Check(setCalls==prior+(remote?0u:2u)&&GetLastError()==(remote?37u:81u),"set and reset decisions preserve camera ownership and error");
            for(unsigned site=0;site<cameras::directCalls.size();++site){
                const auto selector=base+cameras::MeleeSelector;
                const auto source=site==3?ctl:owner->address;
                *rotation=initial;prior=setCalls;SetLastError(37);
                const auto result=cameras::SelectDirect(rotation,nullptr,0,nullptr,&selector,nullptr,nullptr,source,site);
                Check(result==(remote?nullptr:rotation)&&setCalls==prior+(remote?0u:1u)&&GetLastError()==(remote?37u:81u),"direct selection preserves stock or suppression");
            }
        }
    }
    ScriptLocks(base,local,partner,target);
    const auto before=cameras::Stats();auto other=base+1;SetLastError(37);
    cameras::SelectDirect(rotation,nullptr,0,nullptr,&other,nullptr,nullptr,local.address,0);
    Check(before==cameras::Stats(),"a non-melee direct call emits no melee decision");
    auto stale=camera.handle;++stale.generation;Store(base+events::CameraHandles,stale);
    SetLastError(37);cameras::Update(nullptr,partner.address);
    const auto result=cameras::Stats();
    Check(result.find("\"lookBefore\":null,\"lookAfter\":null")!=std::string::npos&&result.find("\"target\":8242")!=std::string::npos,"unavailable camera readings stay unknown and verified targets are retained");
    if(evidence)std::cout<<"r201 camera "<<result<<'\n';
    auto bounded=std::make_unique<events::Journal>();
    events::Event event{};event.seat=events::Seat::Physical;event.site=events::Site::Set;
    for(unsigned i=0;i<24;++i)bounded->Add(event);
    event.seat=events::Seat::Partner;bounded->Add(event);
    const auto history=bounded->Json();
    Check(history.find("\"total\":25")!=std::string::npos&&history.find("\"serial\":16,")==std::string::npos&&
          history.find("\"serial\":17,")!=std::string::npos&&history.find("\"serial\":25,")!=std::string::npos,"camera buckets evict the oldest decision in the same route and role");
    cameras::remoteUpdates.Close();cameras::nativeSet=previousSet;cameras::nativeUpdate=previousUpdate;rotation=nullptr;
    mem::game=previousBase;standalone::guest_combat::activeHost=host;standalone::enemies::worldActive=world;native_join::shared.actorAllowed=allowed;
}
inline void Run(bool evidence=false){
    Animation(evidence);GuestRoster(evidence);Camera(evidence);
    std::puts("PASS r201 ordinary animation refusals, guest roster teardown and melee camera decisions are attributable");
}
}
