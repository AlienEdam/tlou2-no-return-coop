#define NR_SEGMENTED_FIXTURE_CLOCK
#include "../src/lib/method6/enemy/wire.hpp"
#include <memory>
namespace nr_enemy {inline Channel channel;inline std::unique_ptr<Signer> authentication;}
#include "../src/lib/method6/enemy/appearance_transport.hpp"
#include "../src/lib/method6/enemy/appearance_gate.hpp"
#include "../src/lib/method6/enemy/segmented_pose.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
namespace ar=nr_replay;namespace ac=nr_census;namespace snap=nr_pose_snap;namespace sg=nr_enemy::segmented;
unsigned checks{},advanced[3]{},recovered[3]{};
void Check(bool ok,const char* why){++checks;if(!ok){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}}
template<class B,class T>void Put(B& buffer,unsigned at,const T& value){std::memcpy(buffer.data()+at,&value,sizeof(value));}
template<class T>auto Addr(T& v){return reinterpret_cast<std::uintptr_t>(&v);}
bool Near(float a,float b){return std::abs(a-b)<.001f;}
struct Rig {
    alignas(16) std::array<unsigned char,0x260> body{},instance{},resource{};
    alignas(16) std::array<unsigned char,512> hierarchy{};
    alignas(16) std::array<unsigned char,96> clip{},clipData{};
    void Init(){
        Put(body,0x1c0,Addr(instance));Put(instance,0x28,Addr(resource));Put(resource,0x50,Addr(hierarchy));
        Put(resource,0x34,42u);Put(resource,0x48,2u);Put(hierarchy,4,7u);
        Put(hierarchy,0x12,std::uint16_t{2});Put(hierarchy,0x14,std::uint16_t{1});Put(hierarchy,0x18,std::uint16_t{1});
        Put(hierarchy,0x20,64u);Put(hierarchy,0x24,224u);Put(clip,ar::ClipData,Addr(clipData));
        Put(clipData,ar::HierarchyId,7u);Put(clipData,0x22,std::uint16_t{64});
    }
} fixtureRig96;
std::uintptr_t Lookup(std::uint32_t id,std::uint64_t name){return id==42&&(name==99||name==100)?Addr(fixtureRig96.clip):0;}
struct List{std::uintptr_t buffer{};std::uint32_t reserved{},cursor{};std::array<unsigned char,16> tail{};};
// Independently execute the clip, store, restore and blend instructions of the real submitted job.
float Shown(const std::uint32_t* cmd,unsigned count){
    float slot[2]{};
    for(unsigned i=0;i<count;i+=ac::CmdSize(cmd[i])){
        const auto* w=cmd+i;const auto op=ac::CmdOp(*w);const auto span=ac::CmdSize(*w);
        Check(span&&i+span<=count,"native job fits command buffer");
        if(op==ac::OpClip){std::uintptr_t asset{};std::memcpy(&asset,w+2,8);Check(asset==Addr(fixtureRig96.clip)&&w[4]<2,"real local clip and slot");slot[w[4]]=ar::F(w[5]);}
        else if(op==0x21||op==0x22){
            const snap::Store* block{};std::memcpy(&block,w+2,8);Check(block&&block->joints&&w[1]<2,"valid native pose store");
            auto& x=*static_cast<float*>(block->joints);if(op==0x22)x=slot[w[1]];else slot[w[1]]=x;
        }else if(op==ac::OpBlend){const auto alpha=ar::F(w[5]);Check(alpha>=0&&alpha<=1,"visual blend has bounded weight");slot[w[3]]=std::lerp(slot[w[1]],slot[w[2]],alpha);}
        else Check(op==ac::OpHeader||op==ac::OpTerm,"gap path only submits visual instructions");
    }
    return slot[0];
}
std::uint64_t bodyTime{},visualTail{};
std::uint64_t __fastcall BodyClock(std::uintptr_t actor){return actor==Addr(fixtureRig96.body)?bodyTime:0;}
std::uint64_t __fastcall GapClock(std::uintptr_t actor){return actor==Addr(fixtureRig96.body)?visualTail:0;}
struct Playback {
    unsigned slot,group;std::uint64_t generation,epoch;unsigned seq{};
    const std::int64_t start=1000000;
    std::uint32_t graph[10]{ac::MakeCmd(ac::OpHeader,2),1,ac::MakeCmd(ac::OpClip,6),42,99,0,0,0,ac::MakeCmd(ac::OpTerm,2),0};
    explicit Playback(unsigned type):slot(type==0?ar::RemotePlayerSlot:8+type),group(type),generation(900+type),epoch(type==1?0:generation){
        ar::humanEpochs[slot]=epoch;ar::ClearHistory(slot,epoch!=0);snap::Service(slot,Addr(fixtureRig96.body),Addr(fixtureRig96.hierarchy),generation);
    }
    bool Feed(int offset,float phase,unsigned action=33,unsigned clipId=99,bool table=true){
        ar::fixtureNowUs=start+offset;graph[4]=clipId;graph[7]=ar::U(phase);ar::Table names{};std::vector<std::uint8_t> payload;
        const bool rigged=epoch||ar::ordinaryTwinActors[slot].load()==Addr(fixtureRig96.body);
        Check(ar::BuildTable(graph,10,names)&&ar::Encode(graph,10,names,table,payload,rigged),"encode original owner's portable clip");
        if(rigged)ar::human::Wrap(payload,{42,7,2});
        return ar::Store(slot,77,2,++seq,start+offset,payload.data(),payload.size(),epoch,group?0:action);
    }
    float Draw(int offset,int latestRoot,bool permit=true){
        const auto t=static_cast<std::uint64_t>(start+offset);ar::fixtureNowUs=t;
        if(!group){ar::playerRootTime=BodyClock;ar::playerGapTime=GapClock;
            bodyTime=start+(std::min)(offset,latestRoot);visualTail=offset>=latestRoot?start+(std::min)(offset,latestRoot+100000):0;}
        if(permit)ar::Permit(slot,Addr(fixtureRig96.body),0,epoch!=0,t/1000,epoch,{start,start+latestRoot,0},generation);
        auto skel=Addr(fixtureRig96.resource);std::array<std::uint32_t,128> words{};List list{Addr(words)};
        const auto played=ar::TryReplay(slot,Addr(skel),Addr(list),t/1000,epoch,0,Lookup,true);
        if(!played){Check(list.cursor==0,"failed visual replay leaves native job intact");return -1;}
        return Shown(words.data(),list.cursor);
    }
    void Native(){
        const auto native=ar::human::Native;
        Check(ar::Store(slot,77,2,++seq,start+300000,&native,1,epoch),"explicit native handoff accepted");
    }
};
bool victimPlaying{},beginsDuringLookup{};
unsigned victimQueries{};
bool VictimPose(unsigned slot,std::uintptr_t actor,std::uint64_t binding){
    ++victimQueries;
    return slot==9&&actor==Addr(fixtureRig96.body)&&binding==901&&
           (victimPlaying||(beginsDuringLookup&&victimQueries==2));
}
void InfectedMeleeDraw(){
    Playback p(1);ar::ordinaryTwinActors[p.slot]=Addr(fixtureRig96.body);
    Put(fixtureRig96.clip,ac::ClipNameId,std::uint64_t{99});
    Put(fixtureRig96.clip,ac::ClipSkelId,42u);
    Check(p.Feed(0,3)&&p.Feed(40000,5),"control receives two authored ordinary host clips");
    (void)p.Draw(20000,40000);
    Check(Near(p.Draw(40000,40000),5),"control renders a fresh ordinary host clip");
    ar::permission[p.slot].until=1;
    Check(p.Draw(70000,40000,false)>=0,"control renders its cached host clip during an active stock move");
    ar::nativeInfectedJob=VictimPose;victimPlaying=true;
    const auto oldStream=ar::streamRevision[p.slot].load();
    Check(p.Draw(80000,40000,false)<0,"local victim excludes a cached ordinary host clip");
    Check(p.Feed(90000,9)&&p.Draw(90000,90000)<0,"fresh ordinary host clip cannot replace native victim");
    Check(ar::streamRevision[p.slot]==oldStream,"accepted native action leaves the incoming stream intact during its lifetime");
    victimPlaying=false;
    Check(p.Draw(100000,90000)<0&&ar::streamRevision[p.slot]==oldStream+1,"release cuts pre-release clips exactly once");
    Check(p.Draw(110000,90000)<0,"cached pose cannot come back after release");
    Check(p.Feed(120000,13)&&Near(p.Draw(120000,120000),13),"fresh post-release host pose resumes");
    victimQueries=0;beginsDuringLookup=true;
    Check(p.Draw(125000,120000)<0&&victimQueries==2,"stock action starting inside clip resolution wins the final submission");
    beginsDuringLookup=false;
    Check(p.Draw(130000,120000)<0,"recovered in-flight action releases on its own binding");
    ar::ordinaryTwinActors[p.slot]=0;ar::nativeInfectedJob=nullptr;
}
unsigned thrownSlot{};std::uint64_t thrownBinding{};bool thrownPlaying{};
unsigned thrownJobReads{};
void ThrownStunDraw(){
    const auto previous=standalone::host_timing::humanAllStates.load();
    ar::nativeInfectedJob=+[](unsigned slot,std::uintptr_t actor,std::uint64_t binding){
        ++thrownJobReads;
        return thrownPlaying&&slot==thrownSlot&&actor==Addr(fixtureRig96.body)&&binding==thrownBinding;
    };
    for(const auto group:{1u,2u}){
        Playback p(group);
        const auto actor=Addr(fixtureRig96.body);
        ar::ordinaryTwinActors[p.slot]=actor;
        Check(p.Feed(0,3)&&p.Feed(40000,5),"initial ordinary stream");
        for(const bool allStates:{false,true}){
            standalone::host_timing::humanAllStates=allStates;
            thrownSlot=p.slot;thrownBinding=p.generation;thrownPlaying=true;
            thrownJobReads=0;
            Check(p.Draw(40000,40000)<0&&thrownJobReads,"active thrown reaction gets the native job in either human mode");
            thrownPlaying=false;
            const auto revision=ar::streamRevision[p.slot].load();
            Check(p.Draw(50000,40000)<0&&ar::streamRevision[p.slot]==revision+1,"handback cuts the previous ordinary stream");
        }
        ar::ordinaryTwinActors[p.slot]=0;
    }
    ar::nativeInfectedJob=nullptr;standalone::host_timing::humanAllStates=previous;
}
void Cases(unsigned group){
    Playback p(group);
    Check(p.Feed(0,5)&&p.Feed(40000,7),"two authentic endpoints");
    (void)p.Draw(20000,40000);Check(Near(p.Draw(40000,40000),7),"reached last authorized phase");
    const auto base=ar::nativeGaps[group].advanced.load(),rec=ar::nativeGaps[group].recovered.load();
    const auto receipt=ar::drawSequence.load();
    for(int late:{16000,32000,48000,64000,80000,100000}){
        Check(Near(p.Draw(40000+late,40000),7.f+.00005f*static_cast<float>(late)),"native motion continues at measured rate with both streams late");
        if(group){const auto stamp=ar::permission[p.slot].display;Check(stamp.gap&&stamp.time==p.start+40000+late,"root uses the displayed phase time");}
    }
    Check(Near(p.Draw(148000,40000),12),"motion caps at 100ms without jumping back");
    Check(ar::drawSequence.load()==receipt,"speculative visual cannot acknowledge an unseen action");
    if(group==0){
        const auto rev=ar::streamRevision[p.slot].load(),n=ar::missingPlayerTablesHeld.load();
        Check(!p.Feed(149000,25,34,100,false)&&ar::streamRevision[p.slot]==rev&&ar::missingPlayerTablesHeld==n+1,
              "missing table drops unplayable update but preserves known peer");
        Check(Near(p.Draw(150000,40000),12),"table loss cannot interrupt the prior animation");
    }
    Check(p.Feed(160000,20,34,100)&&p.Feed(240000,20,34,100),"new owner action returns");
    Check(Near(p.Draw(160000,240000),12),"first recovered frame starts at the pose actually shown");
    Check(Near(p.Draw(180000,240000),14)&&Near(p.Draw(200000,240000),16)&&Near(p.Draw(220000,240000),18),
          "original and returned native poses converge over 80ms");
    Check(Near(p.Draw(240000,240000),20),"authoritative pose fully restored");
    if(!group)Check(ar::drawAction==34,"new player action receipt follows real recovery");
    advanced[group]=static_cast<unsigned>(ar::nativeGaps[group].advanced.load()-base);
    recovered[group]=static_cast<unsigned>(ar::nativeGaps[group].recovered.load()-rec);
    Check(advanced[group]>=6&&recovered[group]>=4,"each role reports actual continued and recovering draws");
    Put(fixtureRig96.clipData,0x22,std::uint16_t{25});
    Check(p.Feed(280000,23,34,100)&&Near(p.Draw(320000,280000),24),"one-shot stops at its native clip end");
    Check(Near(p.Draw(360000,280000),24),"one-shot cannot wrap or retrigger during a longer gap");
    Check(Near(p.Draw(600000,280000),24),"longer outage retains the last safe draw");
    Check(p.Draw(3000000,280000,false)<0,"expired owner and root permit yields to stock fallback");
    Put(fixtureRig96.clipData,0x22,std::uint16_t{64});
    p.Native();Check(p.Draw(3050000,3050000)<0,"native marker retires the gap pose immediately");
    ar::Deny(p.slot);
}
void Discontinuities(){
    Playback p(0);
    Check(p.Feed(0,5,10)&&p.Feed(40000,7,11),"receive two different actions with the same clip id");
    (void)p.Draw(20000,40000);Check(Near(p.Draw(70000,40000),7),"never borrow the rate of a previous action");
    Check(p.Feed(80000,3,11)&&Near(p.Draw(100000,80000),3),"wrap/restart never supplies a forward phase");
    Check(p.Feed(120000,5,11),"known clip continues after restart");
    Put(fixtureRig96.clipData,0x22,std::uint16_t{0});Check(Near(p.Draw(140000,120000),5),"unavailable frame bound retains a safe endpoint");
    Put(fixtureRig96.clipData,0x22,std::uint16_t{64});Check(Near(p.Draw(160000,120000),7),"native frame bound restored");
    volatile LONG64 until=p.start/1000+500;ar::playerScriptedUntil=&until;
    Check(p.Draw(180000,120000)<0,"native scripted animation owns the remote actor immediately");ar::playerScriptedUntil=nullptr;
    ar::ClearHistory(p.slot,true);Check(p.Draw(200000,200000)<0,"new session cannot draw previous actor's predicted pose");ar::Deny(p.slot);
}
void LayerChange(){
    Playback p(0);
    Check(p.Feed(0,5)&&p.Feed(40000,7),"receive two phases before a temporary storage miss");
    snap::enabled=false;
    Check(Near(p.Draw(60000,40000),8)&&Near(p.Draw(140000,40000),8.66665f),"without a pose block a short continuation uses the same native clip");
    snap::enabled=true;ar::Deny(p.slot);
    const auto clip=ac::MakeCmd(ac::OpClip,6),end=ac::MakeCmd(ac::OpTerm,2);
    const unsigned prior[]={ac::MakeCmd(ac::OpHeader,2),1,clip,42,99,0,0,ar::U(5),end,0};
    unsigned layered[]={ac::MakeCmd(ac::OpHeader,2),2,clip,42,99,0,0,ar::U(7),clip,42,100,0,1,ar::U(18),
                        ac::MakeCmd(ac::OpBlend,6),0,1,0,1,ar::U(.5f),end,0};
    unsigned drawn[22]{};
    Check(ar::AdvanceGapClips(prior,10,layered,22,40000,80000,drawn)==33333&&Near(ar::F(drawn[7]),8.66665f)
        &&drawn[13]==layered[13],"changed graph advances only the established clip");
    layered[7]=ar::U(60);
    Check(!ar::AdvanceGapClips(prior,10,layered,22,40000,80000,drawn),"a seek in a changing graph supplies no usable phase velocity");
}
void Roots(){
    sg::Stream stream;sg::StateRecord row{};row.spawner=31;row.root.position={0,0,0,1};row.root.rotation={0,0,0,1};
    const auto feed=[&](int t,float x,float y,float z,bool walk){
        ++row.sequence;row.capturedUs=1000000+t;row.flags=walk?sg::StateLocomotion:0;row.root.position={x,y,z,1};
        Check(stream.Push(row,1000+t/1000,1000000+t),"store original network root");
    };
    feed(0,0,0,0,true);feed(40000,.08f,0,0,true);feed(80000,.16f,0,0,true);
    nr_enemy::pose::NativePose pose{};nr::fullpose::motion::State motion{};bool loco{};
    const auto at=[&](int t){std::int64_t time{};Check(stream.Unwrap(1000000+t,time),"unwrap the authenticated sender clock");return time;};
    const auto visual=[&](int t){Check(stream.EvaluateVisualAt(at(t),pose,motion,loco),"sample displayed root");return pose.position;};
    Check(Near(visual(120000)[0],.24f)&&Near(visual(180000)[0],.36f)&&Near(visual(210000)[0],.36f),"steady walk uses bounded horizontal continuation");
    Check(stream.EvaluateVisualAt(at(120000),pose,motion,loco,nullptr,false)&&Near(pose.position[0],.16f),"a confirmed attack blocks projected travel even with a stale walk flag");
    Check(!stream.EvaluateAt(at(120000),pose,motion,loco),"gameplay sampling cannot use a predicted root");
    sg::GapRootBlend blend;pose.position={.36f,0,0,1};blend.Apply(1,2,3,1180,1,pose);
    pose.position={.22f,0,0,1};blend.Apply(1,2,3,1200,0,pose);Check(Near(pose.position[0],.36f),"first returned root starts where the copy was drawn");
    pose.position={.24f,0,0,1};blend.Apply(1,2,3,1240,.5f,pose);Check(Near(pose.position[0],.30f),"root and pose use the same recovery weight");
    pose.position={.26f,0,0,1};blend.Apply(1,2,3,1280,1,pose);Check(Near(pose.position[0],.26f),"root reaches authoritative position");
    pose.position={8,0,0,1};blend.Apply(1,2,3,1290,.1f,pose);Check(pose.position[0]==8,"a teleport never sweeps the actor through intervening space");
    pose.position={8.5f,0,0,1};blend.Apply(1,4,5,1300,.1f,pose);Check(pose.position[0]==8.5f,"new mapping cannot borrow old correction");
    feed(120000,.16f,0,.08f,true);Check(Near(visual(180000)[2],.08f),"turn prevents projecting past corner");
    feed(160000,.16f,.30f,.16f,true);Check(Near(visual(220000)[1],.30f)&&Near(pose.position[2],.16f),"no speculative vertical motion");
    feed(200000,.16f,.30f,.24f,false);Check(Near(visual(260000)[2],.24f),"attack cannot project a lunge");
    Check(!stream.EvaluateVisualAt(at(500000),pose,motion,loco),"expired host root cannot predict indefinitely");
    feed(240000,0,0,0,true);feed(280000,.24f,0,0,true);feed(320000,.48f,0,0,true);
    Check(Near(visual(420000)[0],.78f),"fast locomotion travels at most thirty centimeters without a packet");
}
}
int main(){fixtureRig96.Init();ar::Configure(0,true,true,30);snap::enabled=true;ar::playerRootTime=nullptr;
    for(unsigned group=0;group<3;++group)Cases(group);Discontinuities();LayerChange();Roots();InfectedMeleeDraw();ThrownStunDraw();
    std::printf("{\"passed\":true,\"checks\":%u,\"playerAdvanced\":%u,\"infectedAdvanced\":%u,\"humanAdvanced\":%u,\"playerRecovery\":%u,\"infectedRecovery\":%u,\"humanRecovery\":%u,\"continuationMs\":100,\"recoveryMs\":80}\n",
        checks,advanced[0],advanced[1],advanced[2],recovered[0],recovered[1],recovered[2]);return 0;}
