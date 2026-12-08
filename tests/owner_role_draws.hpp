#pragma once
#include "grabbed_partner.hpp"

namespace owner_role_draw_tests {
using namespace standalone::bystander;
struct Recorded {
    std::string kind;
    Id episode{};
    Frame frame=r232_tests::Example();
    Roots earlier{},nextOwner{},oldObserver{};
};
inline bool Read(std::istream& in,Recorded& data){
    auto& f=data.frame;auto& s=f.move;
    if(!(in>>data.kind))return false;
    in>>data.episode>>f.sequence>>s.action>>s.stage>>s.target.spawner>>s.target.host>>s.target.guest>>s.target.occurrence
      >>s.move>>s.clips[0]>>s.clips[1]>>s.ticket.generation[0]>>s.ticket.generation[1];
    s.enemyMove=s.move;s.victim=data.kind=="runner";s.ticket.allocation=s.stage;
    for(auto pair:{&data.earlier,&data.nextOwner,&data.oldObserver})for(auto& pose:*pair){
        for(unsigned i=0;i<3;++i)in>>pose.position[i];
        pose.position[3]=1;
        for(float& q:pose.rotation)in>>q;
        Check(in.good()&&ValidPose(pose),"complete earlier, completed owner and completed observer archive roots");
    }
    f.infected=data.earlier[1];f.grabbedPlayer.reset();
    return true;
}
inline PlacedPhases Placed(const Recorded& r){
    PlacedPhases shown;shown.sampledFrame=r.frame.sequence;
    for(unsigned i=0;i<2;++i)shown.Observe(i,100,r.frame.move.clips[i],0,r.earlier[i]);
    return shown;
}
// Use the production matrix replacement and solved-joint readback after the
// signed placement. Each fixture starts at the independent pre-fix LAN draw.
inline Pose ReadDraw(unsigned role,const Pose& before,const Pose& target){
    namespace vr=standalone::victim_root;
    namespace math=standalone::player_math;
    r233_tests::Rig rig;
    if(!role)return r233_tests::Apply(rig,before,target);
    rig.mask.fill(0);rig.mask[1]=2;
    rig.root=math::MatrixFrom({before.position,before.rotation},{1,1,1});
    const auto original=rig.root;vr::Matrix corrected{};math::Pose basis{};
    const vr::Buffers buffers{reinterpret_cast<Id>(&rig),reinterpret_cast<Id>(rig.mask.data()),128,6};
    Check(math::RigidRoot(original,basis)&&vr::Rebase(original,standalone::pair_alignment::FromNative(basis.position,basis.rotation),target,corrected)&&
          vr::Replace(buffers,original,corrected,&r233_tests::Joint)&&math::RigidRoot(rig.root,basis)&&rig.mask[1]==2&&
          std::abs(rig.joints[65][0]-(rig.root[12]+65.f*rig.root[0]))<.001f,"infected rig root and warm joint read back after replacement");
    return standalone::pair_alignment::FromNative(basis.position,basis.rotation);
}
inline bool CheckDraw(const Recorded& r,unsigned role,const Pose& target){
    const auto drawn=ReadDraw(role,r.oldObserver[role],target);
    const auto& expected=r.nextOwner[role];
    std::printf("r332 replay draw %s %llu %llu %u %.6f %.5f\n",r.kind.c_str(),
        static_cast<unsigned long long>(r.episode),static_cast<unsigned long long>(r.frame.sequence),role,
        r207_tests::Distance(drawn,expected),Degrees(Yaw(drawn)-Yaw(expected)));
    return r232_tests::Close(drawn,expected);
}
inline void Grab(const Recorded& r){
    auto f=r.frame;const auto& s=f.move;const auto shown=Placed(r);
    Check(UsesOwnerGrabRoots(s,false,true)&&!UsesOwnerGrabRoots(s,false,false),"the signed standing stalker selects owner roots");
    auto wrong=s;wrong.enemyMove=1;
    Check(!UsesOwnerGrabRoots(wrong,false,true)&&!CaptureGrabRoots(f,shown,1),"other moves and a missing role stay unmeasured");
    Check(CaptureGrabRoots(f,shown,3),"both observed performer roots enter the guest frame");
    auto invalid=f;auto broken=shown;broken.locator[1]->position[0]+=50;
    Check(!CaptureGrabRoots(invalid,broken,3)&&!invalid.grabbedPlayer&&invalid.infected==f.infected,"an invalid pair preserves the ordinary infected stream");
    const auto received=r232_tests::Exchange(f,false);
    const auto fresh=FreshRunnerSample(received,118,3,150);
    auto local=r.oldObserver,aligned=r.earlier;
    Check(!WithinGrabEntrance(r.oldObserver,r.nextOwner)&&GrabEntrance(received.frame,fresh,false,true,r.oldObserver,local,aligned),
          "the recorded observer fails its original two-performer entrance");
    Check(!GrabEntrance(received.frame,fresh,UsesOwnerGrabRoots(s,false,true),true,r.oldObserver,local,aligned),
          "the signed measured entrance admits these two roles");
    GrabPlacement placement;
    for(unsigned i=0;i<2;++i){
        const auto result=placement.Draw(i,received.frame,fresh,true,local[i],r.oldObserver[i]);
        Check(result&&CheckDraw(r,i,*result),"placed stalker role matches the other PC's completed rig");
    }
    auto ended=f;ended.released=true;
    Check(!GrabPairSample(ended)&&!MeasuredGrabEntrance(f,false,true,aligned),"END and expired grabs supply no new roots");
}
inline void Runner(const Recorded& r){
    auto f=r.frame;const bool release=f.sequence==1538;
    const auto shown=Placed(r);
    Check(!UseDisplayedTerminal(f,shown,{0,0},3,false)&&!UseDisplayedTerminal(f,shown,{0,0},1,true),
          "an unregistered controller or unmeasured role supplies no terminal anchor");
    f.move.ticket.playerWire=0;
    Check(UseDisplayedTerminal(f,shown,{0,0},3,true),"ordered native roles can publish their measured terminal before the player ticket");
    f.move.ticket.playerWire=153;f.released=release;
    auto bytes=r232_tests::Signed(Encode(r232_tests::Link(false),f,false,0,true,true,false,true,true));
    Channel observer(false);
    Check(bytes[3]=='7'&&observer.Receive(bytes,r232_tests::Link(true),1,102,r232_tests::Verify,true,true,true,true),
          "the terminal measurement reaches the host in an authenticated two-role packet");
    const auto rec=observer.Pop(1);
    Check(rec&&rec->frame.terminalRoles&&FreshRunnerSample(*rec,118,3,150)&&!FreshRunnerSample(*rec,252,3,150),"signed terminal source and age survive transport");
    const auto& s=rec->frame.move;TerminalStartWait pending{1,f.sequence};
    auto other=s.target;++other.occurrence;
    Check(!pending.Matches(1,f.sequence,s,release,152,s.move,s.target)&&!pending.Matches(2,f.sequence,s,release,153,s.move,s.target)&&
          !pending.Matches(1,f.sequence,s,release,153,s.move,other)&&!pending.Matches(1,f.sequence+1,s,release,153,s.move,s.target)&&
          pending.Matches(1,f.sequence,s,release,153,s.move,s.target)==!release,"only the matching active signed start can acquire same-frame placement");
    for(unsigned i=0;i<2;++i){
        const auto& source=*rec->frame.terminalRoles;
        RoleCalibration role{source.world[i],r.oldObserver[i],source.wire};Pose placed{};
        Check(role.At(r.oldObserver[i],placed)&&CheckDraw(r,i,placed),"the calibrated role at the archived phase agrees with the next completed owner draw");
    }
    Check(!r232_tests::Close(r.oldObserver[1],r.nextOwner[1]),"the archived runner failed the same facing limit before placement");
}
inline void CorrectionLimits(){
    Roots shown{},owner{};
    for(unsigned role=0;role<2;++role){
        owner={};owner[role].position[0]=.40f;
        Check(!StalkerCorrection(shown,owner),"the inclusive distance limit admits either role");
        owner[role].position[0]=.401f;
        Check(StalkerCorrection(shown,owner)==StalkerCorrectionDistance,"a distant player or infected cannot acquire placement");
        owner={};owner[role].rotation={0,1,0,0};
        Check(StalkerCorrection(shown,owner)==StalkerCorrectionHeading,"a reversed role exceeds the heading limit");
    }
    std::puts("PASS r332 standing stalker entry rejects excessive correction on either displayed role");
}
inline void EscapeCapability(){
    namespace melee=standalone::r97_melee;
    melee::Messages host{melee::Stream::PlayerDodges},guest{melee::Stream::PlayerDodges};
    const auto advertise=[](auto catalogue,melee::Messages& from,melee::Messages& to,bool hostOwns,Id tick){
        auto sender=r232_tests::Link(hostOwns),receiver=r232_tests::Link(!hostOwns);
        sender.at=receiver.at=tick;
        auto deliver=[&](Bytes packet){to.Receive(packet,receiver,1,tick,r232_tests::Verify);return true;};
        from.Send<decltype(catalogue)::value>(sender,1,tick,r232_tests::Sign,deliver,true);
    };
    using Old=std::integral_constant<melee::PlayerCatalogue,melee::PlayerCatalogue::IncludeRescueReadiness>;
    using New=std::integral_constant<melee::PlayerCatalogue,melee::PlayerCatalogue::IncludeEscapeRoots>;
    advertise(New{},host,guest,true,1000);advertise(Old{},guest,host,false,1000);
    Check(!host.SupportsEscapeRoots(1)&&!guest.SupportsEscapeRoots(1),"an older peer preserves the existing path at both ends");
    advertise(New{},guest,host,false,4000);
    Check(host.SupportsEscapeRoots(1)&&guest.SupportsEscapeRoots(1)&&!guest.SupportsEscapeRoots(2),
          "only two matching offers in this encounter authorize escape anchors");
}
inline void EscapeDraws(){
    wchar_t path[MAX_PATH]{};
    const auto length=GetEnvironmentVariableW(L"NR_ESCAPE_ROLE_DRAWS",path,MAX_PATH);
    if(!length)return;
    Check(length<MAX_PATH,"standing escape archive path fits");
    std::ifstream file{std::filesystem::path(path)};
    unsigned hostRows{},guestRows{},ends{},run{},episode{},wire{},previous{},host{},released{};
    while(file>>run>>episode>>wire>>previous>>host>>released){
        auto f=r232_tests::Example();auto& s=f.move;
        file>>s.move>>s.target.spawner>>s.target.host>>s.target.guest>>s.target.occurrence;
        s.enemyMove=s.move;s.victim=0;s.action=s.stage=s.ticket.allocation=episode;
        f.sequence=previous;f.grabbedPlayer.reset();f.playerLayer={};
        Roots source{},expected{},old{};
        for(auto poses:{&source,&expected,&old})for(auto& p:*poses){
            for(unsigned k=0;k<3;++k)file>>p.position[k];
            for(auto& q:p.rotation)file>>q;
            Check(file.good()&&ValidPose(p),"a recorded root and rotation are complete");
        }
        PlacedPhases sample;sample.sampledFrame=previous;
        for(unsigned i=0;i<2;++i)sample.Observe(i,100,s.clips[i],.5f,source[i]);
        Check(StandingEscapePair(s)&&UseDisplayedTerminal(f,sample,{.5f,.5f},3,true),"both registered escape roles supply the signed frame");
        auto packet=f;packet.sequence=wire;packet.released=released!=0;
        if(released){
            packet.terminalRoles.reset();
            auto other=f;++other.move.ticket.generation[0];
            Check(!RetainEscapeRelease(packet,other,true,31)&&!RetainEscapeRelease(packet,f,false,31)&&
                  !RetainEscapeRelease(packet,f,true,151)&&RetainEscapeRelease(packet,f,true,31),
                  "only the same two live bindings can retain a fresh final escape render");
        }
        const auto bytes=r232_tests::Signed(Encode(r232_tests::Link(host!=0),packet,false,0,true,true,host!=0,true,true,true));
        Channel observer(host!=0);
        Check(bytes[3]==(host?'8':'7')&&!observer.Receive(bytes,r232_tests::Link(!host),1,102,r232_tests::Verify,true,true,true,true)&&
              observer.Receive(bytes,r232_tests::Link(!host),1,102,r232_tests::Verify,true,true,true,true,true),
              "each seat requires the separate capability before accepting escape roots");
        const auto signedRow=observer.Pop(1);
        Check(signedRow&&ValidTerminalMeasurement(signedRow->frame),"signed measurements survive both directions");
        const auto& m=*signedRow->frame.terminalRoles;
        for(unsigned i=0;i<2;++i){
            Pose target{};
            if(released){
                const auto end=EscapeEndpoint(signedRow->frame,i,true,previous);
                Check(end&&!EscapeEndpoint(signedRow->frame,i,false,previous)&&!EscapeEndpoint(signedRow->frame,i,true,wire+1),
                      "the endpoint retains its source wire and cannot predate an acquired role");
                target=*end;
            }else{
                RoleCalibration calibration{m.world[i],old[i],m.wire};
                Check(calibration.At(old[i],target),"the sampled layer uses its own correction");
            }
            const auto drawn=ReadDraw(i,old[i],target);
            const auto metres=r207_tests::Distance(drawn,expected[i]);
            const auto heading=Degrees(Yaw(drawn)-Yaw(expected[i]));
            std::printf("r332 escape draw %u %u %u %u %u %.6f %.5f\n",run,episode,wire,i,released,metres,heading);
            Check(r232_tests::Close(drawn,expected[i]),"escape rig and warm joint agree with the later independent owner render");
        }
        if(host)++hostRows;else ++guestRows;
        ends+=released;
    }
    Check(file.eof()&&hostRows==8&&guestRows==4&&ends==3,"all three signed escapes include three live comparisons and a release");
    std::puts("PASS r332 signed runner shove and release match independent drawings on both observer seats");
}
inline void Run(){
    CorrectionLimits();
    EscapeCapability();
    EscapeDraws();
    wchar_t path[MAX_PATH]{};
    const auto len=GetEnvironmentVariableW(L"NR_OWNER_ROLE_DRAWS",path,MAX_PATH);
    if(!len)return;
    Check(len<MAX_PATH,"owner role draw fixture path fits");
    std::ifstream input{std::filesystem::path(path)};
    Check(input.good(),"archived role draws open");
    unsigned grabs{},terminals{};
    for(;;){
        Recorded data;if(!Read(input,data))break;
        if(data.kind=="grab"){Grab(data);++grabs;}
        else{Check(data.kind=="runner","recognized archived action");Runner(data);++terminals;}
    }
    Check(input.eof()&&grabs==4&&terminals==2,"all four stalker entries and the runner entry and release were compared");
    std::puts("PASS r332 four standing stalker entries and both runner terminal phases meet both owner draw limits on signed replay");
}
}
