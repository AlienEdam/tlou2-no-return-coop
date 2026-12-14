namespace r79_infected_clips {
using namespace r58_twin_native;
constexpr auto Shared=0xa9992f00e840c7aeull;
constexpr auto Stalker=0x650faa14b25dec0full;
struct Assets {
    const char* expected;
    int state{},wantResult{1};
    unsigned checks{},wants{};
    int LoadedNamed(const char* name){Require(std::string_view(name)==expected,"queried a different package");++checks;return state;}
    int WantNamed(const char* name){Require(std::string_view(name)==expected,"requested a different package");++wants;return wantResult;}
};
void Controls(){
    nr_infected_clips::Banks bank;
    Assets assets{"anim-stalker"};
    const auto name=nr_clip_miss::PackageName(nr_clip_miss::PackageOf(Stalker,OtherSkin,true));
    Require(std::string_view(name)==assets.expected,"stalker namespace in the archive");
    Require(nr_clip_miss::PackageOf(Stalker,LocalSkin,true)==nr_clip_miss::NoPackage,"cross-namespace lookup");
    bank.Missing(LocalSkin,Stalker,name,true,900);bank.Poll(true,900,assets);
    Require(!assets.checks,"unrelated namespace requested a package");
    bank.Missing(OtherSkin,Stalker,name,false,1000);
    bank.Poll(false,1000,assets);bank.Poll(true,3001,assets);
    Require(!assets.checks,"inactive or expired demand acquired an asset");
    assets.state=-1;bank.Missing(OtherSkin,Stalker,name,false,3100);bank.Poll(true,3100,assets);
    bank.Poll(true,3101,assets);
    Require(assets.checks==1&&!assets.wants,"unready system issued a want or polled each frame");
    assets.state=1;bank.Poll(true,4100,assets);
    bank.Missing(OtherSkin,Stalker,name,true,4101);bank.Resolved(LocalSkin,Stalker);
    Require(!assets.wants&&bank.Json().find("\"seenResidentWithoutWant\":true")!=std::string::npos,"resident package requested again");
    assets.state=0;assets.wantResult=0;bank.Poll(true,5100,assets);
    bank.Missing(OtherSkin,Stalker,name,false,6101);bank.Poll(true,6101,assets);
    Require(assets.wants==1&&bank.Json().find("\"unknownPackage\":true")!=std::string::npos,"unknown package requested repeatedly");
    assets.wantResult=1;bank.Missing(OtherSkin,Stalker,name,false,36000);bank.Poll(true,36000,assets);
    Require(assets.wants==2&&bank.Json().find("\"wantHeld\":true")!=std::string::npos,"later available definition was never retried");
}
void One(std::uint32_t source,std::uint64_t name,const char* package,bool checkMatcher=false){
    const auto clear=[](){cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());};
    const auto draw=[&](const auto& lookup){
        std::array<std::uint32_t,128> words{};Job job{Address(words),static_cast<unsigned>(words.size())};auto skel=Address(actor.skel);
        Require(nr_census::BuildJob(Address(actor.control),Address(skel),Address(job),lookup)&&job.cursor==10,"incomplete infected drawing job");
        return nr_replay::F(words[7]);
    };
    Begin(true,58866);SetRig(source,source,false);Set(actor.clip,nr_census::ClipNameId,name);phase=9.f;
    draw([](std::uint32_t,std::uint64_t){return std::uintptr_t{};});
    cmd::Record packet;Require(cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),packet),"host animation was not published");
    clear();Begin(false,58866);SetRig(source,source,false);
    mapped.key.scope+=source==LocalSkin?1:2;
    mapped.room={71,72,1,1,1};cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
    packet.captureUs=FirstUs;const auto now=nr_replay::NowUs();
    for(unsigned i=0;i<3;++i){
        root::Pose pose{};pose.position[0]=2.f+i;
        const auto ago=(3-i)*Step;
        Require(root::Push(mapped.key,i+1,FirstUs+i*Step,pose,Count()-ago/1000,now-ago),"missing owner clock");
    }
    Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==cmd::Arrival::Stored,"source packet did not reach guest body");
    cmd::Refresh(mapped.key.scope,Count());
    r23_native_face_fixture::Clip clip;clip.SetTo(name,source,7,64);
    int lookupMode{};
    const auto lookup=[&](std::uint32_t skin,std::uint64_t id){
        Require(skin==source&&id==name,"changed original clip identity");
        return lookupMode?clip.Ptr():std::uintptr_t{};
    };
    Require(draw(lookup)==41.f,"original game should draw while the exact clip is absent");
    Assets assets{package};const auto at=Count();
    nr_infected_clips::banks.Poll(false,at,assets);Require(!assets.checks,"host or practice requested a bank");
    nr_infected_clips::banks.Poll(true,at,assets);nr_infected_clips::banks.Poll(true,at+1,assets);
    Require(assets.wants==1,"repeated missing clips must produce a single want");
    assets.state=1;nr_infected_clips::banks.Poll(true,at+1000,assets);
    lookupMode=1;Set(clip.item,nr_replay::ClipData,std::uintptr_t{});
    Require(draw(lookup)==41.f,"a resident clip without readable animation data cannot draw");
    clip.SetTo(name,source,18,64);
    Require(draw(lookup)==9.f,"a resident clip on another authored hierarchy draws the original host phase");
    clip.SetTo(name,source,7,64);
    Require(draw(lookup)==9.f,"guest did not replay the host phase when the exact clip became available");
    if(checkMatcher){
        namespace m=standalone::infected_matcher;
        static m::Reason gate{};
        const auto oldProbe=m::probe;
        const auto oldMode=m::enabled.exchange(true);
        const auto savedOwner=nr_replay::nativeInfectedJob.load();
        m::probe=+[](std::uintptr_t,m::Draw& d,const m::Clip* stock){
            d.reason=gate;d.frame=7;d.gait=m::Gait::Travel;d.matched=true;d.moving=true;
            if(gate!=m::Reason::Admitted)return false;
            if(stock&&!m::Usable(d,*stock,{},false)){d.reason=m::Reason::Output;return false;}
            return true;
        };
        nr_replay::nativeInfectedJob.store(nullptr);
        unsigned before=stockCalls;
        gate=m::Reason::NoProducer;
        Require(draw(lookup)==9.f&&before==stockCalls,"missing producer immediately draws existing host list");
        gate=m::Reason::Admitted;
        const auto stockBuilder=nr_census::original;
        nr_census::original=+[](std::uintptr_t,std::uintptr_t,std::uintptr_t)->std::uintptr_t{++stockCalls;return 0;};
        Require(draw(lookup)==9.f&&stockCalls==++before,"empty native job still submits host replay on this draw");
        nr_census::original=stockBuilder;
        Set(actor.clip,nr_census::ClipNameId,0x4002634fa408aa22ULL);
        Require(draw(lookup)==9.f&&stockCalls==++before,"unusable native idle overwritten on the same draw");
        Set(actor.clip,nr_census::ClipNameId,0xc9c7cf8a46fffda6ULL);
        Require(draw(lookup)==41.f&&stockCalls==++before,"accepted native runner clip");
        gate=m::Reason::Stance;
        Require(draw(lookup)==9.f&&before==stockCalls,"immediate replay after matcher, no history flush");
        gate=m::Reason::Protected;
        Require(draw(lookup)==9.f&&before==stockCalls,"signed host action stays on the original route");
        m::enabled=false;gate=m::Reason::Admitted;
        Require(draw(lookup)==9.f&&before==stockCalls,"default host bypasses the native branch");
        nr_replay::nativeInfectedJob.store(savedOwner);m::probe=oldProbe;m::enabled=oldMode;
    }
    clear();
}
}

void TestInfectedMatcherDraw(){
    using namespace r79_infected_clips;
    One(LocalSkin,Shared,"anim-runr-stlkr-shared",true);
}

void TestInfectedClipBanks(){
    using namespace r79_infected_clips;
    Controls();
    One(LocalSkin,Shared,"anim-runr-stlkr-shared");
    One(OtherSkin,Stalker,"anim-stalker");
    const auto detail=nr_infected_clips::banks.Json();
    const auto twice=[&](const char* key){const auto first=detail.find(key);return first!=std::string::npos&&detail.find(key,first+1)!=std::string::npos;};
    Require(twice("\"distinctResolvedWhileResident\":1")&&twice("\"rejectedCandidates\":1"),"missing per-bank readback");
}
