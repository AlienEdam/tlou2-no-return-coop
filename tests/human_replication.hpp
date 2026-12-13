#pragma once
#include "../src/human_state_queries.hpp"
#include "../src/human_draw_posture.hpp"

namespace human_replication_tests {
struct Probe {
    using Id=std::uint64_t;
    std::vector<Id> calls;
    std::optional<Id> Behavior(){calls.push_back(1);return 123;}
    std::optional<bool> Cover(){calls.push_back(2);return true;}
    std::optional<bool> Combat(){calls.push_back(3);return true;}
    std::optional<bool> Stun(){calls.push_back(4);return true;}
    std::optional<Id> Melee(){calls.push_back(5);return 456;}
};

inline void StateQueryBudget(){
    namespace h=standalone::human_state;
    wchar_t dir[MAX_PATH]{},file[MAX_PATH]{};
    Check(GetTempPathW(MAX_PATH,dir)&&GetTempFileNameW(dir,L"hsq",0,file),"create disposable human-state INI");
    struct Cleanup{const wchar_t* path;~Cleanup(){DeleteFileW(path);}} cleanup{file};
    Check(h::FromIni(file),"missing human trace option defaults on");
    const auto setting=[&](const wchar_t* value){
        Check(WritePrivateProfileStringW(L"NoReturnStandalone",L"TraceHumanState",value,file)!=FALSE,"write human trace test option");
        return h::FromIni(file);
    };
    std::array<h::SlotGate,2> gates{};
    Probe probe;unsigned classReads{},samples{};standalone::enemy_motion::HumanSample observed{};
    bool human=true;
    const auto poll=[&](unsigned slot,h::Id now,bool enabled,unsigned aware){
        gates[slot].Poll(enabled,now,[&]{++classReads;return human;},[&](h::Id tick){
            ++samples;observed=h::Read(probe,17,55,9,tick,{aware,true,true});
        });
    };
    poll(0,50,setting(L"0"),1);
    Check(!samples&&!classReads&&probe.calls.empty(),"off bypasses all human queries");
    const bool on=setting(L"1");
    human=false;poll(0,75,on,1);human=true;
    Check(!samples&&probe.calls.empty(),"infected cannot spend a human sample");
    poll(0,100,on,1);
    const std::vector<h::Id> all{1,2,3,4,5};
    Check(probe.calls==all&&samples==1&&observed.tick==100&&observed.melee==456&&observed.flags==31,
          "five read-only observations with no melee participant lookups");
    poll(0,100,on,1);poll(0,199,on,1);poll(0,99,on,1);
    Check(probe.calls==all,"same slot, failed publication or backward tick cannot retry early");
    probe.calls.clear();poll(1,100,on,0);
    const std::vector<h::Id> cached{1,2,4,5};
    Check(probe.calls==cached&&samples==2&&(observed.flags&standalone::enemy_motion::Combat),
          "second slot samples independently and reuses a measured combat result");
    probe.calls.clear();poll(0,200,on,1);
    Check(probe.calls==all&&observed.tick==200&&samples==3,"next attempt at exactly 100 ms");
    std::cout<<"PASS r343 human state switch and per-slot 100 ms budget bound all retail queries\n";
}

inline void NativeReads(){
    namespace n=standalone::human_state::native;
    using Bytes=std::vector<std::uint8_t>;
    using Ptr=n::Ptr;
    const Ptr base=0x140000000ull;
    const auto address=[](Bytes& b){return reinterpret_cast<Ptr>(b.data());};
    const auto put=[](Bytes& b,unsigned offset,const auto& value){
        Check(offset+sizeof(value)<=b.size(),"synthetic human field fits its object");
        std::memcpy(b.data()+offset,&value,sizeof(value));
    };
    Bytes body(0x3040),bodyTable(0xe98),agent(16),agentTable(0x70),data(0x30),controller(0x898),
          ctrlTable(0x130),melee(0x30),meleeTable(0xf0),slot(16),action(0xeb8),owner(0x60),definition(16);
    put(body,0,address(bodyTable));put(bodyTable,0xe90,base+0x4d1c90);
    put(agent,0,address(agentTable));put(agentTable,0x68,base+0x47eab0);put(agent,8,address(data));
    put(data,0x18,address(controller));put(controller,0,address(ctrlTable));put(ctrlTable,0x128,base+0x601ca0);
    put(controller,0x70,1u);put(controller,0x890,0x200u);
    const auto stunned=controller;
    Check(n::Stun(base,address(agent),address(data))==true&&controller==stunned,"read stock stun mask without modifying the controller");
    put(controller,0x890,1u);
    Check(n::Stun(base,address(agent),address(data))==false,"unrelated controller bit is clear");
    put(data,0x28,address(melee));put(melee,0,address(meleeTable));put(meleeTable,0xe8,base+0x623810);
    const auto readMove=[&]{return n::Melee(base,address(body),address(data));};
    Check(readMove()==0,"an empty native action handle is an observed idle action");
    put(melee,0x18,n::mem::Handle{address(slot),7,0});put(slot,8,address(action));put(action,0x94,7u);
    put(action,0xe90,n::DefinitionCache{address(definition),address(owner),5,0,9});
    put(owner,0x58,9u);put(definition,0,n::Id{345});
    const auto currentAction=action,currentOwner=owner;
    Check(readMove()==345&&action==currentAction&&owner==currentOwner,"cached name preserves the entire action, use byte and owner");
    put(owner,0x58,10u);
    Check(!readMove()&&action==currentAction,"stale definition stays stale and unclassified");
    put(action,0x94,8u);
    Check(!readMove(),"recycled action generation cannot supply a move");
    Bytes component(0x288),record(0x770),methods(0x2b0);
    put(body,0x3038,address(component));put(component,0,base+0x2b7bbd0);
    n::Contact key{33,2,4,0};put(component,0xc8,key);put(component,0x280,address(record));
    put(record,0,address(methods));put(record,0x20,address(component)+0x260);put(record,0x760,key);
    put(methods,0x80,base+0x6ba1d0);put(methods,0x2a8,base+0x6b6470);put(methods,0,base+0x6b9cd0);
    put(methods,0x70,base+0x6b6300);put(methods,0x220,base+0x6ba0c0);put(methods,0x78,base+0x6b5ef0);
    put(record,0x75c,std::uint8_t{0x80});put(record,0xd0,std::uint8_t{2});put(record,8,3);
    const auto combatRecord=record;
    Check(n::SelectedCombat(base,address(body))==true&&record==combatRecord,"read the selected combat contact without changing it");
    put(record,8,6);Check(n::SelectedCombat(base,address(body))==false,"retail excludes state six from combat");
    put(methods,0x80,Ptr{});Check(!n::SelectedCombat(base,address(body)),"an unknown virtual record stays unknown");
    std::cout<<"PASS r343 bound human state reads leave controller and resource caches unchanged\n";
}

inline standalone::human_posture::Torso Posture(){
    namespace hp=standalone::human_posture;
    std::array<unsigned char,256> rig{},art{};
    std::array<effect_row_detail::NamedJoint,2> names{{{hp::jointNames[1],0},{hp::jointNames[0],0}}};
    std::array<nr_enemy::pose::NativePose,2> poses{};
    poses[0].position={4,4.5f,2,1};poses[1].position={4,4,2,1};
    std::uint64_t mask=3;
    auto put=[](auto& bytes,unsigned offset,auto value){std::memcpy(bytes.data()+offset,&value,sizeof(value));};
    put(rig,0x28,art.data());put(rig,0xe8,poses.data());put(rig,0xa0,&mask);
    put(art,0x44,2u);put(art,0x48,2u);put(art,0x68,names.data());
    const auto at=reinterpret_cast<std::uintptr_t>(rig.data());
    const char* refusal{};
    auto sample=hp::Read(at,1000,refusal);
    Check(refusal==nullptr,"both resolved joints clear the refusal");
    Check(sample&&(*sample)[0]==hp::Point{4,4,2}&&(*sample)[1]==hp::Point{4,4.5f,2},"resolved pelvis and neck by name");
    mask=2;Check(!hp::Read(at,1001,refusal)&&std::string_view(refusal)=="neck world row inactive","inactive neck cannot describe cover");
    mask=3;names[0].name=hp::jointNames[0];
    Check(!hp::Read(at,1002,refusal)&&std::string_view(refusal)=="neck name changed","cached neck identity changed");
    Check(!hp::Read(at,2000,refusal)&&std::string_view(refusal)=="pelvis lookup","ambiguous pelvis name refused");
    // Completed locals of a crouched rig with no evaluated world rows.
    std::array<unsigned char,512> hierarchy{};
    std::array<effect_row_detail::NamedJoint,3> ordered{{{0,0},{hp::jointNames[0],0},{hp::jointNames[1],0}}};
    std::array<nr_enemy::pose::LocalJoint,3> local{};
    local[0].position[1]=90.f;  // the hierarchy root is the origin of this measurement
    local[1].position[1]=.5f;
    local[1].scale[1]=2.f;
    local[2].position[1]=.25f;
    put(art,0x44,3u);put(art,0x48,3u);put(art,0x68,ordered.data());
    put(art,0x50,hierarchy.data());put(rig,0xd8,hierarchy.data());put(rig,0xe0,local.data());
    put(hierarchy,0x2c,0x60u);put(hierarchy,0x70,std::uint16_t{3});put(hierarchy,0x72,std::uint16_t{3});
    put(hierarchy,0x3c,0x88u);put(hierarchy,0x9c,0x38u);
    put(hierarchy,0xc4,-1);put(hierarchy,0xd4,0);put(hierarchy,0xe4,1);
    mask=0;
    std::optional<hp::Heights> heights;
    Check(!hp::Read(at,2001,refusal,&heights)&&heights==hp::Heights{.5f,1.f},"crouched heights survive inactive world rows");
    local[1].rotation={1,0,0,0};
    Check(!hp::Read(at,2002,refusal,&heights)&&heights==hp::Heights{.5f,0.f},"ancestor rotation and scale apply to the neck");
    // Move the hierarchy origin and rotate its local axes into world-up.
    // Both target Y values in the hierarchy frame stay fixed across this move.
    auto drawnMatrix=nr_enemy::pose::Identity;
    drawnMatrix[0]=-1.f;drawnMatrix[5]=-2.f;drawnMatrix[13]=70.f;
    std::optional<hp::Heights> projected;
    local[0].position[1]=-1.f;local[0].rotation={1,0,0,0};
    hp::Read(at,2002,refusal,&heights,&drawnMatrix,&projected);
    Check(heights==hp::Heights{.5f,0.f}&&projected==hp::Heights{3.f,2.f},"root and drawn rig orient both posture heights");
    local[0].position[1]=-.5f;
    hp::Read(at,2002,refusal,&heights,&drawnMatrix,&projected);
    Check(heights==hp::Heights{.5f,0.f}&&projected==hp::Heights{2.f,1.f},"root crouch changes both physical measurements");
    put(hierarchy,0xe4,2);
    Check(!hp::Read(at,2003,refusal,&heights,&drawnMatrix,&projected)&&!heights&&!projected,"cyclic joint path cannot produce posture evidence");
    return *sample;
}

inline void Run(){
    StateQueryBudget();NativeReads();
    namespace m=standalone::enemy_motion;
    m::Journal journal;
    const m::Room room{21,55,1,3};
    const m::Actor human{room,71,73,79,0,101,m::Human,false,111,113,117,119};
    m::Draw d{};d.actor=human;d.frame=314;d.us=200000;d.alive=d.visible=true;d.rig=m::Point{4,3,2};
    d.humanYaw=-179.f;
    d.torsoWorld=Posture();d.rootJointHeights=std::array{.5f,1.f};
    d.rigPostureHeights=std::array{1.f,1.5f};
    d.humanState={.scope=12,.id=79,.tick=167,.behavior=1234,.generation=101,.flags=m::Cover};
    journal.SetRoom(room);journal.Observe(d);
    Check(journal.WatchedRig(117).generation==101,"human writer watch retains the specific lifetime");
    m::WriterCall w{};w.actor=journal.WatchedRig(117);w.before={1,0,0};w.after={2.1f,0,0};
    w.firstFrame=w.lastFrame=314;w.beginUs=199000;w.endUs=199500;w.site=m::ActorMatrixStore;w.matrix=true;
    for(const char* name:{"host stream","native local","signed action","refused: unknown caller"}){
        w.humanOrigin=name;journal.Writer(w);
    }
    journal.HumanWriter(w.actor,"refused: exit readback or binding");
    const auto status=journal.Status();
    Check(status.find("\"target\":[21,55,1,3,71,0,73,79]")!=std::string::npos,"writer target includes room and both actor IDs");
    for(const char* name:{"host stream","native local","signed action","refused: unknown caller"})
        Check(status.find(std::string("\"")+name+"\":{\"calls\":1,\"changedOver1mm\":1}")!=std::string::npos,"human writer disposition");
    Check(status.find("\"refused: exit readback or binding\":{\"calls\":1,\"changedOver1mm\":0}")!=std::string::npos,"a refused readback cannot claim movement");
    std::string bytes;journal.Drain([&](const std::string& s){bytes+=s;return true;});
    Check(bytes.find("\"pelvisWorld\":[4,4,2],\"neckWorld\":[4,4.5,2]")!=std::string::npos,"serialize both active posture joints");
    Check(bytes.find("\"postureHeights\":[[0,0.5,1]]")!=std::string::npos,"posture heights identify the source draw");
    Check(bytes.find("\"rigPostureHeights\":[[0,1,1.5]]")!=std::string::npos,"projected height has independent provenance");
    std::puts("PASS r474 cover height survives inactive world rows");
    std::puts("PASS human draw records the visible pelvis and neck on the same rig");
    Check(bytes.find("\"humanDraws\":[[0,-179,167,1234,0,4,0]]")!=std::string::npos&&
          bytes.find("\"human\"")!=std::string::npos,"serialize measured yaw and sampled human state");
    Check(std::string_view(m::Kind(6))=="untyped","ambiguous infected recipe is distinct from a native human");
    {m::StreamWriter outer(11);{m::StreamWriter nested(22);Check(m::streamBody==22,"nested writer identity");}
     Check(m::streamBody==11,"restore outer writer identity");}
    Check(!m::streamBody&&w.before==m::Point{1,0,0}&&w.after==m::Point{2.1f,0,0},"recording preserves the supplied writer readbacks");
    std::cout<<"PASS r343 human draw and writer observation preserves stock arguments and identity\n";
}
}
