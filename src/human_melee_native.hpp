#pragma once
#include "player_dodge_native.hpp"
#include "human_state_native.hpp"

namespace standalone::human_melee_trace::native {
namespace mem=native_join::native;
inline Id Now(){return enemy_motion::Micros(tw_movement::NowMs());}
inline std::optional<Pose> Frame(Id address){
    const auto p=infected_melee_frame::ReadWorldInput(address);
    if(!p)return {};
    return Pose{p->position[0],p->position[1],p->position[2],p->rotation[0],p->rotation[1],p->rotation[2],p->rotation[3]};
}
inline std::optional<Pose> BoundFrame(Id at){
    std::array<unsigned,2> tags{};Id parent{};
    if(!at||!mem::Read(at,tags)||tags[0]!=0x7fcccccc||tags[1]!=0x7fcccccc||!mem::Read(at+8,parent)||parent)return {};
    return Frame(at);
}
inline bool Live(const Role& r){
    Id id{};
    return r.actor&&r.slot&&r.generation&&mem::Resolve({r.slot,static_cast<unsigned>(r.generation),0})==r.actor&&
           mem::Read(r.actor+0xc0,id)&&id==r.id;
}
inline bool Identify(void* descriptor,Record& row){
    if(!enemies::worldActive.load(std::memory_order_relaxed)||native_join::practiceProfile)return false;
    const Id at=reinterpret_cast<Id>(descriptor);
    std::array<mem::Handle,4> actors{};
    Id def{};
    if(!mem::Read(at+8,actors)||!actors[0].slot||!actors[1].slot||
       actors[0].slot==actors[1].slot||actors[2].slot||actors[3].slot)return false;
    for(unsigned i=0;i<2;++i){
        auto& r=row.roles[i];
        r.slot=actors[i].slot;r.generation=actors[i].generation;r.actor=mem::Resolve(actors[i]);
        if(!r.actor||!mem::Read(r.actor+0xc0,r.id)||!r.id)return false;
    }
    const bool firstHuman=enemy_animation::Family(row.roles[0].actor)==2;
    const auto npc=firstHuman?0u:1u;
    if(!firstHuman&&enemy_animation::Family(row.roles[1].actor)!=2)return false;
    row.playerRole=1-npc;
    const auto player=row.roles[row.playerRole].actor;
    if(player==mem::Player(0))row.seat=0;
    else if(player==mem::Player(1))row.seat=1;
    else return false;
    const auto link=enemies::CurrentLink();
    if(!link.Fresh(GetTickCount64()))return false;
    const auto v=enemies::FindLocal(row.roles[npc].id);
    if(!v.key||!v.paired||!v.alive||!v.peerAlive||v.friendly||!v.peerId||
       v.key.run!=link.run||v.key.encounter!=link.encounter||!link.hostBoot||!link.joinBoot||
       !mem::Read(at,def)||!def||!mem::Read(def,row.move)||!row.move)return false;
    row.life={link.hostBoot,link.joinBoot,link.run,link.encounter,v.key.spawner,v.key.occurrence,
              link.host?v.key.id:v.peerId,link.host?v.peerId:v.key.id};
    row.host=link.host;
    // These are the stock descriptor's two world inputs. They do not prove an authored clip offset.
    row.reference=Frame(at+0x50);row.locator=Frame(at+0xa0);
    return Live(row.roles[0])&&Live(row.roles[1]);
}
inline Id PlayerSlot(Id actor,Id& controller){
    Id table{},owner{};
    if(!mem::Read(actor,table)||table!=mem::game+tw_player_locator::PlayerVtable||
       !mem::Read(actor+0x3108,controller)||!controller||!mem::Read(controller,table)||
       table!=mem::game+tw_player_paired::ControllerTable||!mem::Read(controller+0x118,owner)||owner!=actor)return 0;
    return controller+0x130;
}
inline Id HumanSlot(Id actor,Id& controller){
    Id agent{},data{},table{};
    if(enemy_animation::Family(actor)!=2||!mem::Read(actor,table)||
       !human_state::native::Method(table,melee_getter::Slot,mem::game+melee_getter::NpcGetter)||
       !mem::Read(actor+0x1bc8,agent)||!agent||!mem::Read(agent+8,data)||!data||
       !mem::Read(data+0x28,controller)||!controller||!mem::Read(controller,table)||
       !human_state::native::Method(table,0xe8,mem::game+infected_melee_draw::ActionGetter))return 0;
    return controller+0x18;
}
inline bool Snapshot(Record& row){
    row.bindingRead=false;
    const auto link=enemies::CurrentLink();
    if(!enemies::worldActive||link.host!=row.host||link.hostBoot!=row.life[0]||link.joinBoot!=row.life[1]||
       link.run!=row.life[2]||link.encounter!=row.life[3]||mem::Player(row.seat)!=row.roles[row.playerRole].actor||
       !Live(row.roles[0])||!Live(row.roles[1]))return false;
    row.frame=enemies::WaveFrame();
    unsigned generation{};
    row.resultGeneration=row.result&&mem::Read(row.result+0x94,generation)?generation:0;
    for(unsigned i=0;i<2;++i){
        auto& role=row.roles[i];
        role.rig=role.model=0;mem::Read(role.actor+0x1c0,role.rig);mem::Read(role.actor+0x1b0,role.model);
        role.pose=Frame(role.actor+0x100);role.controller=role.allocation=role.allocationGeneration=role.move=role.clip=0;
        role.allocationSlot=0;role.ordered=role.slotKnown=false;
        const auto slot=i==row.playerRole?PlayerSlot(role.actor,role.controller):HumanSlot(role.actor,role.controller);
        mem::Handle handle{},again{};
        if(!slot||!mem::Read(slot,handle))continue;
        const auto action=mem::Resolve(handle);
        if(!action){
            if(victim_roots::NoActor(handle)&&mem::Read(slot,again)&&again.slot==handle.slot&&again.generation==handle.generation)
                role.slotKnown=true;
            continue;
        }
        const auto name=human_state::native::CachedName(action);
        human_state::native::DefinitionCache cache{};
        std::array<mem::Handle,4> roles{};
        if(!name||!mem::Read(action+0xe90,cache)||!cache.definition||!mem::Read(action+0x1108,roles))continue;
        const bool ordered=roles[0].slot==row.roles[0].slot&&roles[0].generation==row.roles[0].generation&&
            roles[1].slot==row.roles[1].slot&&roles[1].generation==row.roles[1].generation&&
            victim_roots::NoActor(roles[2])&&victim_roots::NoActor(roles[3]);
        Id clip{},defAgain{},track{},trackAgain{};
        const auto read=[](Id at,auto& v){return mem::Read(at,v);};
        if(ordered&&RoleTrack(cache.definition,i,read,track)&&track)read(track+0x20,clip);
        if(!mem::Read(slot,again)||again.slot!=handle.slot||again.generation!=handle.generation||
           mem::Resolve(again)!=action||!mem::Read(action+0xe90,defAgain)||defAgain!=cache.definition||
           human_state::native::CachedName(action)!=name||!Live(role)||
           (clip&&(!RoleTrack(cache.definition,i,read,trackAgain)||track!=trackAgain)))continue;
        role.slotKnown=true;role.allocationSlot=handle.slot;role.allocation=action;role.allocationGeneration=handle.generation;role.move=*name;role.ordered=ordered;role.clip=clip;

    }
    return Live(row.roles[0])&&Live(row.roles[1]);
}
// Only positive stock identity transitions classify a normal ending. Failed reads
// leave the observation missing and retain the actual loss and its time.
inline const char* Ended(const Record& row){
    const auto link=enemies::CurrentLink();
    if(!enemies::worldActive||link.hostBoot!=row.life[0]||link.joinBoot!=row.life[1]||
       link.run!=row.life[2]||link.encounter!=row.life[3])return "encounter ended";
    unsigned actionGeneration{};
    if(row.result&&row.resultGeneration&&mem::Read(row.result+0x94,actionGeneration)&&actionGeneration!=row.resultGeneration)
        return OldAllocation;
    for(unsigned i=0;i<2;++i){
        const auto& r=row.roles[i];
        Id actor{},id{},rig{},model{};unsigned generation{};
        if(mem::Read(r.slot+8,actor)&&actor!=r.actor)return "actor handle retired";
        if(mem::Read(r.actor+0x94,generation)&&generation!=r.generation)return "actor generation retired";
        if(mem::Read(r.actor+0xc0,id)&&id!=r.id)return "actor identity retired";
        if(r.rig&&mem::Read(r.actor+0x1c0,rig)&&r.rig!=rig)return "actor rig retired";
        if(r.model&&mem::Read(r.actor+0x1b0,model)&&r.model!=model)return "actor model retired";
    }
    for(unsigned i=0;i<2;++i){
        const auto& r=row.roles[i];
        if(row.result&&r.allocation==row.result&&r.ordered){
            Id controller{};mem::Handle current{};
            const auto slot=i==row.playerRole?PlayerSlot(r.actor,controller):HumanSlot(r.actor,controller);
            if(slot&&mem::Read(slot,current)&&(!current.slot||current.generation!=r.allocationGeneration||
                    (mem::Resolve(current)&&mem::Resolve(current)!=row.result)))return LeftAddress;
        }
    }
    return nullptr;
}
inline void Configure(bool on){
    if(!on){enabled.store(false,std::memory_order_release);return;}
    clockUs=&Now;journal.ended=&Ended;
    identify=&Identify;snapshot=&Snapshot;micros=&Now;boundFrame=&BoundFrame;
    journal.currentDraw=[](Record& row){
        const Id gen=row.resultGeneration;
        const std::array rigs{row.roles[0].rig,row.roles[1].rig};
        const std::array models{row.roles[0].model,row.roles[1].model};
        row.bindingRead=row.result&&gen&&rigs[0]&&rigs[1]&&models[0]&&models[1]&&Snapshot(row)&&row.resultGeneration==gen&&
            rigs==std::array{row.roles[0].rig,row.roles[1].rig}&&models==std::array{row.roles[0].model,row.roles[1].model};
        return row.bindingRead&&BothBound(row);
    };
    const bool ready=fibers.Prepare()&&dispatch.Prepare()&&lookups.Prepare()&&incoming.Prepare();
    if(!ready)journal.Lost(BindingLost,ActionEvidence,{},0,0,Forever);
    enabled.store(ready,std::memory_order_release);
}
}
