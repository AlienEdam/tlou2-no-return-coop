#include <winsock2.h>
#include <windows.h>
#include <stdexcept>
#include <tuple>
#include <thread>
#include "../src/commands.hpp"
#include "../src/thrown_stun_owner.hpp"
#include "../src/enemy_death_native.hpp"
#include "../src/lib/method6/enemy/player_replay.hpp"

namespace {
namespace cmd=standalone::r97_commands;
namespace root=standalone::r97_roots;
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class Buf,class T> void Set(Buf& b,std::size_t at,T val){std::memcpy(b.data()+at,&val,sizeof(val));}
template<class T> std::uintptr_t Address(T& value){return reinterpret_cast<std::uintptr_t>(&value);}
struct LocalRig {
    std::array<std::uint8_t,0x638> actor{};
    std::array<std::uint8_t,0x240> instance{},skel{},hier{},control{},clip{},clipData{};
    LocalRig(){
        Set(actor,0x1b8,Address(control));Set(actor,0x1c0,Address(instance));Set(instance,0x28,Address(skel));
        Set(skel,0x50,Address(hier));Set(skel,0x34,42u);Set(hier,4,7u);
        Set(clip,nr_replay::ClipData,Address(clipData));Set(clipData,4,7u);Set(clipData,0x22,std::uint16_t{64});
    }
};
struct Job {std::uintptr_t buffer{};std::uint32_t reserved{},cursor{};std::array<std::uint8_t,16> tail{};};
std::uint64_t Count(){return GetTickCount64();}
}
void R17NativeVictimPlayback(){
    LocalRig p1,p2;
    constexpr std::uint64_t scope=0x220001,spawner=0x2800,episode=17,move=0x5d06745c0010aaa6ULL;
    constexpr std::uint64_t hostId=31415,guestId=27182;
    const root::Key normal{scope,spawner,2};
    const cmd::Actor host{normal,Address(p1.actor),hostId,19,4,false,false,guestId};
    const cmd::Actor guest{normal,Address(p2.actor),guestId,19,6,false,true,hostId};
    const cmd::Participant guestPlayer{812,guest.actor+0x40,10},hostPlayer{811,host.actor+0x40,10};
    const cmd::Phase guestPhase{{scope,spawner,2,episode},move,hostId,guestId,guest.actor,guest.generation,false,guestPlayer};
    auto hostPhase=guestPhase;hostPhase.actor=host.actor;hostPhase.generation=host.generation;hostPhase.host=true;hostPhase.player=hostPlayer;
    const auto oldArmed=nr_census::armed.load(),oldEnabled=nr_replay::on.load(),oldEvery=nr_replay::enemySendEveryList.load();
    nr_census::armed=true;nr_replay::on=true;nr_replay::enemySendEveryList=true;
    auto bind=[&](const cmd::Actor& body,bool isHost,const cmd::Phase& phase){
        cmd::SetActors(std::span(&body,1),isHost,scope,Count(),isHost?hostPlayer:guestPlayer);cmd::Refresh(scope,Count(),phase);
    };
    auto emit=[&](const cmd::Phase& phase,float clipFrame,bool publishRoot,cmd::Record& packet){
        const auto us=nr_replay::NowUs();const auto captured=static_cast<std::uint32_t>(us);
        if(publishRoot){root::Pose pose;pose.position[0]=clipFrame;cmd::NotePhaseRoot(phase,pose,captured,Count());}
        std::array<std::uint32_t,10> graph{nr_census::MakeCmd(nr_census::OpHeader,2),1,nr_census::MakeCmd(nr_census::OpClip,6),
            42,99,0,0,nr_replay::U(clipFrame),nr_census::MakeCmd(nr_census::OpTerm,2),0};
        nr_replay::CaptureJob entered(0);
        nr_replay::Publish(0,graph.data(),static_cast<std::uint32_t>(graph.size()),captured);
        return cmd::Take(0,scope,us,packet,&phase);
    };
    bind(guest,false,{});
    {
        nr_replay::CaptureJob preMove(0);
        const auto generation=nr_replay::bank[0].gen.load();
        bind(guest,false,guestPhase);
        nr_replay::Publish(0,nullptr,0,static_cast<std::uint32_t>(nr_replay::NowUs()));
        Require(nr_replay::bank[0].gen==generation,"an infected job that entered before the move cannot publish under the new role");
    }
    cmd::Record older,newer,regular;
    Require(nr_census::slots[0].role==1&&!emit(guestPhase,2.f,false,older),"guest native job waits for its own current victim root");
    Require(emit(guestPhase,3.f,true,older)&&emit(guestPhase,9.f,true,newer),"production publisher emitted two complete guest victim command lists");
    Require(newer.episode==episode&&newer.name==move&&newer.sequence>older.sequence&&newer.root.position[0]==9.f,
            "reverse command lists retain the measured root and signed action identity");
    bind(host,true,{});
    Require(!cmd::Store(scope,newer,hostPhase),"host has to validate its own phase before accepting a guest list");
    bind(host,true,hostPhase);
    const auto workerAt=Count(),binding=nr_replay::captureBindings[0].load();
    cmd::SetActors(std::span(&host,1),true,scope,workerAt+1,hostPlayer);
    cmd::Refresh(scope,workerAt,hostPhase);
    Require(binding&&nr_replay::captureBindings[0].load()==binding&&nr_census::slots[0].ac.load()==Address(p1.control)&&nr_census::slots[0].role.load()==0,
            "a newly posted roster retains the active victim binding when the worker sampled its time one ms earlier");
    auto wrong=hostPhase;++wrong.generation;
    Require(!cmd::Store(scope,newer,wrong),"recycled host generation cannot draw the guest victim");
    auto foreign=newer;++foreign.guestId;
    Require(!cmd::Store(scope,foreign,hostPhase),"guest victim identity cannot be substituted in the signed phase");
    auto broken=newer;broken.payload={0xff,0x00};
    Require(!cmd::Store(scope,broken,hostPhase),"a malformed list cannot consume the root sequence of a valid retransmission");
    Require(cmd::ReceiveAuthenticated(scope,newer,hostPhase,workerAt)==cmd::Arrival::Stored&&
            !cmd::Store(scope,older,hostPhase)&&!cmd::Store(scope,newer,hostPhase),
            "latest exact native victim list wins over delayed and duplicate lists");
    cmd::Refresh(scope,Count(),hostPhase);
    Require(nr_census::slots[0].role==0&&nr_replay::permission[0].binding.load()!=0,"host owns a single receiver for the paired victim");
    const auto draw=[&](LocalRig& rig,float wanted){
        std::array<std::uint32_t,128> words{};Job job{Address(words)};auto skel=Address(rig.skel);
        auto lookup=[&](std::uint32_t skeleton,std::uint64_t id){return skeleton==42&&id==99?Address(rig.clip):std::uintptr_t{};};
        const auto result=nr_replay::TryReplay(0,Address(skel),Address(job),Count(),0,0,lookup,true);
        std::uintptr_t localClip{};std::memcpy(&localClip,words.data()+4,sizeof(localClip));
        Require(result&&job.cursor==10&&localClip==Address(rig.clip)&&nr_replay::F(words[7])==wanted,
                "shipped native command renderer draws this PC's exact clip at the sender's phase");
    };
    draw(p1,9.f);cmd::Refresh(scope,Count(),hostPhase);
    root::Draw stamp{};
    Require(cmd::Drawn(hostPhase.key,host.actor,host.id,host.generation,Count(),stamp)&&
            !cmd::Drawn(normal,host.actor,host.id,host.generation,Count(),stamp),
            "actual host victim draw acknowledgment is isolated from ordinary host authority");
    Require(!cmd::Take(0,scope,nr_replay::NowUs(),regular),"the native receiver cannot echo its replay back to P2");
    Require(cmd::Status().find("\"reverseVictimDrawn\":0")==std::string::npos,"exact submitted clip and phase produced a reverse draw receipt");
    bind(host,true,{});
    Require(!cmd::Drawn(hostPhase.key,host.actor,host.id,host.generation,Count(),stamp)&&!cmd::Store(scope,newer,{}),
            "release immediately invalidates both committed victim draw and late signed victim packets");
    Require(!cmd::Take(0,scope,nr_replay::NowUs(),regular)&&emit({},18.f,false,regular)&&!regular.episode&&regular.completed==episode,
            "host resumes publishing from the first new native job after the completed episode");
    bind(host,true,hostPhase);
    Require(nr_census::slots[0].role==1&&!cmd::Store(scope,newer,hostPhase),
            "an expired episode cannot reacquire the victim even if the same signed heartbeat arrives late");
    auto next=hostPhase;next.key.episode=episode+1;
    bind(host,true,next);
    auto following=newer;following.episode=episode+1;
    Require(!cmd::Store(scope,newer,next)&&cmd::Store(scope,following,next),
            "the next signed episode can receive a fresh victim stream while the previous one stays closed");
    auto guestReleased=guest;guestReleased.ownedHere=false;
    bind(guestReleased,false,{});
    const auto now=Count();const auto us=nr_replay::NowUs();
    Require(root::Push(normal,1,regular.captureUs,{},now,us),"ordinary host root exists independently of the retired reverse timeline");
    Require(cmd::Store(scope,regular,{}),"guest accepts new ordinary host commands after release");
    cmd::Refresh(scope,Count());draw(p2,18.f);
    Require(!cmd::Store(scope,newer,{}),"old reverse commands stay rejected after ordinary presentation resumes");
    cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
    nr_census::armed=oldArmed;nr_replay::on=oldEnabled;nr_replay::enemySendEveryList=oldEvery;
}

namespace r17_peer_native {
namespace {
LocalRig rig;
cmd::Actor body{};
constexpr std::uint64_t hostId=31415,guestId=27182;
}
cmd::Actor Start(bool host,std::uint64_t scope,std::uint64_t spawner){
    nr_census::armed=true;nr_replay::on=true;nr_replay::enemySendEveryList=true;
    body={{scope,spawner,2},Address(rig.actor),host?hostId:guestId,19,host?4u:6u,false,false,host?guestId:hostId};
    return body;
}
bool Publish(float clipFrame,const cmd::Phase& phase,cmd::Record& packet){
    const auto us=nr_replay::NowUs();const auto captured=static_cast<std::uint32_t>(us);
    if(phase.key.episode){
        root::Pose pose;pose.position[0]=clipFrame;
        cmd::NotePhaseRoot(phase,pose,captured,Count());
    }
    const std::array<std::uint32_t,10> graph{nr_census::MakeCmd(nr_census::OpHeader,2),1,nr_census::MakeCmd(nr_census::OpClip,6),
        42,99,0,0,nr_replay::U(clipFrame),nr_census::MakeCmd(nr_census::OpTerm,2),0};
    nr_replay::CaptureJob entered(0);
    nr_replay::Publish(0,graph.data(),static_cast<std::uint32_t>(graph.size()),captured);
    return cmd::Take(0,body.key.scope,us,packet,&phase);
}
bool Draw(const cmd::Record& packet,float expected){
    std::array<std::uint32_t,128> words{};Job job{Address(words)};auto skel=Address(rig.skel);
    auto lookup=[](std::uint32_t skeleton,std::uint64_t id){return skeleton==42&&id==99?Address(rig.clip):std::uintptr_t{};};
    const auto result=nr_replay::TryReplay(0,Address(skel),Address(job),Count(),0,0,lookup,true);
    std::uintptr_t clip{};std::memcpy(&clip,words.data()+4,sizeof(clip));
    if(!result||job.cursor!=10||clip!=Address(rig.clip)||nr_replay::F(words[7])!=expected)return false;
    auto key=body.key;key.episode=packet.episode;root::Draw draw{};
    if(!cmd::Drawn(key,body.actor,body.id,body.generation,Count(),draw))return false;
    auto& committed=nr_replay::enemyLastGood[0];
    return committed.actor==body.actor&&committed.binding==draw.binding&&committed.revision==draw.stream&&
           committed.rootTime==draw.time&&committed.pick[0]==packet.sequence;
}
}

float R49NativeEnemyDraw(){
    using namespace r17_peer_native;
    constexpr std::uint64_t scope=0x490001,spawner=0x9102;
    auto producer=Start(true,scope,spawner);
    cmd::SetActors(std::span(&producer,1),true,scope,Count());cmd::Refresh(scope,Count());
    cmd::Record left{},right{};
    Require(Publish(2.f,{},left)&&Publish(12.f,{},right)&&left.sequence<right.sequence,"capture two ordinary enemy command lists");
    auto consumer=Start(false,scope,spawner);
    cmd::SetActors(std::span(&consumer,1),false,scope,Count());cmd::Refresh(scope,Count());
    const auto arrival=nr_replay::NowUs();
    left.captureUs=2000704;right.captureUs=left.captureUs+60000;
    root::Pose a{},b{};a.position[0]=2.f;b.position[0]=12.f;
    Require(root::Push(consumer.key,1,left.captureUs,a,Count()-60,arrival-60000)&&
            root::Push(consumer.key,2,right.captureUs,b,Count(),arrival),"map two receiver root samples to the command timestamps");
    Require(cmd::Store(scope,left,{})&&cmd::Store(scope,right,{}),"store both host command lists in the guest receiver");
    cmd::Refresh(scope,Count());
    const auto& permit=nr_replay::permission[0];
    Require(permit.rootClock.timeline&&permit.rootClock.select,"ordinary command renderer received its bound presentation clock");
    std::array<std::uint32_t,128> words{};Job job{Address(words)};auto skeleton=Address(rig.skel);
    const auto resolve=[](std::uint32_t skeletonId,std::uint64_t clipId){return skeletonId==42&&clipId==99?Address(rig.clip):std::uintptr_t{};};
    Require(nr_replay::TryReplay(0,Address(skeleton),Address(job),Count(),0,0,resolve,true)&&job.cursor==10,"submit the guest's native enemy clip to the fixture job");
    std::uintptr_t clip{};std::memcpy(&clip,words.data()+4,sizeof(clip));
    const float phase=nr_replay::F(words[7]);
    root::Draw draw{};root::Display placed{};
    Require(cmd::Drawn(consumer.key,consumer.actor,consumer.id,consumer.generation,Count(),draw)&&
            draw.timeline==permit.rootClock.timeline&&root::AtDraw(consumer.key,draw,Count(),placed),"place the same guest NPC from the submitted command's clock generation");
    Require(clip==Address(rig.clip)&&phase>2.f&&phase<12.f&&std::abs(phase-placed.pose.position[0])<.005f,
            "the submitted native clip phase and interpolated world position agree");
    cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
    return phase;
}

namespace r52_native {
using namespace r17_peer_native;
namespace death=standalone::enemy_death;
namespace retail=standalone::enemy_death::retail;
static std::uintptr_t base{};
static std::array<std::uintptr_t,27> healthMethods{};
static std::array<std::uint8_t,0x70> health{};
static bool retailUsed{};
std::uintptr_t RetailBase(){return retailUsed?base:0;}
static unsigned stockCalls{};
static std::uintptr_t __fastcall Stock(std::uintptr_t,std::uintptr_t,std::uintptr_t list){
    auto& job=*reinterpret_cast<Job*>(list);auto* words=reinterpret_cast<std::uint32_t*>(job.buffer);
    words[0]=nr_census::MakeCmd(nr_census::OpHeader,2);words[1]=0;words[2]=nr_census::MakeCmd(nr_census::OpTerm,2);words[3]=0;
    job.cursor=4;++stockCalls;return list+12;
}
static bool __fastcall FixtureDead(std::uintptr_t){
    std::int32_t hp{};std::memcpy(&hp,health.data()+0x40,sizeof hp);return hp<=0;
}
std::uint64_t NowUs(){return nr_replay::NowUs();}
bool Initialize(){
    wchar_t path[32768]{};
    const auto n=GetEnvironmentVariableW(L"NR_DEATH_TEST_RETAIL",path,static_cast<DWORD>(std::size(path)));
    if(n&&n<std::size(path)){
        auto file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        Require(file!=INVALID_HANDLE_VALUE,"read supported retail image for local death predicate");
        const auto image=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);CloseHandle(file);
        Require(image!=nullptr,"map the retail image into the fixture process");
        base=reinterpret_cast<std::uintptr_t>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));CloseHandle(image);
        Require(retail::Verify(base),"the three NPC class tables must share the verified local death predicate");
        constexpr std::array<std::tuple<unsigned,unsigned,std::uint64_t>,3> healthPins{{
            {0x1feca60,23,0xcc16436e6599df0dULL},{0x1fec030,45,0x7bc525079140e18bULL},{0x1fec2c0,10,0xf97e1b226db3544cULL}}};
        for(const auto& [rva,size,expected]:healthPins){
            std::uint64_t hash=0xcbf29ce484222325ULL;for(unsigned i=0;i<size;++i)hash=(hash^*reinterpret_cast<const std::uint8_t*>(base+rva+i))*0x100000001b3ULL;
            Require(hash==expected,"retail fixture health getter matches its recorded code");
        }
        healthMethods[0x28/8]=base+0x1feca60;healthMethods[0xb8/8]=base+0x1fec030;healthMethods[0xc8/8]=base+0x1fec2c0;
        Set(health,0,Address(healthMethods));Set(health,0x4c,std::int32_t{100});retailUsed=true;
    }else base=reinterpret_cast<std::uintptr_t>(&FixtureDead)-retail::Predicate;
    nr_census::original=&Stock;cmd::EnableDeathPresentation(base,true);root::EnableFrameClock(true);
    return retailUsed;
}
void Health(bool alive){
    const std::int32_t value=alive?100:0;
    Set(health,0x40,value);
}
cmd::Actor Body(bool host,std::uint64_t scope,std::uint64_t spawner,std::uint64_t local,std::uint64_t peer,unsigned kind){
    auto a=Start(host,scope,spawner);
    a.id=local;a.peerId=peer;a.key.occurrence=0;a.generation=6;
    Set(rig.actor,0,base+retail::Classes.at(kind));Set(rig.actor,0x94,a.generation);Set(rig.actor,0xc0,local);
    Set(rig.actor,0x610,Address(health));Health(true);body=a;return a;
}
bool Draw(){
    std::array<std::uint32_t,128> words{};Job job{Address(words)};auto skeleton=Address(rig.skel);const auto previous=stockCalls;
    const auto lookup=[](std::uint32_t id,std::uint64_t clip){return id==42&&clip==99?Address(rig.clip):std::uintptr_t{};};
    const auto returned=nr_census::BuildJob(Address(rig.control),Address(skeleton),Address(job),lookup);
    Require(returned!=0,"normal game-animation entry returned a list");
    if(stockCalls!=previous){
        Require(stockCalls==previous+1&&job.cursor==4,"retail fall-through builds the stock death job exactly once");return false;
    }
    std::uintptr_t clip{};std::memcpy(&clip,words.data()+4,sizeof clip);
    Require(job.cursor==10&&clip==Address(rig.clip),"the bound host clip was actually submitted to the guest's animation job");return true;
}
void CheckClasses(cmd::Actor a){
    const auto k=death::OnGuest(a);
    for(auto type:retail::Classes){
        Set(rig.actor,0,base+type);Health(true);Require(retail::Read(base,k)==death::Life::Alive,"supported retail NPC has positive local health");
        Health(false);Require(retail::Read(base,k)==death::Life::Dead,"supported retail NPC registers its own death");
    }
    auto other=k;++other.generation;Require(retail::Read(base,other)==death::Life::Unknown,"reused native generation cannot be queried as the old NPC");
    Set(rig.actor,0,base+retail::Classes[0]);Health(true);
}
void Close(){
    cmd::EnableDeathPresentation(0,false);
    if(retailUsed)UnmapViewOfFile(reinterpret_cast<void*>(base));
}
}

#include "twin_native.inl"
#include "dog_native.inl"

namespace r205_tests {
std::vector<std::uint8_t> Encoded(unsigned skeleton,bool includeTable){
    const auto clip=includeTable?99u:307u;
    const std::uint32_t words[]{nr_census::MakeCmd(nr_census::OpHeader,2),1,nr_census::MakeCmd(nr_census::OpClip,6),
        skeleton,clip,0,0,nr_replay::U(9.f),nr_census::MakeCmd(nr_census::OpTerm,2),0};
    nr_replay::Table table{};std::vector<std::uint8_t> payload;
    Require(nr_replay::BuildTable(words,std::size(words),table)&&
            nr_replay::Encode(words,std::size(words),table,includeTable,payload,true),"encode ordinary test clip");
    nr_replay::human::Wrap(payload,{skeleton,7,72});
    return payload;
}
void Native(){
    using namespace r58_twin_native;
    using enum cmd::Arrival;
    namespace ordinary=standalone::ordinary_animation;
    Begin(false,58866);
    mapped.key.scope=205470;mapped.room={81,82,1,1,1};
    std::uintptr_t previousHandle{};nr_replay::ReadQ(mapped.actor+0x80,previousHandle);
    std::array<std::uintptr_t,2> slot{0,mapped.actor};
    mapped.nativeHandle=Address(slot);Set(actor.actor,0x80,mapped.nativeHandle);
    const auto key=mapped.key;
    const auto publish=[&](bool present,ordinary::State state={ordinary::Life::Bound,"fixture live pair"}){
        const ordinary::Slot known{key.spawner,key.occurrence,state};
        cmd::SetActors(present?std::span(&mapped,1):std::span<cmd::Actor>{},false,key.scope,Count(),{},std::span(&known,1));
        cmd::Refresh(key.scope,Count());
    };
    cmd::Record packet{};packet.spawner=key.spawner;packet.ordinal=key.occurrence;packet.captureUs=FirstUs;
    packet.payload=Encoded(LocalSkin,true);
    const auto send=[&](unsigned seq,cmd::Arrival expected){
        packet.sequence=seq;
        Require(cmd::ReceiveAuthenticated(key.scope,packet,{},Count())==expected,"r205 ordinary arrival outcome");
    };
    publish(false,{ordinary::Life::Pending,"awaiting peer pair"});send(1,Refused);
    publish(true);
    send(2,Buffered);
    const auto wall=nr_replay::NowUs();
    for(unsigned i=0;i<=6;++i){
        const auto ago=(6-i)*Step;
        Require(root::Push(key,i+1,FirstUs+i*Step,{},Count()-ago/1000,wall-ago),"warm r205 ordinary clock");
    }
    publish(true);Require(JobDrewHost(),"deferred opening commits once when the root arrives");
    auto& cache=nr_replay::enemyLastGood[0];
    const auto stamp=cache.atMs;const auto held=nr_replay::enemyGaps[0].held.load();
    Set(actor.actor,0x1c0,std::uintptr_t{});
    publish(true);send(3,Refused);
    Require(JobDrewHost()&&nr_replay::enemyGaps[0].held>held&&cache.atMs==stamp&&cache.pick[0]==2,
            "unreadable receiver holds the last verified job without refreshing its age or sequence");
    cache.atMs=Count()-nr_replay::PlayerHoldMs-1;
    Require(!JobDrewHost(),"expired last good pose falls back to the local job");
    Set(actor.actor,0x1c0,Address(actor.instance));publish(true);send(3,Refused);
    Require(!JobDrewHost(),"rig readiness alone cannot revive an expired pose");
    send(4,Stored);publish(true);Require(JobDrewHost(),"fresh input restores playback");
    SetRig(LocalSkin,OtherSkin,true);send(5,Refused);Require(!JobDrewHost(),"different nonzero receiver refuses cached and fresh playback");
    SetRig(LocalSkin,LocalSkin,false);send(6,Stored);publish(true);Require(JobDrewHost(),"fresh matching rig recovers");
    publish(false);send(7,Refused);
    publish(true);send(7,Refused);send(8,Stored);publish(true);Require(JobDrewHost(),"same identity reacquired only on fresh input");
    mapped.ownedHere=true;publish(true);send(9,Refused);Require(!JobDrewHost(),"local move retains its own job");
    mapped.ownedHere=false;publish(true);send(10,Stored);publish(true);Require(JobDrewHost(),"post-local fresh host clip");
    slot[1]=0;
    Require(!JobDrewHost(),"vacated native handle cannot draw despite a readable old address, ID and generation");
    send(11,Refused);slot[1]=mapped.actor;
    mapped.waitForPeer=true;publish(true);send(12,Refused);Require(!JobDrewHost(),"mapped address alone cannot authorize playback");
    mapped.waitForPeer=false;publish(true);send(13,Stored);publish(true);Require(JobDrewHost(),"restored verified pair accepts fresh input");
    Set(actor.actor,0x94,mapped.generation+1);
    Require(!JobDrewHost(),"recycled native generation cannot draw the old cached pose before the next mapping refresh");
    ++mapped.generation;publish(true);send(14,Refused);Require(!JobDrewHost(),"same occurrence cannot donate a stream to a recycled binding");
    publish(false,{ordinary::Life::Terminal,"local roster death"});send(15,Refused);
    publish(false);send(16,Refused);
    cmd::SetActors({},false,key.scope,Count());cmd::Refresh(key.scope,Count());

    // The receiver can independently lose the current resource, fallback, or skeleton ID.
    auto probe=[&](const char* expected){const auto q=nr_replay::ProbeTwinSkeleton(Address(actor.actor));
        Require(!q.id&&q.failure&&std::string_view(q.failure)==expected,"precise receiver rig read failure");};
    Set(actor.actor,0x1c0,std::uintptr_t{1});probe("current and fallback resource pointers unreadable");
    Set(actor.actor,0x1c0,Address(actor.instance));Set(actor.instance,0x28,std::uintptr_t{});
    probe("current and fallback resource pointers null");
    Set(actor.instance,0x28,std::uintptr_t{1});probe("fallback skeleton ID unreadable");
    Set(actor.instance,0x28,Address(actor.skel));SetRig(LocalSkin,0,true);probe("current skeleton ID zero");
    SetRig(LocalSkin,LocalSkin,false);
    Set(actor.actor,0x80,previousHandle);
    // Host continues publishing roots while its ordinary infected commands wait for a peer binding.
    Begin(true,58866);mapped.key.scope=205471;mapped.waitForPeer=true;
    const auto bindHost=[&]{cmd::SetActors(std::span(&mapped,1),true,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());};
    bindHost();JobDrewHost();cmd::Record sent{};
    Require(!cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),sent),"unpaired host suppresses ordinary command emission");
    mapped.waitForPeer=false;bindHost();JobDrewHost();
    Require(cmd::Take(0,mapped.key.scope,nr_replay::NowUs(),sent),"paired host emits fresh ordinary commands");
    cmd::SetActors({},true,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
}
}
#include "commands_load.hpp"
#include "native_player_face.hpp"
#include "human_stock_playback.hpp"
#include "enemy_layers.inl"
#include "infected_clips.inl"
#include "infected_clips.hpp"

namespace r208_tests {
using U64=std::uint64_t;
void Spatial(const cmd::Actor&,unsigned,const root::Draw&,const root::Pose&,bool);
void EvidenceCommands(std::string);
void Native(){
    namespace ob=standalone::ordinary_binding;
    using namespace r58_twin_native;
    using enum cmd::Arrival;
    Begin(false,58866);
    mapped.key={208050,5454861603677196160ULL,0};
    mapped.id=mapped.peerId=14514635994184636453ULL;mapped.generation=99297;
    mapped.room={9124719931515119762ULL,10503460023329073273ULL,1,1,1};
    std::uintptr_t previousHandle{};nr_replay::ReadQ(mapped.actor+0x80,previousHandle);
    std::array<std::uintptr_t,2> handle{0,mapped.actor};mapped.nativeHandle=Address(handle);
    Set(actor.actor,0x80,mapped.nativeHandle);Set(actor.actor,0x94,mapped.generation);
    Set(actor.actor,0xc0,mapped.id);Set(actor.actor,0x180,mapped.look);
    ob::Gate gate;gate.Open(1);mapped.admission={&gate,1};
    const auto publish=[&]{cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());};
    publish();
    root::Pose first{{411.249023f,1.726736f,227.293259f,1},{0,0,0,1}};
    root::Pose second{{411.232178f,1.726849f,227.291122f,1},{0,0,0,1}};
    const auto wall=nr_replay::NowUs();
    constexpr std::uint32_t firstUs=1233892760,secondUs=1233954445;
    for(unsigned i=0;i<=14;++i){
        const auto ago=(15-i)*Step;
        Require(root::Push(mapped.key,i+1,firstUs+i*Step,i==0?first:second,Count()-ago/1000,wall-ago),"#6453 recorded positions on synthetic host clock");
    }
    cmd::Record packet{};packet.spawner=mapped.key.spawner;packet.ordinal=0;packet.captureUs=firstUs;
    packet.payload=r205_tests::Encoded(LocalSkin,true);
    const auto fingerprint=cmd::Fingerprint(packet.payload);
    const auto send=[&](unsigned sequence,cmd::Arrival expect){
        packet.sequence=sequence;Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==expect,"#6453 signed sequence disposition");
    };
    send(10661,Stored);publish();
    auto draw=[&](unsigned frame,unsigned expected,bool hold){
        Require(JobDrewHost(),"#6453 native command job chose the host clip");
        auto& good=nr_replay::enemyLastGood[0];root::Draw shown{};root::Display display{};
        Require(cmd::Drawn(mapped.key,mapped.actor,mapped.id,mapped.generation,Count(),shown)&&
                good.pick[0]==expected&&shown.time==good.rootTime&&shown.binding==good.binding,"#6453 actual submitted command and display time");
        std::int64_t expectedTime{};
        const auto sourceUs=expected==10661?firstUs:expected==10669?secondUs:firstUs+5*Step;
        Require(root::Unwrap(mapped.key,sourceUs,expectedTime)&&shown.time==expectedTime&&
                root::AtDraw(mapped.key,shown,Count(),display),"#6453 exact selected host capture time and root at that time");
        const auto& expectedPose=expected==10661?first:second;
        for(unsigned i=0;i<3;++i)Require(std::abs(display.pose.position[i]-expectedPose.position[i])<.0001f,"#6453 independently seeded source position");
        Spatial(mapped,frame,shown,display.pose,hold);
    };
    draw(35660,10661,false);
    unsigned reads{},rig=LocalSkin;
    const auto verify=[&]{return nr_replay::twinReceivers[0].Live(mapped.actor,nr_replay::twinReceivers[0].binding);};
    auto decision=ob::Admit(rig,verify,[&](){return ++reads==1?ob::Probe{ob::Read::MissingFamily}:ob::Probe{ob::Read::Infected,LocalSkin};},rig);
    Require(reads==2&&decision==ob::Decision::Rechecked,"#6453 unreadable first family and valid repeat on one pass");
    gate.Publish(false);publish();packet.captureUs=secondUs;send(10669,Stored);publish();draw(35661,10669,false);
    for(auto failure:{ob::Read::MissingFamily,ob::Read::MissingRig}){
        reads=0;decision=ob::Admit(rig,verify,[&](){++reads;return ob::Probe{failure};},rig);
        Require(reads==2&&ob::Held(decision),"unresolved family and rig use the verified lease");
    }
    gate.Publish(true);publish();send(10709,Refused);draw(35662,10669,true);
    gate.Publish(false);publish();send(10709,Refused);draw(35663,10669,true);
    packet.captureUs=firstUs+5*Step;send(10733,Stored);publish();draw(35664,10733,false);
    publish();const auto receipts=cmd::Status();
    Require(receipts.find(std::to_string(fingerprint))!=std::string::npos,"#6453 receive and drawn host command fingerprint");
    EvidenceCommands(receipts);
    gate.Close();mapped.admission={};mapped.ownedHere=true;publish();
    send(11039,Refused);Require(!JobDrewHost(),"P2 action 276 owns its native job");Spatial(mapped,35665,{},second,false);
    mapped.ownedHere=false;gate.Open(2);gate.Publish(true);gate.Publish(false);mapped.admission={&gate,2};publish();
    send(11039,Refused);send(11040,Stored);publish();draw(35666,11040,false);
    Set(actor.actor,0x94,mapped.generation+1);Require(!JobDrewHost(),"recycled generation cannot draw previous job");
    ++mapped.generation;gate.Close();gate.Open(3);mapped.admission={&gate,3};publish();
    send(11041,Refused);Require(!JobDrewHost(),"recycled identity refuses even higher old-stream input");Spatial(mapped,35667,{},second,false);
    cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());Set(actor.actor,0x80,previousHandle);
}
}

namespace r196_tests {
using namespace r58_twin_native;
using r23_native_face_fixture::Clip;
using r23_native_face_fixture::Tables;
using r23_native_face_fixture::TableLookup;
void DrawCases(unsigned encounter,std::uint32_t source,std::uint64_t name,std::span<const Case> cases){
    constexpr std::uint64_t rootName=196;
    constexpr float ownerPhase=12.375f,weight=.625f;
    Begin(false,58866);
    mapped.key.scope+=encounter;mapped.room={71,72,1,1,1};
    SetRig(OtherSkin,OtherSkin,false);
    cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());
    cmd::Refresh(mapped.key.scope,Count());
    const auto now=nr_replay::NowUs();
    for(unsigned i=0;i<3;++i){
        const auto ago=(3-i)*Step;
        Require(root::Push(mapped.key,i+1,FirstUs+i*Step,{},Count()-ago/1000,now-ago),"warm the bound infected clock");
    }
    using namespace nr_census;
    const std::uint32_t graph[]{
        MakeCmd(OpHeader,2),2,MakeCmd(OpClip,6),OtherSkin,static_cast<unsigned>(rootName),0,0,nr_replay::U(3.f),
        MakeCmd(OpClip,6),source,static_cast<unsigned>(name),static_cast<unsigned>(name>>32),1,nr_replay::U(ownerPhase),
        MakeCmd(OpBlend,6),0,1,0,1,nr_replay::U(weight),MakeCmd(OpTerm,2),0
    };
    cmd::Record packet{};packet.spawner=mapped.key.spawner;packet.ordinal=mapped.key.occurrence;
    packet.sequence=1;packet.captureUs=FirstUs;
    nr_replay::Table names{};
    Require(nr_replay::BuildTable(graph,std::size(graph),names)&&
            nr_replay::Encode(graph,std::size(graph),names,true,packet.payload,true),"encode the infected overlay");
    nr_replay::human::Wrap(packet.payload,{OtherSkin,7,72});
    Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==cmd::Arrival::Stored,"store the matched infected list");
    cmd::Refresh(mapped.key.scope,Count());
    Tables tables;tables.Bind(actor);
    const auto engine=nr_player_assets::engine;nr_player_assets::engine.lookup=TableLookup;
    Clip baseClip,global,fromTable,secondary;
    baseClip.SetTo(rootName,OtherSkin,7,64);secondary.SetTo(name,source,7,64);tables.faceTable.clip=secondary.Ptr();
    const auto candidate=[&](Clip& clip,Asset kind){
        if(kind==Asset::Absent)return std::uintptr_t{};
        clip.SetTo(kind==Asset::WrongName?name+1:name,kind==Asset::WrongSource?source+1:source,kind==Asset::Across?18:7,64);
        if(kind==Asset::NoData)Set(clip.item,nr_replay::ClipData,std::uintptr_t{});
        return clip.Ptr();
    };
    for(const auto& test:cases){
        const auto exact=candidate(global,test.global);
        tables.baseTable.clip=candidate(fromTable,test.table);
        const auto tableCallsBefore=tables.baseTable.calls;
        unsigned globalCalls{};
        const auto lookup=[&](unsigned skeleton,std::uint64_t id){
            if(id==rootName&&skeleton==OtherSkin)return baseClip.Ptr();
            Require(id==name&&skeleton==source,"exact lookup changed the transmitted name or source");
            ++globalCalls;return exact;
        };
        std::array<std::uint32_t,128> words{};Job job{Address(words)};
        auto skel=Address(actor.skel);const auto stock=stockCalls;
        Require(nr_census::BuildJob(Address(actor.control),Address(skel),Address(job),lookup)!=0,"finish the infected drawing job");
        if(test.expected==Pick::Refused){
            Require(stockCalls==stock+1&&job.cursor==10&&nr_replay::F(words[7])==41.f&&tables.faceTable.calls==0,
                    "a returned asset failing source or data validation cannot be submitted as a true miss");
            continue;
        }
        Require(stockCalls==stock,"a true optional miss must commit the rest of the host drawing job");
        const bool missing=test.expected==Pick::Empty;
        const unsigned blend=missing?10:14;
        std::uintptr_t rootAsset{},selected{};
        std::memcpy(&rootAsset,words.data()+4,8);std::memcpy(&selected,words.data()+10,8);
        Require(job.cursor==blend+8&&CmdOp(words[2])==OpClip&&rootAsset==baseClip.Ptr()&&words[6]==0&&
                words[7]==nr_replay::U(3.f),"preserve the neighboring base clip and phase");
        Require(missing?(CmdOp(words[8])==OpEmpty&&words[9]==1):
                (CmdOp(words[8])==OpClip&&selected==(test.expected==Pick::Global?global.Ptr():fromTable.Ptr())&&
                 words[9]==source&&words[12]==1&&words[13]==nr_replay::U(ownerPhase)),"wrong infected clip, phase or output slot");
        Require(std::equal(graph+14,graph+22,words.data()+blend),"the blend graph or destination changed after clip resolution");
        Require(globalCalls==1&&tables.baseTable.calls-tableCallsBefore==(test.expected==Pick::Global?0u:1u)&&
                tables.faceTable.calls==0,"resolve exact, then the receiving table, once per tier");
    }
    nr_player_assets::engine=engine;
    cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
    Set(actor.control,0x20,0u);Set(actor.control,0x28,std::uintptr_t{});
}
std::string ResolverStatus(){return nr_infected_clips::resolverJournal.Json();}
}

// Invoke the same command-building callback as an ordinary enemy without mixing the
// Method6 census implementation into the Standalone transport test translation unit.
void R80ArmJobs(){
    nr_census::armed=true;nr_replay::on=true;nr_replay::enemySendEveryList=true;
}
// Exercise the historical r80 core consumer independently of the current clip resolver.
void R80LegacyGuestIssue(std::uint32_t skeleton,std::uint32_t jobHierarchy,std::uint32_t authored,
                         std::uint64_t clip,std::uint32_t sourceUs){
    const auto& p=nr_replay::permission[0];
    nr_infected_pose::Observe(0,{p.actor.load(),p.binding.load(),GetTickCount64(),
        {skeleton,jobHierarchy,authored,clip,sourceUs},false,nr_replay::streamRevision[0].load()});
}
float R80CommandJob(std::uintptr_t control,std::uintptr_t resource,bool publisher,
                    std::uint64_t clipName,std::uint32_t source,std::uint32_t authored){
    using namespace r58_twin_native;
    Set(actor.clip,nr_census::ClipNameId,clipName);Set(actor.clip,nr_census::ClipSkelId,source);
    Set(actor.clipData,4,authored);host=publisher;phase=9.f;nr_census::original=&NativeJob;
    std::array<std::uint32_t,128> words{};Job job{Address(words)};
    const auto lookup=[&](std::uint32_t requested,std::uint64_t name){
        return requested==source&&name==clipName?Address(actor.clip):std::uintptr_t{};
    };
    Require(nr_census::BuildJob(control,Address(resource),Address(job),lookup)&&job.cursor==10,"complete ordinary infected command job");
    return nr_replay::F(words[7]);
}

#include "infected_body_playback.inl"
#include "infected_binding.inl"
#include "human_follow.inl"
#include "combined_replay.hpp"

namespace infected_locomotion_tests {
void CheckRecoveryTail(){
    using namespace standalone::infected_pose_recovery;
    const Scope scope{1,2,3,4};
    const auto seed=Select({},scope,1,100000,1000000);
    const auto repeat=Select(seed,scope,2,116000,1000000);
    const auto resumed=Select(repeat,scope,3,132000,1100000);
    nr_pose_snap::Store pose{};
    const std::uint32_t input[]{nr_census::MakeCmd(nr_census::OpHeader,2),1,
                                nr_census::MakeCmd(nr_census::OpTerm,2),0};
    std::array<std::uint32_t,20> out{};
    const auto tail=[&](unsigned room,const Sample& a,const Sample& b){
        return nr_pose_snap::LocomotionTail(out.data(),room,input,4,pose,a,b);
    };
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("infected recovery command tail");};
    require(tail(7,seed,repeat)==0 && out[0]==0);
    require(tail(8,seed,repeat)==8 && out[1]==1 && out[2]==nr_census::MakeCmd(0x22,4));
    out.fill(0);
    require(tail(17,repeat,resumed)==0 && out[0]==0);
    require(tail(18,repeat,resumed)==18 && out[1]==2 && out[2]==nr_census::MakeCmd(0x21,4) &&
            out[3]==1 && out[6]==nr_census::MakeCmd(nr_census::OpBlend,6) && out[12]==nr_census::MakeCmd(0x22,4) &&
            out[13]==0 && out[16]==input[2] && out[18]==0);
    std::uintptr_t restored{},captured{};float oldWeight{};
    std::memcpy(&restored,out.data()+4,8);std::memcpy(&captured,out.data()+14,8);
    std::memcpy(&oldWeight,out.data()+11,4);
    require(restored==reinterpret_cast<std::uintptr_t>(&pose) && captured==restored &&
            std::abs(oldWeight-.792f)<.0001f);
}
}
