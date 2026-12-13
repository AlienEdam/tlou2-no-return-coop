#pragma once
void R80ArmJobs();
void R80LegacyGuestIssue(std::uint32_t,std::uint32_t,std::uint32_t,std::uint64_t,std::uint32_t);
float R80CommandJob(std::uintptr_t,std::uintptr_t,bool,std::uint64_t,std::uint32_t,std::uint32_t);
namespace r80_pose_test {
using enemy_fixture::InfectedActor;
using enemy_fixture::MovingInfected;
namespace anim=standalone::enemy_animation;
namespace pose=nr_enemy::pose;
namespace commands=standalone::r97_commands;
namespace roots=standalone::r97_roots;
constexpr std::uint32_t Runner=0x2696d0b4,OtherBody=0x74ee4562,RunnerHierarchy=0xb813aaa4,OtherHierarchy=0xd2557e31;
constexpr std::uint64_t Look=54,Clip=0xa9992f00e840c7aeull,Scope=881;
constexpr roots::Key Key{Scope,0x8057,2};
struct Body: InfectedActor {
    alignas(16) std::array<std::uint8_t,0x220> skin{},control{};
    alignas(16) std::array<std::uint8_t,0xd00> tree{};
    alignas(16) std::array<std::uint64_t,358> labels{};
    alignas(16) std::array<pose::LocalJoint,66> core{};
    alignas(16) std::array<pose::JointMatrix,179> derived{};
    alignas(16) std::array<pose::NativePose,179> physical{};
    std::array<std::uint64_t,3> modelsMask{},worldsMask{};
    anim::Map map{};
    Body(bool guest):InfectedActor(guest){
        map={Address(body),guest?987ull:111ull,Look,Key.spawner,Scope,generation,Key.occurrence,guest?111ull:987ull,Address(handle)};
        Put(body,0,anim::game+0x2b9e658);Put(body,0x180,Look);Put(body,0x1b8,Address(control));Put(body,0x1c0,Address(skin));
        Put(skin,0x28,Address(resource));Put(skin,0xd8,Address(tree));Put(skin,0x138,Address(labels));
        Put(skin,0xe0,Address(core));Put(skin,0xe8,Address(physical));Put(skin,0xf0,Address(derived));
        Put(skin,0x80,Address(modelsMask));Put(skin,0xa0,Address(worldsMask));
        Put(resource,0x50,Address(tree));Put(resource,0x68,Address(labels));Put(resource,0x34,OtherBody);Put(resource,0x48,179u);
        Put(tree,4,OtherHierarchy);Put(tree,0x2c,0x70u);Put(tree,0x3c,0x90u);Put(tree,0x80,std::uint16_t{179});Put(tree,0x82,std::uint16_t{66});
        Put(tree,0xa4,0x50u);
        for(unsigned i=0;i<179;++i){labels[2*i]=1000+i;Put(tree,0xe4+16*i,static_cast<int>(i)-1);}
    }
    static void* __fastcall Joint(void* root,unsigned index){
        auto* inst=static_cast<std::uint8_t*>(root)-0x40;std::uint64_t* mask{};
        std::memcpy(&mask,inst+0xa0,sizeof mask);
        for(unsigned i=0;i<=index;++i)mask[i/64]|=1ull<<(i%64);
        return inst;
    }
    commands::Actor BindAs(bool host,bool owned=false){
        const auto now=GetTickCount64();std::array<anim::Map,anim::Slots> maps{};maps[0]=map;
        anim::MapActors(maps,1,host);anim::activeScope=Scope;anim::active=true;
        commands::Actor job{Key,map.actor,map.id,Look,generation,false,owned,map.peerId,{71,72,1,1,1},0,true};
        commands::SetActors(std::span(&job,1),host,Scope,now);commands::Refresh(Scope,now);return job;
    }
    float Job(bool host,std::uint32_t authoredHierarchy=RunnerHierarchy){
        return R80CommandJob(Address(control),Address(resource),host,Clip,Runner,authoredHierarchy);
    }
};
inline void Test(){
    anim::nativeCommands=true;anim::worldJoint=&Body::Joint;roots::EnableFrameClock(true);
    R80ArmJobs();
    Body host(false),guest(true);host.BindAs(true);
    const float q=.70710678f;host.core[31].rotation={0,q,0,q};host.core[54].position[1]=.375f;
    Check(host.Job(true)==9.f,"host command must retain its original clip phase");
    const auto now=GetTickCount64();commands::Record list;
    Check(commands::Take(0,Scope,anim::Micros(),list),"missing signed host command");
    static pose::Frame work;auto& slot=anim::slots[0];
    anim::CaptureCore(slot,host.map,Body::Address(host.handle),now,work);
    Check(anim::coreCaptured==1,"host did not capture the 66-joint evaluated pose");
    std::vector<std::vector<std::uint8_t>> packets;
    nr_enemy::Link link{71,72,1,1,now,true,true,true};
    encounter_join::Digest fixtureKey{};fixtureKey.front()=34;
    const nr_enemy::Signer signer(fixtureKey);
    const auto mac=[&](std::span<const std::uint8_t> data){return signer.Mac(data);};
    anim::Send(link,Scope,now,mac,[&](auto bytes){packets.emplace_back(bytes.begin(),bytes.end());return true;});
    Check(packets.size()>=2,"expected fragmented host pose");
    guest.BindAs(false);link.host=false;
    const auto verify=[&](auto data,auto expected){const auto tag=mac(data);return std::equal(tag.begin(),tag.end(),expected.begin());};
    auto broken=packets.front();broken.back()^=0x31;anim::Receive(broken,link,Scope,now,verify);
    for(auto i=packets.size();i--;)anim::Receive(packets[i],link,Scope,now,verify);
    Check(anim::coreReceived==1,"reordered authenticated fragments did not bind to the guest runner");
    const auto us=anim::Micros();const auto captured=slot.published.frame.capturedUs;
    list.captureUs=captured;
    for(unsigned i=0;i<3;++i){roots::Pose pose{};pose.position[0]=float(i);
        const auto ago=(3-i)*16000u;
        Check(roots::Push(Key,i+1,captured+i*16000,pose,GetTickCount64()-ago/1000,us-ago),"warm guest enemy clock");}
    Check(commands::ReceiveAuthenticated(Scope,list,{},GetTickCount64())==commands::Arrival::Stored,"guest failed to store the host command");
    commands::Refresh(Scope,GetTickCount64());
    Check(guest.Job(false)==9.f&&!anim::CoreWindow(guest.map,false,GetTickCount64()),
          "an accepted cross-hierarchy clip draws the host phase without requesting a core override");
    R80LegacyGuestIssue(OtherBody,OtherHierarchy,RunnerHierarchy,Clip,captured);
    const auto target=anim::CoreWindow(guest.map,false,GetTickCount64());
    Check(target&&target.skeleton==OtherBody&&target.hierarchy==OtherHierarchy,"the historical fallback fixture must bind to the guest rig");
    const auto physical=MovingInfected(true);Body::Write(guest.body.data(),&physical);
    anim::ApplyCore(slot,guest.map,Body::Address(guest.handle),GetTickCount64(),work);
    Check(anim::coreApplied==1&&std::fabs(guest.core[31].rotation[1]-q)<.00005f&&guest.core[54].position[1]==.375f&&
          guest.worldsMask[1]==3&&guest.Position().position==physical.position,"host joints and guest world root after fallback");
    const auto original=slot.published.frame;
    static anim::Buffer older,later;older=slot.published;later=slot.published;
    older.frame.capturedUs=0xffffb1e0u;later.frame.capturedUs=20000;
    older.frame.local[54].position[1]=0.f;later.frame.local[54].position[1]=1.f;
    bool deathPose{};later.hostDeathPose=true;
    Check(!anim::SelectCore(older,later,older.frame.capturedUs,work,deathPose)&&!deathPose,
        "earlier live endpoint cannot inherit the later corpse");
    Check(anim::SelectCore(older,later,0,work,deathPose)&&deathPose&&work.local[54].position[1]==.5f&&work.hasNames,"interpolate across a wrapped host clock");
    ++older.completed;
    Check(!anim::SelectCore(older,later,0,work,deathPose)&&deathPose&&work.local[54].position[1]==1.f,"different combat intervals cannot interpolate");
    slot.published.frame.rig.topology^=2;anim::ApplyCore(slot,guest.map,Body::Address(guest.handle),GetTickCount64(),work);slot.published.frame=original;
    slot.published.frame.capturedUs=target.sourceUs-250000;anim::ApplyCore(slot,guest.map,Body::Address(guest.handle),GetTickCount64(),work);slot.published.frame=original;
    Check(anim::coreRigRefused==1&&anim::coreTimeRefused==1&&anim::coreApplied==1,"wrong rig or old source frame applied");
    auto data=pose::EncodeFrame(original);anim::PutCoreIdentity(data,host.map,target.completed,OtherHierarchy);
    auto wrong=guest.map;++wrong.peerId;std::uint64_t completed{};std::uint32_t hierarchy{};
    std::span<const std::uint8_t> bytes(data);Check(!anim::ReadCoreIdentity(bytes,wrong,completed,hierarchy,deathPose),"different runner inherited the pose");
    bytes=data;
    Check(anim::ReadCoreIdentity(bytes,guest.map,completed,hierarchy,deathPose)&&!deathPose,"ordinary core retains its original wire format");
    data=pose::EncodeFrame(original);anim::PutCoreIdentity(data,host.map,target.completed,OtherHierarchy,true);
    bytes=data;
    Check(anim::ReadCoreIdentity(bytes,guest.map,completed,hierarchy,deathPose)&&deathPose,"matching full skeleton carries its host death origin");
    guest.BindAs(false,true);anim::ApplyCore(slot,guest.map,Body::Address(guest.handle),GetTickCount64(),work);
    Check(anim::coreApplied==1&&!anim::CoreWindow(guest.map,false,GetTickCount64()),"a guest-owned move accepted a host pose");
    guest.BindAs(false);
    Check(!anim::CoreWindow(guest.map,false,GetTickCount64()),"a pre-melee command reopened the old pose after local control ended");
    ++list.sequence;
    Check(commands::ReceiveAuthenticated(Scope,list,{},GetTickCount64())==commands::Arrival::Stored,"fresh host command after local control ended");
    commands::Refresh(Scope,GetTickCount64());
    Check(guest.Job(false,OtherHierarchy)==9.f&&!anim::CoreWindow(guest.map,false,GetTickCount64()),"exact clip did not reclaim normal command playback");
    commands::SetActors({},false,Scope,GetTickCount64());commands::Refresh(Scope,GetTickCount64());anim::active=false;anim::MapActors({},0,false);
    namespace trace=standalone::infected_playback_trace;
    const auto capturedRows=trace::journal.Json();
    Check(capturedRows.find("\"role\":\"host\",\"captured\":1,\"received\":0")!=std::string::npos&&
          capturedRows.find("\"role\":\"guest\",\"captured\":0,\"received\":1,\"applied\":1")!=std::string::npos&&
          capturedRows.find("\"rigRefused\":1,\"timeRefused\":1")!=std::string::npos,"separate host and guest core observations survive unbinding");
    trace::Journal check;
    auto job=commands::Actor{Key,guest.map.actor,guest.map.id,Look,guest.map.generation,false,false,guest.map.peerId,{71,72,1,1,1},0,true};
    check.Bind(std::span(&job,1),false,Scope);
    auto stranger=guest.map;++stranger.generation;
    check.Note(stranger,false,trace::Stage::Root,{100,40000},90000);
    check.Note(guest.map,false,trace::Stage::Applied,{110,50000});
    check.Note(guest.map,false,trace::Stage::Root,{120,60000},37425);
    check.Note(guest.map,false,trace::Stage::Blended,{121,61000});
    auto logged=check.Json();
    Check(logged.find("\"rootChecks\":1,\"maxRemainingMm\":37425,\"rootTickAtPeak\":120,\"rootSourceUs\":60000,\"nearestPoseTick\":121,\"nearestPoseSourceUs\":61000")!=std::string::npos&&
          logged.find("\"applied\":2,\"interpolated\":1")!=std::string::npos,"large gap and nearest pose refer to the same infected body and local clock");
    ++job.room.encounter;check.Bind(std::span(&job,1),false,Scope);
    check.Note(guest.map,false,trace::Stage::Missing,{130,70000});
    job.human=true;check.Bind(std::span(&job,1),false,Scope);
    const auto separated=check.Json();check.Note(guest.map,false,trace::Stage::Applied,{140,80000});
    Check(separated==check.Json()&&separated.find("\"encounter\":2")!=std::string::npos&&
          separated.find("\"interpolated\":0,\"missingFreshPose\":1")!=std::string::npos,
          "reused IDs in another encounter and a human binding cannot claim the first infected observations");
    std::cout<<"PASS r81 infected clip fallback and world gap attributed to the same signed body\n";
}
}
