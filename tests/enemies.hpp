#pragma once
#include "../src/enemies.hpp"
#include "peer_damage.hpp"

namespace enemy_fixture {
namespace en=standalone::enemies;
namespace anim=standalone::enemy_animation;
namespace pose=nr_enemy::pose;
struct InfectedRenderClock {
    inline static std::uint64_t frame{};
    standalone::ordinary_transition::Clock old=standalone::ordinary_transition::frameClock.exchange(+[]{return frame;});
    ~InfectedRenderClock(){standalone::ordinary_transition::frameClock=old;}
};
// The two-process test drives the stock type-8 and post-0x10 callbacks over
// actual authenticated packets. Only the retail locator and joint leaves are
// replaced. Each process owns a different infected object, handle and rig.
struct InfectedActor {
    alignas(16) std::array<std::uint8_t,0x4800> body{};
    alignas(16) std::array<std::uint8_t,0x180> instance{};
    alignas(16) std::array<std::uint8_t,0x90> resource{};
    alignas(16) std::array<std::uint8_t,0x150> hierarchy{};
    alignas(16) std::array<std::uint64_t,6> names{23,0,31,0,37,0};
    alignas(16) std::array<pose::LocalJoint,3> locals{};
    alignas(16) std::array<pose::JointMatrix,3> models{};
    alignas(16) std::array<pose::NativePose,3> worlds{};
    std::uint64_t modelMask{},worldMask{};
    std::array<std::uint8_t,0x90> behavior{};std::array<std::uint8_t,0x40> perception{};
    std::array<std::uintptr_t,2> handle{},behaviors{},index{};
    std::array<std::uint8_t,0x1d0> callback{};
    std::uint32_t generation{};
    template<class Buffer,class Value> static void Put(Buffer& buffer,unsigned at,const Value& value){
        std::memcpy(reinterpret_cast<std::uint8_t*>(buffer.data())+at,&value,sizeof value);
    }
    template<class Buffer> static std::uintptr_t Address(Buffer& buffer){return reinterpret_cast<std::uintptr_t>(buffer.data());}
    explicit InfectedActor(bool guest):generation(guest?17u:11u){
        const auto id=guest?987ULL:111ULL,look=guest?71ULL:54ULL;
        handle[1]=Address(body);Put(body,0x80,Address(handle));index[0]=Address(behavior);behaviors[1]=Address(index);
        Put(body,0,anim::game+0x2b9c020);Put(body,0x94,generation);Put(body,0xc0,id);Put(body,0x180,look);
        Put(body,0x1c0,Address(instance));Put(body,0x3008,Address(behaviors));Put(body,0x3038,Address(perception));
        Put(body,0x31a0,Address(instance));body[0x4560]=4;perception[0x38]=1;behavior[0x84]=5;
        Put(callback,0x1b8,Address(handle));Put(callback,0x1c0,generation);
        Put(instance,0x28,Address(resource));Put(instance,0xd8,Address(hierarchy));Put(instance,0x138,Address(names));
        Put(instance,0xe0,Address(locals));Put(instance,0xe8,Address(worlds));Put(instance,0xf0,Address(models));
        Put(instance,0x80,reinterpret_cast<std::uintptr_t>(&modelMask));Put(instance,0xa0,reinterpret_cast<std::uintptr_t>(&worldMask));
        Put(resource,0x50,Address(hierarchy));Put(resource,0x68,Address(names));Put(resource,0x34,guest?77u:44u);Put(resource,0x48,3u);
        Put(hierarchy,0x2c,0x70u);Put(hierarchy,0x3c,0x90u);Put(hierarchy,0x80,std::uint16_t{3});Put(hierarchy,0x82,std::uint16_t{3});
        Put(hierarchy,0xa4,0x50u);for(int i=0;i<3;++i)Put(hierarchy,0xe4+16u*static_cast<unsigned>(i),i-1);
    }
    void Evaluated(const pose::NativePose& rig){
        Put(instance,0x40,standalone::player_math::MatrixFrom({rig.position,rig.rotation}));
    }
    static inline void (*afterRead)(){};
    static pose::NativePose* __fastcall Read(void* locator,pose::NativePose* out){
        std::memcpy(out,static_cast<std::uint8_t*>(locator)+0x30,sizeof *out);
        if(afterRead){auto f=afterRead;afterRead=nullptr;f();}return out;
    }
    static void __fastcall Write(void* actor,const pose::NativePose* target){
        std::memcpy(static_cast<std::uint8_t*>(actor)+0x130,target,sizeof *target);
    }
    static inline unsigned getterCalls{};
    static void* __fastcall Joint(void* instanceRoot,unsigned index){
        auto* inst=static_cast<std::uint8_t*>(instanceRoot)-0x40;std::uint64_t* mask{};
        std::memcpy(&mask,inst+0xa0,sizeof mask);*mask|=(1ULL<<(index+1))-1;++getterCalls;return inst;
    }
    pose::NativePose Position(){pose::NativePose p;Read(body.data()+0x100,&p);return p;}
};
inline pose::NativePose MovingInfected(bool turn){
    pose::NativePose p;p.position={turn?12.75f:12.f,2.f,4.5f,1};
    if(turn)p.rotation={0,.70710678f,0,.70710678f};return p;
}
struct PairNpcPose {
    bool guest,first{},turned{},offensive{},defensive{},resumed{};
    bool joinedSmoothly{},returnedSmoothly{},sawLowJoint{},sawHighJoint{},authoredStart{},authoredLunge{};
    std::uint64_t began{},fightAt{};InfectedActor npc;PeerDamage damage;
    explicit PairNpcPose(bool joining):guest(joining),npc(joining){
        auto divergent=MovingInfected(false);divergent.position[0]+=16.717f;divergent.rotation={0,1,0,0};
        npc.locals[0].position[1]=joining?1.75f:.20f;
        npc.locals[1].position[1]=joining?.90f:.60f;
        InfectedActor::Write(npc.body.data(),&divergent);
        anim::readNativeRoot=InfectedActor::Read;anim::worldJoint=InfectedActor::Joint;en::writeNativeRoot=InfectedActor::Write;anim::presentRoot=en::PresentRoot;
        anim::localRootShown=en::ObserveLocalRoot;
        en::Configure(!guest);
    }
    void Pair(const ej::Digest& key){en::Pair(key);}
    bool Receive(std::span<const std::uint8_t> bytes,const sockaddr_in& from,const ej::Address& peer,std::uint64_t now){return en::Receive(bytes,from,peer,now);}
    template<class Transmit> void Send(std::uint64_t now,Transmit&& transmit){damage.Send(now,transmit);}
    bool Complete()const{return damage.Complete(guest)&&first&&turned&&offensive&&defensive&&resumed&&authoredStart&&authoredLunge&&
        (!guest||(joinedSmoothly&&returnedSmoothly&&sawLowJoint&&sawHighJoint));}
    void Step(ej::Session& session,ej::EnemyBook& book,bool encounter,std::uint64_t now){
        const auto epoch=book.TrialEpoch();
        const nr_enemy::Link link{guest?session.PeerBoot():session.Boot(),guest?session.Boot():session.PeerBoot(),
            session.CurrentSeq(),epoch,now,session.Following()&&session.PeerPresent(now),!guest,encounter};
        en::channel.LinkState(link);
        const auto v=book.TrialView(921,0);
        namespace melee=standalone::paired_melee;
        if(!link.Fresh(now)||!v.key||!v.paired||!v.alive||!v.peerAlive||v.friendly){anim::active=false;en::worldActive=false;melee::channel.Observe({});return;}
        nr_enemy::Binding b{};Check(nr_enemy::RawBinding(InfectedActor::Address(npc.body),b)&&b.id==v.key.id,"paired native enemy ID belongs to this PC");
        std::array<anim::Map,anim::Slots> mappings{};const auto scope=en::scopeVersion.load();mappings[0]=anim::Mapping(b,v.key,scope,v.peerId);
        anim::MapActors(mappings,1,!guest);anim::activeScope=scope;anim::active=true;en::worldActive=true;
        if(guest)damage.Receive(v,b,scope,now);else damage.Offer(link,v,now);
        if(!began)began=now;
        melee::Local action;action.scope=melee::From(link);action.version=scope;action.host=!guest;action.at=now;
        action.observed=!guest;
        if(!guest){
            melee::channel.Observe(action);
            const bool turn=((now-began)/400)%2!=0;const auto hostRoot=MovingInfected(turn);
            standalone::r97_melee::VisualPhase phase{};
            phase.host=true;phase.scope=scope;phase.spawner=v.key.spawner;phase.ordinal=v.key.occurrence;
            phase.episode=211;phase.name=212;phase.hostId=v.key.id;phase.guestId=v.peerId;
            phase.enemyActor=b.actor;phase.enemyGeneration=b.generation;
            standalone::r97_roots::Pose relative{};relative.position[0]=turn?1.25f:0.f;
            en::CaptureAttackRoot(mappings[0],hostRoot,phase,relative,now,static_cast<std::uint32_t>(anim::Micros()));
            if(turn)authoredLunge=true;else authoredStart=true;
            InfectedActor::Write(npc.body.data(),&hostRoot);npc.locals[2].rotation=hostRoot.rotation;
            npc.locals[0].position[1]=turn?.55f:.20f;
            const auto stockScale=npc.locals[2].scale,stockPosition=npc.locals[2].position,stockRootJoint=npc.locals[0].rotation;
            const auto previous=melee::channel.hostFrames.load();
            anim::Render(npc.callback.data(),8,true);anim::Render(npc.callback.data(),0x10,false);
            if(melee::channel.hostFrames.load()>previous){
                Check(en::RootMatches(npc.Position(),hostRoot)&&npc.locals[2].scale==stockScale&&npc.locals[2].position==stockPosition&&
                      npc.locals[0].rotation==stockRootJoint,"guest paired move only changes the named non-root host rotations");
                if(std::fabs(npc.locals[2].rotation[0]-.70710678f)<.005f)offensive=true;
                if(std::fabs(npc.locals[2].rotation[2]-.70710678f)<.005f)defensive=true;
            }else if(offensive&&defensive&&npc.locals[2].rotation==hostRoot.rotation)resumed=true;
            const auto& outgoing=anim::slots[0].published;
            if(outgoing.owner==mappings[0]&&en::RootMatches(outgoing.frame.body,hostRoot)){
                if(turn)turned=true;else first=true;
            }
        }else{
            if(const auto sample=en::channel.IncomingFor(v.key.spawner,v.key.occurrence);sample&&sample->attack.episode==211){
                const standalone::r27_attack_root::Key attackKey{scope,v.key.spawner,v.key.occurrence,sample->look,211,212,v.peerId,v.key.id};
                standalone::r97_roots::Pose relative{};const auto us=sample->attack.capturedUs;
                if(sample->lookSinceSequence&&standalone::r27_attack_root::At(attackKey,us,sample->lookSinceUs,now,relative)){
                    if(relative.position[0]==0.f)authoredStart=true;
                    if(relative.position[0]==1.25f)authoredLunge=true;
                }
            }
            auto& track=en::tracks[0];track={};track.key=v.key;track.binding=b;track.version=scope;track.observed=now;track.peerId=v.peerId;
            en::trackCount=1;en::publishedRoots=1;
            if(!fightAt&&first&&turned)fightAt=now;
            if(fightAt&&now>=fightAt&&now-fightAt<1000){
                const bool npcAttacker=now-fightAt>=500;
                action.pair={v.key.spawner,v.key.id,v.peerId,npcAttacker?0x16194f5673ad94d8ULL:0x8f61ea104e447d5aULL,v.key.occurrence,npcAttacker};
                action.actor=b.actor;action.generation=b.generation;action.observed=true;melee::channel.Observe(action);
                auto own=MovingInfected(false);own.position[0]+=16.717f;InfectedActor::Write(npc.body.data(),&own);
                const pose::Quat specific=npcAttacker?pose::Quat{0,0,.70710678f,.70710678f}:pose::Quat{.70710678f,0,0,.70710678f};
                npc.locals[2].rotation=specific;const auto protectedBefore=melee::channel.protectedFrames.load();
                anim::Render(npc.callback.data(),0x10,false);
                Check(melee::channel.protectedFrames.load()>protectedBefore&&en::RootMatches(npc.Position(),own)&&npc.locals[2].rotation==specific,
                      "host forward poses yield the exact guest native melee participant in either direction");
                if(npcAttacker)defensive=true;else offensive=true;return;
            }
            melee::channel.Observe(action);
            // Stock animation has written the guest's own rest offset on this draw.
            npc.locals[0].position[1]=1.75f;
            const auto previousPosition=npc.Position().position[0];
            const auto before=en::visualRoots.load();anim::Render(npc.callback.data(),0x10,false);
            if(before==en::visualRoots.load())return;
            const auto actual=npc.Position();
            const auto position=actual.position[0];
            if(position>14.f&&position<28.65f&&std::fabs(previousPosition-position)<2.f){
                if(!fightAt)joinedSmoothly=true;else if(offensive&&defensive)returnedSmoothly=true;
            }
            Check(std::fabs(npc.locals[1].position[1]-.90f)<.001f,"retargeting keeps the different guest limb length");
            if(npc.locals[0].position[1]>1.68f&&npc.locals[0].position[1]<1.82f)sawLowJoint=true;
            if(std::fabs(npc.locals[0].position[1]-1.75f)>.16f)sawHighJoint=true;
            if(fightAt&&offensive&&defensive&&actual.position[0]<14.f)resumed=true;
            if(en::RootMatches(actual,MovingInfected(false))&&std::fabs(npc.locals[2].rotation[1])<.005f)first=true;
            if(en::RootMatches(actual,MovingInfected(true))&&std::fabs(npc.locals[2].rotation[1]-.70710678f)<.005f)turned=true;
            Check(anim::mappedPlays.load()>0&&InfectedActor::getterCalls>0,"post-blend playback regenerates guest joints on a different infected rig");
            Check(en::PoseAdapter(0,nullptr).ReplicatedPose(b,GetTickCount64()),"the paired guest movement lease sees the actual post-blend readback");
        }
    }
};
inline void NpcRootScope(){
    InfectedActor guest(true);nr_enemy::Binding binding{};
    Check(nr_enemy::RawBinding(InfectedActor::Address(guest.body),binding),"infected fixture uses the live native binding fields");
    const auto now=GetTickCount64(),scope=en::scopeVersion.load();
    en::Track t;t.binding=binding;t.key={9,2,3,921,binding.id,1};t.version=scope;t.observed=now;
    const auto m=anim::Mapping(binding,t.key,scope);auto visual=MovingInfected(true);en::RootPose chosen{};
    Check(en::SelectRoot(t,m,&visual,now,chosen)&&en::RootMatches(chosen,visual),"visual root belongs to the currently owned infected actor");
    auto stale=m;++stale.generation;Check(!en::SelectRoot(t,stale,&visual,now,chosen),"a recycled infected handle has no native root authority");
    stale=m;++stale.occurrence;Check(!en::SelectRoot(t,stale,&visual,now,chosen),"another ordinal cannot borrow a valid visual");
    stale=m;++stale.id;Check(!en::SelectRoot(t,stale,&visual,now,chosen),"host process address and ID never identify the guest body");
    stale=m;++stale.scope;Check(!en::SelectRoot(t,stale,&visual,now,chosen)&&!en::SelectRoot(t,m,&visual,now+nr_enemy::LinkFreshMs+1,chosen),"disconnected and expired enemy leases cannot move an actor");
    Check(!en::SelectRoot(t,m,nullptr,now,chosen),"absent signed motion preserves the local world position");
    t.current.poseReady=true;t.current.sequence=8;t.current.received=now;t.current.pose.position={7,2,4};
    Check(en::SelectRoot(t,m,nullptr,now,chosen)&&chosen.position[0]==7,"fresh NEC4 motion bridges a missing authenticated visual");
    t.current.age=nr_enemy::SampleFreshMs+1;Check(!en::SelectRoot(t,m,nullptr,now,chosen),"stale coarse motion cannot replace an absent visual");
    visual.rotation={};Check(!en::SelectRoot(t,m,&visual,now,chosen),"an invalid visual is never sent to the engine");
    const auto oldGetter=anim::worldJoint;anim::worldJoint=InfectedActor::Joint;
    anim::Layout layout;Check(anim::Bind(m,layout,now),"valid local infected geometry binds");
    const auto initial=InfectedActor::getterCalls;pose::Frame f;f.rig=layout.rig;
    Check(anim::WriteLocals(layout,f,nullptr)&&InfectedActor::getterCalls==initial+1&&guest.worldMask==7,
        "one native leaf solve materializes all three joints in a parent chain");
    anim::worldJoint=oldGetter;
    std::array<anim::Map,anim::Slots> live{};live[0]=m;live[1]=m;++live[1].actor;++live[1].id;
    anim::MapActors(live,2,false);anim::activeScope=scope;anim::active=true;en::worldActive=true;
    en::tracks[0]=t;en::trackCount=1;en::publishedRoots=1;
    const auto oldRead=anim::readNativeRoot;const auto oldWrite=en::writeNativeRoot;
    anim::readNativeRoot=InfectedActor::Read;en::writeNativeRoot=InfectedActor::Write;
    const auto original=MovingInfected(false),wanted=MovingInfected(true);InfectedActor::Write(guest.body.data(),&original);
    InfectedActor::afterRead=[](){std::array<anim::Map,anim::Slots> remaining{};
        Check(anim::GetMap(1,remaining[0]),"other infected stays in the same encounter");anim::MapActors(remaining,1,false);};
    Check(!en::PresentRoot(m,&wanted,now)&&en::RootMatches(guest.Position(),original)&&anim::active.load()&&
          !anim::GuestControls(m),"release of just this infected inside the native root read cancels root and joint writes");
    anim::active=false;en::worldActive=false;en::publishedRoots=0;en::trackCount=0;anim::MapActors({},0,false);
    anim::readNativeRoot=oldRead;en::writeNativeRoot=oldWrite;
}
inline void RetailPlayerDamageEntries(){
    struct Calls {
        unsigned invoked{};
        std::uint64_t Call(const encounter_start_pin::Target& target,std::uint64_t count,const std::uint64_t* args){
            ++invoked;
            if(invoked==2){
                Check(target.rva==0xca8910&&target.length==0x16f&&target.fingerprint==0xfaa52aaf6d97c331ULL,
                    "player hit dispatch selects the entire callable retail function");
                Check(count==2&&args&&args[0]==0xaa55&&args[1]==17,"player hurt native receives location and amount");
                return 0;
            }
            Check(target.rva==0xc91b40&&target.length==0x9b&&target.fingerprint==0x4072cd31db0293feULL,
                "player HP sampling selects the retail function prologue");
            Check(!count&&!args,"player health native has no script arguments");
            return invoked==1?42u:25u;
        }
    } calls;
    const auto before=en::PlayerHealth(calls);
    en::DamagePlayerFrom(calls,0xaa55,17);
    const auto after=en::PlayerHealth(calls);
    Check(calls.invoked==3&&before-after==17,"both HP observations and the hurt call use their checked entry points");
}
inline ej::EnemyEntry Entry(std::uint64_t spawner,std::uint16_t ordinal,std::uint64_t id,std::uint8_t flags=ej::EnemyAlive){
    ej::EnemyEntry e;e.spawner=spawner;e.location=1000+ordinal;e.id=id;e.occurrence=ordinal;
    e.flags=flags;e.health=100;e.x=3;e.recipe=ej::WaveSpawnRecipe;return e;
}
struct Native {
    nr_enemy::Binding binding{0x20000,1,2,3,4,700,900,11};
    bool controlled{},protectedBody{};
    nr_enemy::Reading Read(std::uint64_t id,const nr_enemy::Binding& expected={}){
        if(id!=binding.id||(expected&&expected!=binding))return {};
        nr_enemy::Reading r;r.binding=binding;r.valid=true;r.scriptFlags=5;
        if(controlled){r.mode=2;r.priority=4;r.perceptionFlags=1;}return r;
    }
    void Protect(const nr_enemy::Binding& b){protectedBody=b==binding;}
    void Unprotect(const nr_enemy::Binding& b){if(b==binding)protectedBody=false;}
    bool Foreign(const nr_enemy::Binding&)const{return false;}
    bool Clear(const nr_enemy::Binding& b){return controlled&&b==binding;}
    bool SetMode(const nr_enemy::Binding& b,unsigned mode,unsigned priority){
        if(b!=binding||priority!=(mode==2?1u:0u))return false;controlled=mode==2;return true;
    }
};
inline void NavigationAfterPostBlend(){
    struct Control:Native {
        unsigned goals{},clears{};
        bool Clear(const nr_enemy::Binding& b){++clears;return Native::Clear(b);}
        bool Walk(const nr_enemy::Binding&,const std::array<float,3>&,unsigned){++goals;return true;}
        bool Teleport(const nr_enemy::Binding&,const std::array<float,3>&){return false;}
        bool OnScreen(const std::array<float,3>&){return true;}
        bool ReplicatedPose(const nr_enemy::Binding& b,std::uint64_t now){return en::PoseAdapter(0,nullptr).ReplicatedPose(b,now);}
    } native;
    const auto scope=en::scopeVersion.load();nr_enemy::Link link{10,20,9,3,0,true,false,true};
    nr_enemy::View view;view.key={9,3,1,921,native.binding.id,0};view.following=view.paired=view.alive=view.peerAlive=true;
    nr_enemy::Sample sample;sample.hostBoot=10;sample.joinBoot=20;sample.run=9;sample.encounter=3;sample.spawner=921;
    sample.look=123;sample.poseReady=true;sample.pose.position={4,0,0};sample.velocity={2,0,0};
    std::array<anim::Map,anim::Slots> maps{};maps[0]=anim::Mapping(native.binding,view.key,scope);
    anim::MapActors(maps,1,false);anim::activeScope=scope;anim::active=true;en::worldActive=true;
    nr_enemy::Lease lease;
    auto tick=[&](std::uint64_t now){view.sampled=link.at=sample.received=now;++sample.sequence;
        lease.Tick(link,view,sample,now,!lease.Owns(),true,false,true,native,true);};
    tick(1000);tick(1100);
    Check(lease.Owns()&&native.goals==1&&!native.ReplicatedPose(native.binding,1100),"mapping alone leaves the native pre-pose follower available");
    anim::Presented(maps[0],1150);tick(1200);
    Check(lease.Owns()&&native.goals==1&&lease.holds==1&&std::string_view(lease.reason)=="host_pose_driving",
        "r97 cancels the existing local navigation goal after the guest root is read back");
    auto recycled=native.binding;++recycled.generation;
    Check(!native.ReplicatedPose(recycled,1250)&&!anim::Driving(native.binding,scope+1,1250),"another generation or network scope cannot inherit the presentation receipt");
    tick(1600);Check(!native.ReplicatedPose(native.binding,1600)&&native.goals==1&&std::string_view(lease.reason)=="host_pose_waiting",
        "a short receipt expires without restoring independent pathfinding during a lost frame stream");
    Check(lease.End(native)&&!lease.Owns()&&!native.controlled&&lease.restores==1,"normal encounter exit restores the original native AI");
    anim::MapActors({},0,false);anim::MapActors(maps,1,false);
    Check(!native.ReplicatedPose(native.binding,1250),"removing and re-adding an actor in the same encounter starts without a receipt");
    anim::MapActors({},0,false);anim::active=false;en::worldActive=false;
}
inline void SpawnAndOwnership(){
    ej::EnemyBook local;local.Configure(ej::Role::Join,true);local.Link(9,true);local.EnterStandaloneEncounter();
    ej::EnemyPage p;p.sender=100;p.receiver=200;p.role=ej::Role::Host;p.seq=9;p.epoch=1;p.serial=1;p.count=3;p.total=3;
    p.entries[0]=Entry(62,1,9002);p.entries[1]=Entry(77,0,9003,ej::EnemyAlive|ej::EnemyFriendly);p.entries[2]=Entry(62,0,9001);
    const auto wire=ej::EncodeEnemies(p);
    ej::EnemyPage decoded;Check(ej::DecodeEnemies(wire,decoded)&&decoded==p,"enemy roster preserves exact wave recipe");
    auto malformed=wire;malformed[ej::EnemyHeaderBytes+27]=1;
    Check(!ej::DecodeEnemies(malformed,decoded),"unknown enemy spawn recipe rejected");
    local.Receive(p,200);
    Check(!local.MissingWave(650).key.run,"retail spawn receives first opportunity");
    const auto pending=local.MissingWave(1450);
    Check(pending.key.spawner==62&&pending.key.occurrence==1&&pending.location==1001,"out-of-order host occurrence repaired by key");
    Check(local.RecordSpawn(pending.key,pending.location,702,ej::WaveSpawnRecipe,true,1451),"guest records its own process id");
    const auto first=local.NaturalSpawn(62);
    Check(first.key.occurrence==0&&!first.existingId&&first.hostId==9001,"earlier retail occurrence does not adopt later actor");
    Check(local.RecordSpawn(first.key,first.location,701,ej::WaveSpawnRecipe,false,1452),"natural guest occurrence recorded");
    const auto late=local.NaturalSpawn(62);
    Check(late.key.occurrence==1&&late.existingId==702&&local.SpawnRecorded(late.key,702),"late retail call adopts exact locally repaired body");
    Check(!local.RecordSpawn(late.key,late.location,999,ej::WaveSpawnRecipe,false,1453),"duplicate allocation cannot replace same live identity");
    Check(!local.MissingWave(1453).key.run,"friendly and already materialized spawns excluded");
    Check(local.LivingHost(first.key,1453)==9001&&local.LivingHost(late.key,1453)==9002,"living host enemies are found by name");
    auto other=late.key;other.spawner=77;other.occurrence=0;Check(!local.LivingHost(other,1453),"a friendly is not a host enemy to follow");
    other=late.key;other.occurrence=7;Check(!local.LivingHost(other,1453),"an unreported enemy has no host position to trust");
    p.serial=2;p.entries[0].flags=ej::EnemyDead;local.Receive(p,1460);
    Check(!local.LivingHost(late.key,1460)&&local.LivingHost(first.key,1460)==9001,"a reported death ends only that enemy's position");
    local.Link(10,true);local.EnterStandaloneEncounter();
    Check(!local.LivingHost(first.key,1470),"an earlier run's enemy is never followed");
    Check(!local.SpawnRecorded(late.key,702)&&!local.RecordSpawn(late.key,late.location,702,ej::WaveSpawnRecipe,true,1470),"previous run cannot populate a replacement book");
    nr_enemy::Link link{100,200,9,1,2200,true,false,true};
    nr_enemy::View v;v.key={9,1,1,62,700,0};v.following=true;v.alive=true;v.sampled=2200;
    Native native;nr_enemy::Lease lease;
    v.friendly=true;lease.AwaitHost(link,v,2200,native);Check(!lease.Owns()&&!native.controlled,"friendly native excluded from AI hold");
    v.friendly=false;lease.AwaitHost(link,v,2200,native);Check(lease.Owns()&&native.controlled&&native.protectedBody,"unmatched guest hostile is parked under a native AI lease");
    Check(lease.End(native)&&!native.controlled,"parked hostile restores ordinary AI on scope exit");
}
inline void SignedMotion(){
    nr_enemy::Channel sender,receiver;nr_enemy::Link link{11,22,4,1,400,true,true,true};
    sender.LinkState(link);link.host=false;receiver.LinkState(link);sender.SetCapabilities(nr_enemy::CapAuthority);
    ej::Digest key{};key[0]=33;nr_enemy::Signer signer(key);
    const auto offer=signer.Sign(sender.Offer(1));nr_enemy::Packet packet;
    Check(signer.Read(offer,packet)&&receiver.Receive(packet,410)&&receiver.PeerCapabilities()==nr_enemy::CapAuthority,"signed r97 enemy capability negotiated");
    auto updated=link;updated.at=410;receiver.LinkState(updated);
    Check(receiver.Context(409).Fresh(409)&&receiver.Context(411).Fresh(411)&&!receiver.Context(911).Fresh(911),
          "a newer local link and peer update preserve the active encounter until the real freshness deadline");
    auto bad=offer;bad.back()^=1;Check(!signer.Read(bad,packet),"tampered enemy motion rejected");
    nr_enemy::Sample sample;sample.hostBoot=11;sample.joinBoot=22;sample.run=4;sample.encounter=1;sample.sequence=7;sample.spawner=900;
    sample.look=8;sample.occurrence=2;sample.poseReady=true;sample.pose.position={3,4,5};sample.pose.rotation={0,1,0,0};
    sender.Capture(sample,411);const auto motion=sender.OutgoingAt(0,2,412);Check(motion.has_value(),"r97 host captured a native root");
    const auto wire=signer.Sign(*motion);
    Check(signer.Read(wire,packet)&&receiver.Receive(packet,414)&&!receiver.Receive(packet,415),"root/facing arrives once under scoped serial");
    const auto incoming=receiver.IncomingFor(900,2);Check(incoming&&incoming->pose==sample.pose&&!receiver.IncomingFor(900,1),"signed root maps only to its ordinal");
    auto other=link;other.run=5;receiver.LinkState(other);
    Check(!receiver.Receive(packet,416)&&!receiver.IncomingFor(900,2),"new encounter rejects the previous signed pose");
    en::Track track;track.prior=sample;track.prior.received=300;track.prior.pose.position={2,4,5};track.prior.pose.rotation={0,0,0,1};
    track.current=sample;track.current.received=400;
    const auto half=en::Interpolate(track,450);
    Check(std::abs(half.position[0]-2.5f)<.001f&&std::abs(half.rotation[1]-.7071068f)<.001f,"native root interpolates position and facing together");
}
inline void DifferentLooks(){
    namespace an=standalone::enemy_animation;
    an::Layout local;local.rig={3,4,4,21};
    static nr_enemy::pose::Frame remote;remote.rig={3,5,5,41};remote.hasNames=true;
    const auto root=an::NamedJoint(2,0,77),arm=an::NamedJoint(2,77,88),hand=an::NamedJoint(2,88,99);
    local.jointNames[0]=root;local.jointNames[1]=arm;local.jointNames[2]=hand;local.jointNames[3]=an::NamedJoint(2,88,112);
    remote.names[0]=root;remote.names[1]=an::NamedJoint(2,77,134);remote.names[2]=arm;remote.names[3]=hand;remote.names[4]=an::NamedJoint(2,88,156);
    an::JointMap map{};
    Check(an::Compatible(local,remote,map)&&map[0]==0&&map[1]==2&&map[2]==3&&map[3]==-1,"different human looks map only matched core joints by name and parent");
    remote.names[2]=an::NamedJoint(2,555,88);Check(an::Compatible(local,remote,map)&&map[1]==-1,"a different native parent keeps the local joint");
    remote.names={};Check(!an::Compatible(local,remote,map),"no common named limbs stays on native animation");
    remote.names[0]=an::NamedJoint(1,0,77);remote.names[2]=an::NamedJoint(1,77,88);remote.names[3]=an::NamedJoint(1,88,99);
    Check(!an::Compatible(local,remote,map),"human rotations never map to same-named infected joints");
    remote.hasNames=false;Check(!an::Compatible(local,remote,map),"absent joint-name recipe refuses cross-rig replay");
}
inline void FullPoseBudget(){
    namespace an=standalone::enemy_animation;namespace p=nr_enemy::pose;
    std::array<an::Map,an::Slots> map{};
    for(unsigned i=0;i<map.size();++i){
        map[i]={0x10000u+32u*i,100u+i,99,500u+i,18,1,0};
        auto& b=an::slots[i].published;b.owner=map[i];b.at=7000;
        auto& f=b.frame;f.sequence=i+1;f.hasNames=true;f.spawner=map[i].spawner;f.rig={2321,180,160,222};
        for(unsigned j=0;j<f.rig.core;++j)f.names[j]=an::NamedJoint(1,j,j+1);
    }
    an::MapActors(map,an::Slots,true);an::active=true;an::activeScope=18;
    ej::Digest key{};key[1]=53;nr_enemy::Signer signer(key);
    const nr_enemy::Link link{31,33,7,2,7000,true,true,true};
    std::array<bool,an::Slots> captured{};
    for(unsigned t=0;t<an::Slots/2;++t){
        unsigned frames{},bytes{};
        an::Send(link,18,7000+20*t,[&](auto data){return signer.Mac(data);},[&](auto data){
            p::Header h;Check(p::ReadHeader(data,h)&&h.spawner>=500&&h.spawner<500+an::Slots,"pose datagram has bounded r97 identity");
            if(!frames){std::vector<std::uint8_t> legacy(data.begin(),data.end());legacy[4]=3;p::Header wrong;
                Check(!p::ReadHeader(legacy,wrong),"r10 placeholder roots cannot authorize a world placement");}
            if(!h.index){++frames;captured[h.spawner-500]=true;}
            const auto expected=signer.Mac(data.first(data.size()-p::MacBytes));
            Check(std::equal(expected.begin(),expected.end(),data.end()-p::MacBytes),"saturated enemy pose traffic carries session MAC");
            bytes+=unsigned(data.size());return true;
        });
        Check(frames<=an::FramesPerTick&&bytes<=an::BytesPerTick,"saturated enemy replay enforces per-worker-tick byte and frame budgets");
    }
    Check(std::all_of(captured.begin(),captured.end(),[](bool sent){return sent;}),"saturated animation slots take turns without starvation");
    Check(an::networkPeakUs.load()>0,"network writer profiles a complete saturated pose send");
    an::active=false;an::MapActors({},0,false);
    std::array<std::uint8_t,nr_enemy::WireBytes> collision{};encounter_join::Address peer;sockaddr_in from{};
    Check(!en::Receive(collision,from,peer,7030),"other protocols can pass through an NEC3-sized datagram");
}
inline void EnemyHurtsGuest(){
    namespace en=standalone::enemies;
    nr_enemy::Channel p1,p2;nr_enemy::Link origin{123,456,9,1,8000,true,true,true},guest=origin;guest.host=false;
    p1.LinkState(origin);p2.LinkState(guest);p1.SetCapabilities(nr_enemy::CapKnown);p2.SetCapabilities(nr_enemy::CapKnown);
    Check(p1.QueueHit(77,2,32,8002,false,&origin,true),"confirmed host projectile submitted with current attacker");
    auto wrong=origin;++wrong.run;Check(!p1.QueueHit(77,2,32,8002,false,&wrong,true),"previous wave cannot queue a player injury");
    Check(!p1.QueueHit(77,2,32,8003,true,&origin,true),"a confirmed grab and measured projectile cannot describe one contact");
    ej::Digest pair{};pair[0]=123;nr_enemy::Signer signer(pair);nr_enemy::Wire original{};unsigned emitted{};
    p1.OutgoingHits(8022,[&](nr_enemy::Packet packet){packet.serial=55;original=signer.Sign(packet);++emitted;return true;});
    nr_enemy::Packet decoded;
    Check(emitted==1&&signer.Read(original,decoded)&&p2.Receive(decoded,8030)&&!p2.Receive(decoded,8040),"signed P1 damage reaches the guest once across retransmits");
    auto wrongCause=decoded;wrongCause.hit.grab=true;nr_enemy::Packet checked{};
    Check(!nr_enemy::Decode(nr_enemy::Encode(wrongCause),checked),"combined wire cause refused");
    auto unsupported=nr_enemy::Encode(decoded);unsupported[70]=4;
    Check(!nr_enemy::Decode(unsupported,checked),"unsupported wire cause refused");
    auto previous=nr_enemy::Encode(decoded);previous[3]='3';previous[4]=3;Check(!nr_enemy::Decode(previous,checked),"old group codec cannot authorize new hit metadata");
    std::array<nr_enemy::Hit,32> inbox{};Check(p2.DrainHits(inbox,4)==1&&!p2.DrainHits(inbox,4),"consumed guest hit is never applied twice");
    const auto firstHit=inbox[0];auto later=decoded;later.hit.serial+=70;
    Check(p2.Receive(later,8041)&&!p2.Receive(decoded,8042),"old hits stay retired beyond the sliding resend window");
    const auto h=firstHit;nr_enemy::View source;source.key={9,1,4,77,999,2};source.paired=source.alive=source.peerAlive=true;
    Check(h.ranged&&!h.grab&&h.amount==32&&en::PlayerHitEligible(h,guest,source,source.key,8040,20.f),"measured ranged damage keeps its amount beyond melee reach");
    auto melee=h;melee.ranged=false;
    Check(en::PlayerHitEligible(melee,guest,source,source.key,8040,1.5f)&&!en::PlayerHitEligible(melee,guest,source,source.key,8040,2.6f),"ordinary contact must be in reach of the true guest");
    auto staleTarget=source.key;++staleTarget.occurrence;
    Check(!en::PlayerHitEligible(h,guest,source,staleTarget,8040,20.f)&&!en::PlayerHitEligible(h,guest,source,source.key,9999,20.f),"stale instance or late measured bullet cannot injure current player");
    source.friendly=true;Check(!en::PlayerHitEligible(h,guest,source,source.key,8040,.1f),"friendly sources cannot injure the guest through an NPC lease");
}
inline void PeerRestart(){
    en::Clear();en::Configure(true);ej::Digest key{};key[1]=81;en::Pair(key);
    const nr_enemy::Link old{12,34,1,1,9000,true,true,true};
    en::channel.LinkState(old);en::book.Link(1,true);en::book.EnterStandaloneEncounter();
    const auto known=en::book.NaturalSpawn(511);
    Check(en::book.RecordSpawn(known.key,53,117,ej::WaveSpawnRecipe,false,9010),"pre-restart wave exists on this instance");
    ej::Session restarted(ej::Role::Host,12);ej::Message hello;hello.role=ej::Role::Join;hello.sender=79;hello.active=true;
    auto board=ej::BoardState{true,{},6};auto fresh=[&]{return board;};auto send=[](const ej::Message&){};
    restarted.Receive(hello,9020,nullptr,fresh,send);restarted.BeginStart(1,false,board,9021);
    en::Link(restarted,9022,true);
    Check(restarted.CurrentSeq()==1&&restarted.PeerBoot()==79&&!en::book.SpawnRecorded(known.key,117)&&!en::book.TrialEpoch(),"restarted peer cannot adopt preceding process at same board sequence");
    en::Clear();
}
}
static void EnemyUnits(){enemy_fixture::RetailPlayerDamageEntries();enemy_fixture::SpawnAndOwnership();enemy_fixture::SignedMotion();enemy_fixture::DifferentLooks();enemy_fixture::FullPoseBudget();enemy_fixture::EnemyHurtsGuest();enemy_fixture::PeerRestart();enemy_fixture::NpcRootScope();enemy_fixture::NavigationAfterPostBlend();}
