// Standalone offline executable. The two native audio call targets and time are
// fixtures; capture, transport, retry, matching and presentation are production.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cstring>
#include "world-sync/native-enemy-candidate-v15/wire.hpp"
namespace {ULONGLONG testTick=10000;ULONGLONG WINAPI JacksonGroundTick(){return testTick;}}
#define GetTickCount64 JacksonGroundTick
#include "r15_audio.cpp"
#ifndef NR_JACKSON_GROUND_LEGACY
#include "third_party/twelve_weeks_anim/anim-ground-witness.hpp"
#endif
#undef GetTickCount64

namespace {
using namespace standalone::r15_audio;
using namespace standalone::r15_audio::wire;
using nr_contact_audio::Cue;
constexpr Id toe=Cue("sfx-ellie-toe-snow-thick"),plant=Cue("sfx-ellie-plant-snow-thick"),scuff=Cue("sfx-abby-scuff-snow-thick");
constexpr Id left=Cue("l_ball"),right=Cue("r_ball");
static_assert(toe==13954682945563339159ULL&&plant==3893691039131453424ULL&&scuff==10111602043585723747ULL);
void Must(bool value,const char* msg){if(!value){std::fprintf(stderr,"FAIL Jackson ground at %llu: %s\n",testTick,msg);std::exit(2);}}
template<class V> void Put(void* base,size_t offset,const V& value){std::memcpy(static_cast<unsigned char*>(base)+offset,&value,sizeof(value));}
struct Native {
    alignas(16) std::array<unsigned char,0x690> bytes{};
    alignas(16) std::array<Ptr,2> entry{};
    unsigned generation{};
    void Init(Id id,unsigned gen){
        generation=gen;entry={0,reinterpret_cast<Ptr>(bytes.data())};const auto hp=reinterpret_cast<Ptr>(entry.data());
        Put(bytes.data(),0x80,hp);Put(bytes.data(),0x94,generation);Put(bytes.data(),0xc0,id);
    }
    void State(std::int64_t n){Put(bytes.data(),0x668,n);}
    Ptr Address()const{return reinterpret_cast<Ptr>(bytes.data());}
};
Native local,partner,other;std::array<Native,128> processes;
unsigned nextProcess{},stockCalls{},relayCalls{};std::int64_t processState=99;
nr_enemy::Link topology{};Id serial=100;
void* __fastcall Spawn(void*,void*){
    auto& p=processes[nextProcess++%processes.size()];p.Init(11000+nextProcess,350+nextProcess);p.State(processState);
    if(replaying)++relayCalls;else ++stockCalls;
    return p.bytes.data();
}
void BindDesc(void* d,unsigned offset,void* actor){
    if(!actor)return;const auto b=identity::BodyOf(reinterpret_cast<Ptr>(actor));Put(d,offset,b.entry);Put(d,offset+8,b.generation);
}
unsigned __fastcall Attached(Id cue,void* body,Id joint,unsigned mode,const void*,void* owner,Id){
    alignas(16) std::array<unsigned char,0x310> d{};const auto vt=base+0x2b0c8c8;
    Put(d.data(),0,vt);Put(d.data(),0x178,cue);Put(d.data(),0x2e8,joint);Put(d.data(),0x2f0,mode);
    BindDesc(d.data(),0x2c8,body);BindDesc(d.data(),0x2d8,owner);
    const auto result=SpawnHook(d.data(),nullptr);unsigned gen{};identity::Read(reinterpret_cast<Ptr>(result)+0x94,gen);return gen;
}
void Clock(Id at){testTick=at;topology.at=at;Link(topology,at);Bodies(local.Address(),partner.Address(),at);}
void Reset(bool host){
    Link({},testTick);testTick+=1000;local.Init(host?111:222,9);partner.Init(host?222:111,10);other.Init(333,11);
    base=0x140000000;spawn=&Spawn;attached=&Attached;installed=true;topology={101,202,3,9,testTick,true,host,true};
    processState=99;stockCalls=relayCalls=0;Clock(testTick);
}
unsigned NativeCue(Native& source,Id cue,Id joint=0,Native* owner=nullptr){
    return AttachedHook(cue,source.bytes.data(),joint,joint?3:2,nullptr,owner?owner->bytes.data():nullptr,0);
}
const nr_enemy::Signer& Signer(){static const auto signer=[](){encounter_join::Digest key{};key.fill(17);return nr_enemy::Signer(key);}();return signer;}
using Bytes=std::array<std::uint8_t,wire::Bytes>;
Bytes Pack(Id nr,Id cue,unsigned age,Id joint=0){
    auto sender=topology;sender.host=!sender.host;
    Packet p{{Kind::Spatial,static_cast<uint8_t>(joint?3:2),cue,joint},sender,nr,age};
    auto data=Encode(p);auto mac=Signer().Mac(data);Bytes b{};std::copy(data.begin(),data.end(),b.begin());
    std::copy(mac.begin(),mac.end(),b.begin()+wire::Payload);return b;
}
void Take(const Bytes& b){Must(Receive(b,testTick,[](Span data,Span sign){const auto m=Signer().Mac(data);return std::equal(m.begin(),m.end(),sign.begin(),sign.end());}),"production NSA1 consumes the signed packet");}
void Draw(){Present(reinterpret_cast<void*>(1),testTick,nullptr);}
#ifndef NR_JACKSON_GROUND_LEGACY
void Witness(){
    using namespace effect_row_detail;
    namespace evidence=standalone::r15_ground_evidence;
    Property prop{jointKey,left};const auto propPtr=reinterpret_cast<Ptr>(&prop);
    std::array<Row,3> rows{{{footEffect,3.f,1,propPtr},{Cue("gear-effect-upper"),3.f,1,propPtr},{footEffect,4.f,1,propPtr}}};
    EffectTrackView track{7722,reinterpret_cast<Ptr>(rows.data()),static_cast<std::int32_t>(rows.size()),0};
    alignas(16) std::array<unsigned char,4*48> records{};
    for(unsigned i=0;i<4;++i){const auto row=reinterpret_cast<Ptr>(&rows[(std::min)(i,2u)]);
        const auto owner=i==3?track.owner+1:track.owner;Put(records.data(),48*i,owner);Put(records.data(),48*i+8,row);Put(records.data(),48*i+0x1c,.75f);}
    alignas(16) std::array<unsigned char,0x18> ac{},hierarchy{},lookupHierarchy{};alignas(16) std::array<unsigned char,0x58> skeleton{},lookupSkeleton{};
    const auto entries=reinterpret_cast<Ptr>(records.data()),hier=reinterpret_cast<Ptr>(hierarchy.data());
    Put(ac.data(),0,entries);Put(ac.data(),0x8,4u);Put(ac.data(),0xc,4u);
    Put(skeleton.data(),0x50,hier);Put(hierarchy.data(),4,741u);
    Put(lookupSkeleton.data(),0x50,reinterpret_cast<Ptr>(lookupHierarchy.data()));Put(lookupHierarchy.data(),4,952u);
    std::array<Ptr,2> job{{reinterpret_cast<Ptr>(skeleton.data()),reinterpret_cast<Ptr>(lookupSkeleton.data())}};
    const auto pin=[&](const Native& actor){return standalone::ground_witness::Pin(actor.Address(),reinterpret_cast<Ptr>(job.data()));};
    const auto run=[&](const standalone::ground_witness::Binding& b,unsigned first,unsigned budget){
        standalone::ground_witness::Observe(reinterpret_cast<Ptr>(ac.data()),reinterpret_cast<Ptr>(&track),first,4,8800,
                                           b,budget);};
    const auto before=evidence::journal.Snapshot();const auto live=pin(partner);
    run(live,1,32);run(pin(local),1,32);run(live,1,1);run(live,4,32);
    job[0]=job[1];run(live,1,32);job[0]=reinterpret_cast<Ptr>(skeleton.data());
    Put(hierarchy.data(),4,831u);run(live,1,32);Put(hierarchy.data(),4,741u);
    partner.Init(444,78);run(live,1,32);partner.Init(444,77);
    const auto after=evidence::journal.Snapshot();const auto& row=after.recent.values[(after.recent.count-1)%after.recent.values.size()];
    Must(after.recent.count==before.recent.count+1&&row.route==evidence::Route::AnimationFoot&&row.actor==identity::BodyOf(partner.Address()).id&&
         row.rig==741&&row.cue==8800&&row.joint==left&&row.blend==.75f&&row.still>=250,
         "actual added 48-byte same-actor row is attributed to the displayed rig; prior/gear/wrong owner/actor/budget stay excluded");
}
#endif
void Run(bool host){
    Reset(host);const Id senderStart=testTick;
    NativeCue(local,plant,left);NativeCue(other,scuff);NativeCue(partner,toe,right);
    std::vector<Bytes> datagrams;
    const auto tx=[&](){Send(testTick,[](Span p){return Signer().Mac(p);},[&](Span bytes){Bytes b{};std::copy(bytes.begin(),bytes.end(),b.begin());datagrams.push_back(b);return true;});};
    tx();Clock(senderStart+55);tx();Clock(senderStart+190);tx();Clock(senderStart+245);tx();
    Must(datagrams.size()==3,"only one original local stock ground cue is sent three times; other bodies do not echo");
    Packet decoded{};for(unsigned i=0;i<3;++i){Must(Decode(Span(datagrams[i]).first(wire::Payload),decoded)&&decoded.event.cue==plant&&decoded.event.joint==left&&decoded.age==std::array<unsigned,3>{0,55,190}[i],"real send cadence includes delayed third attempt");}
    Reset(!host);const Id observed=testTick;NativeCue(partner,plant,left);Clock(observed+190);Take(datagrams[2]);Take(datagrams[2]);
    Clock(observed+217);Draw();Clock(observed+260);Draw();Take(datagrams[2]);Clock(observed+470);Draw();
    const auto delayed=relayCalls;Must(stockCalls==1,"one stock contact created on receiving machine");
    Reset(!host);auto start=testTick;Clock(start+12);auto first=Pack(++serial,toe,12,left);Take(first);
    processState=1;Clock(start+42);Draw();const auto submitted=processes[(nextProcess-1)%processes.size()].generation;
    Clock(start+52);const auto native=NativeCue(partner,toe,left);processes[(nextProcess-1)%processes.size()].State(99);
    // Mark the submitted relay ready even on the baseline which also created an independent native process.
    for(auto& p:processes)if(p.generation==submitted)p.State(99);
    Clock(start+100);Draw();Clock(start+160);Draw();
    const auto pending=stockCalls;Must(relayCalls==1,"one pending sound process submitted for a signed step");
#ifdef NR_JACKSON_GROUND_LEGACY
    Must(delayed==1&&pending==1&&native!=submitted,"published r93 reproduces late native duplicate and pending-bank duplicate");
    std::printf("r93 %s lateDuplicate=%u pendingDuplicate=%u\n",host?"P1-to-P2":"P2-to-P1",delayed,pending);
#else
    Must(delayed==0&&pending==0&&native==submitted,"late network cue or late native request reuses exactly one contact");
    Clock(start+161);processState=99;const auto second=NativeCue(partner,toe,left);
    Must(stockCalls==1&&second!=submitted,"one signed ground process can satisfy only one native request");
    Reset(!host);start=testTick;
    // Two identical snow plants close together. The first arriving signed packet is for the second contact.
    Clock(start+5);NativeCue(partner,plant,left);Clock(start+82);NativeCue(partner,plant,left);
    Clock(start+202);const auto later=++serial;Take(Pack(later,plant,120,left));Clock(start+230);Draw();
    for(const auto& h:heard)if(h.body==identity::BodyOf(partner.Address())&&h.at==start+82)Must(h.covered,"closest native plant is consumed first when packet order reverses");
    Clock(start+241);Take(Pack(++serial,plant,236,left));Clock(start+270);Draw();
    Must(stockCalls==2&&relayCalls==0,"each matched ground contact is covered once after stop");
    // A third legitimate same-cue stationary shuffle, another joint and actor-only mode all survive.
    Clock(start+280);Take(Pack(++serial,plant,0,left));Take(Pack(++serial,plant,0,right));Take(Pack(++serial,plant,0));
    Clock(start+308);Draw();Must(relayCalls==3,"new stationary contact, opposite joint and different mode all survive");
    auto before=stockCalls;const auto own=NativeCue(local,plant,right,&partner);
    Must(own&&stockCalls==before+1,"observer's own ground audio is preserved even with the partner in the owner field");
    processState=99;const auto otherNative=NativeCue(other,plant,right);Must(otherNative&&stockCalls==before+2,"another nearby genuine actor remains independent");
    Clock(start+950);Draw();Must(relayCalls==3,"no idle replay after the original queue lifetime");
    Reset(!host);start=testTick;Clock(start+10);Take(Pack(++serial,scuff,10));Clock(start+42);Draw();
    Must(relayCalls==1,"unmatched stationary scuff sounds even with no root displacement");
    Clock(start+50);const auto existing=processes[(nextProcess-1)%processes.size()].generation;
    Must(NativeCue(partner,scuff)==existing&&stockCalls==0,"native-after-ready obtains the existing generation");
    Clock(start+55);++topology.encounter;Clock(testTick);Must(NativeCue(partner,scuff)!=existing&&stockCalls==1,"new encounter cannot reuse previous emitter generation");
    Reset(!host);start=testTick;Clock(start+5);Take(Pack(++serial,plant,5,left));Clock(start+33);Draw();
    const auto oldPlant=processes[(nextProcess-1)%processes.size()].generation;
    Clock(start+66);Take(Pack(++serial,plant,6,left));Clock(start+93);Draw();
    const auto newPlant=processes[(nextProcess-1)%processes.size()].generation;
    Clock(start+101);Must(NativeCue(partner,plant,left)==newPlant,"late native request sees nearest eligible signed plant");
    Clock(start+112);Must(NativeCue(partner,plant,left)==oldPlant&&stockCalls==0,"second native request uses the remaining distinct signed generation");
    const auto landing=Cue("sfx-ellie-dland-hard-snow-thick");Must(ground::Cue(landing),"authored snow landing is indexed");
    Clock(start+340);Take(Pack(++serial,landing,200));Clock(start+352);NativeCue(partner,landing);
    Clock(start+370);Draw();Must(relayCalls==3&&stockCalls==1,"a delayed genuine landing cannot swallow a different later same-cue contact");
    const auto lateGeneration=processes[(nextProcess-1)%processes.size()].generation;
    Clock(start+381);Must(NativeCue(partner,landing)!=lateGeneration&&stockCalls==2,
        "late signed landing cannot swallow a fresh native foot outside the contact time window");
    Clock(start+390);Take(Pack(++serial,scuff,0));partner.Init(444,77);Clock(start+420);Draw();
    Must(relayCalls==3,"rebinding the replica retires pending signed ground events");
    Clock(start+710);Witness();
#endif
}
#ifndef NR_JACKSON_GROUND_LEGACY
#include "tests_ground_at_rest.hpp"
#endif
}
int main(){Run(true);Run(false);
#ifdef NR_JACKSON_GROUND_LEGACY
    std::puts("PASS published r93 Jackson ground duplicates reproduced on both roles");
#else
    for(const bool host:{false,true}){
        Reset(host);rested_ground::Cadence(Clock,host,false);
#ifndef NR_STATIONARY_GAIT_R100
        rested_ground::SignedContacts(host);
#endif
    }
#ifndef NR_STATIONARY_GAIT_R100
    std::puts("PASS stationary partner gait on verified native audio routes, distinct signed contacts and landings");
#endif
    std::puts("PASS Jackson ground source timing, both observer roles, deferred bank, repeat and stationary contacts");
#endif
    return 0;
}
