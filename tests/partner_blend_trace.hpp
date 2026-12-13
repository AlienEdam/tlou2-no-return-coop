#pragma once
#include "../src/partner_blend_trace.hpp"
extern "C" unsigned TwTestBlendEntry(std::uintptr_t command);
extern "C" void TwTestBlendResume();
namespace partner_blend_tests {
inline void Run(){
    using namespace standalone::partner_blend;
    DrawHistory history;
    Check(history.Next(1,2,5,100,false)&&!history.CanHold(100),"first empty draw has no history");
    history.lastGood=100;
    Check(history.Next(1,2,6,116,true)&&history.CanHold(116)&&!history.Next(1,2,6,116,true),"one hold per render");
    Check(!history.CanHold(8257),"stale last-good expires during sustained bad output");
    for(unsigned change=0;change<5;++change){
        history={1,2,8,100,150};
        history.Next(change==0?3:1,change==1?3:2,change==2?11:9,change==3?501:167,change!=4);
        Check(!history.CanHold(167),"lease, scope, skipped frames, stale interval or rig change clears last-good");
    }
    std::puts("PASS completed partner draw holds only a continuous last-good rig");
    {
        namespace anim=standalone::animation;
        struct Rig {std::array<unsigned,2> calls{};};
        Rig rig;std::array<anim::Bone,2> locals{};
        for(auto& bone:locals)bone[7]=1;
        locals[1][0]=.25f;
        std::uint64_t models=3,worlds=3;
        anim::Layout l{};l.instance=reinterpret_cast<uintptr_t>(&rig)-0x40;
        l.locals=reinterpret_cast<uintptr_t>(locals.data());l.modelMask=reinterpret_cast<uintptr_t>(&models);
        l.worldMask=reinterpret_cast<uintptr_t>(&worlds);l.rig.core=l.rig.total=2;
        anim::DrawnLocals pose;
        const auto evaluate=[](void* ctx,unsigned i)->void*{++static_cast<Rig*>(ctx)->calls[i];return ctx;};
        Check(pose.Capture(l),"cache completed local joint values");
        locals[1][0]=0;
        Check(pose.Restore(l,evaluate)&&locals[1][0]==.25f&&models==0&&worlds==0&&rig.calls==std::array<unsigned,2>{1,1},
              "empty render restores drawn locals and rebuilds both joints under the live root");
        pose.bones[1][4]=2;locals[1][0]=.5f;
        Check(!pose.Restore(l,evaluate)&&locals[1][0]==.5f,"invalid saved rotation refuses before writing");
    }
    auto priorEntry=NR_BlendOriginal;
    NR_BlendOriginal=&TwTestBlendResume;
    const auto priorCommand=NR_BlendCommand.exchange(81);
    const bool forwarded=TwTestBlendEntry(17)==1&&TwTestBlendEntry(81)==1;
    NR_BlendCommand.store(priorCommand);NR_BlendOriginal=priorEntry;
    Check(forwarded,"observed and unrelated blend entries preserve stock state");
    const auto f=[](float weight){return std::bit_cast<unsigned>(weight);};
    const auto resolve=[](Id name){return Clip{name,17,name==51?7u:8u};};
    std::vector<unsigned> program{0x20003,3,0x60007,0,51,0,0,0,0x60007,0,52,0,1,0,
        0xc0009,0,1,0,2,f(.25f),0,0,0,0,71,0,0x2000d,2,0x60008,0,2,0,1,f(0),0x20004,0};
    Plan plan{};plan.receiver=7;
    Check(plan.Decode(program,resolve),"nested feather and final blend");
    const auto root=plan.nodes[plan.root],feather=plan.nodes[root.a];
    Check(root.slot==0&&root.weight==0&&plan.nodes[root.b].op==13&&feather.op==9&&feather.mode==2&&feather.maskSet==71&&
          feather.weight==.25f&&plan.nodes[feather.a].clip.hierarchy==7&&plan.nodes[feather.b].clip.hierarchy==8,
          "both prior slot versions survive in-place blend writes");
    program[31]=1;Check(!plan.Decode(program,resolve),"ambiguous third slot refused");program[31]=0;
    program.pop_back();Check(!plan.Decode(program,resolve),"incomplete list refused");program.push_back(0);
    std::vector<unsigned> longProgram{0x20003,1};for(unsigned i=0;i<192;++i)longProgram.insert(longProgram.end(),{0x2000d,0});
    longProgram.insert(longProgram.end(),{0x20004,0});Check(!plan.Decode(longProgram,resolve),"graph budget");
    const auto store=[](Id node,bool){return node==100?0:node==200?1:-1;};
    std::array<Plan,2> saved{};
    std::vector<unsigned> capture{0x20003,2,0x60007,0,51,0,0,0,0x40022,0,100,0,0x20004,0};
    Check(!plan.Decode(capture,resolve,store,nullptr)&&plan.terminated&&plan.captureMask==1,"capture preceding unblended program");
    saved[0].root=saved[0].Import(plan,plan.captured[0]);
    std::vector<unsigned> tail{0x20003,2,0x60007,0,52,0,1,0,0x40022,1,200,0,0x40021,0,100,0,
        0x40021,1,200,0,0x60008,0,1,0,1,f(.5f),0x100019,0,0x7d2e194a,0x0bd2e9d8,0,0,0,0,0,0,0,0,0,0,0,0,0x20004,0};
    Check(plan.Decode(tail,resolve,store,saved.data())&&plan.nodes[plan.output].op==25&&plan.nodes[plan.root].op==8,
        "post-blend weapon IK preserves both measured inputs");
    auto blend=plan.nodes[plan.root];
    Check(plan.nodes[plan.nodes[blend.a].a].clip.name==51&&plan.nodes[plan.nodes[blend.b].a].clip.name==52,
        "both interpolation stores resolve their original clips");
    Check(plan.Decode(tail,resolve,store,nullptr)&&plan.nodes[plan.nodes[plan.root].a].a==0,"expired prior snapshot stays unknown");
    std::array<std::array<float,12>,2> bones{};bones[0][7]=1;bones[1][4]=1;
    const auto rest=bones[0];std::array<Id,6> poseTable{};poseTable[2]=reinterpret_cast<Id>(bones.data());
    std::array<Id,6> masks{};masks[4]=Id{1}<<62;
    const auto read=[](Id at,void* dst,size_t bytes){std::memcpy(dst,reinterpret_cast<const void*>(at),bytes);return true;};
    Input measured{};
    // Slot one with descriptor stride two uses pointer two and mask words four and five.
    ObserveInput(measured,0,3,1,2,reinterpret_cast<Id>(poseTable.data()),reinterpret_cast<Id>(masks.data()),rest,read);
    ObserveInput(measured,1,3,0,2,reinterpret_cast<Id>(poseTable.data()),reinterpret_cast<Id>(masks.data()),rest,read);
    Check(measured.sampled==3&&measured.nearReference[0]==Fact::No&&measured.nearReference[1]==Fact::Unknown&&
          Written({0,Id{1}<<63},64)&&!Written({0,Id{1}<<63},65),"pre-blend slot, mask, and actual joint rotation");
    bones[1]=rest;Input reference{};
    ObserveInput(reference,0,3,1,2,reinterpret_cast<Id>(poseTable.data()),reinterpret_cast<Id>(masks.data()),rest,read);
    Check(reference.nearReference[0]==Fact::Yes,"second input can independently measure near reference");
    auto t=std::make_unique<Trace>();auto& s=t->pending;
    Check(s.plan.Decode(program,resolve),"fixture graph restored");s.plan.receiver=7;
    s.key={1,2,3,4,5,6};s.slots[1]=2;t->command=77;t->serial=13;const auto before=NR_BlendSerial.exchange(13);
    s.inputs[0].sampled=1;s.inputs[0].nearReference[0]=Fact::No;s.inputs[0].mask[0][0]=Id{1}<<63;
    auto stale=s.key;++stale.generation;
    t->Draw(s.key,Fact::Yes,true,12);t->Draw(s.key,Fact::No,true,13);t->Draw(s.key,Fact::Yes,false,13);t->Draw(stale,Fact::Yes,true,13);
    Check(t->emitted==0,"only visible same-binding near-reference draws");
    t->Draw(s.key,Fact::Yes,true,13);t->Draw(s.key,Fact::Yes,true,13);
    auto json=t->Report();
    Check(t->emitted==1&&json.find("\"rotationNearReference\":false")!=std::string::npos&&
          json.find("\"hierarchyMatch\":false")!=std::string::npos&&json.find("\"upperJoints\":[null")!=std::string::npos,
          "per-input measured and unreadable are distinct");
    const auto held=s.key;
    t->KeepHeldGraph(held.frame,99,held.generation+1);
    Check(t->heldNext==0,"a stale generation cannot pin a graph");
    t->KeepHeldGraph(held.frame,99,held.generation);
    t->KeepHeldGraph(held.frame,99,held.generation);
    Check(t->heldNext==1,"one pinned graph per source and rig");
    for(unsigned i=0;i<130;++i){++s.key.frame;t->Draw(s.key,Fact::Yes,true,13);}
    Check(t->used==128&&t->lost==3,"bounded history overwrites counted");
    Check(t->heldGraphs[0].sample.key==held&&t->Report().find("\"hierarchyMatch\":false")!=std::string::npos,
          "the held graph survives ordinary history rollover");
    NR_BlendSerial.store(before);
    std::cout<<"PASS remote player final blend preserves its input ancestry and samples only visible near-reference draws\n";
}
}
