#pragma once
namespace paired_melee_hit_tests {
using namespace contextual_dodge_motion_tests;
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace gate=standalone::engaged;
inline int Health(Id pool){int hp{};Require(mem::Read(pool+0x40,hp),"read fixture HP");return hp;}
inline void __fastcall Set(void* component,int value){Put(reinterpret_cast<Id>(component)+0x40,value);}
inline void __fastcall Debit(void* component,float amount,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    Set(component,(std::max)(0,Health(reinterpret_cast<Id>(component))-int(amount)));
}
inline void __fastcall Response(void* victim,void*,void* scratch,Id,Id){
    Id pool{};
    Require(mem::Read(reinterpret_cast<Id>(victim)+0x610,pool),"response victim");
    if(scratch)gc::SetHookImplementation(reinterpret_cast<void*>(pool),*static_cast<int*>(scratch));
}
struct World {
    Id address{},pool{};
    gc::Actor victim{};
    h::Observation lastObservation{};
    unsigned ordinary{},protectedWrites{},credits{};
    bool Current(const h::Event&)const{return true;}
    bool BindMelee(const h::Event& e,gc::Actor& actor,Id& body){
        body=address;actor=victim;return e.target.hostId==actor.id;
    }
    h::Observation Inspect(const h::Event&,h::Progress&){
        return lastObservation={h::Health::Alive,{1,victim.handle.generation,victim.handle.slot,pool},0,float(Health(pool))};
    }
    void MeleeDebit(Id storage,float amount){
        Require(storage==pool&&gc::issuingComponent==pool,"guest debit keeps the original component");
        ++protectedWrites;gc::NativeHost{}.MeleeDebit(pool,amount);
    }
    void ReadAppliedDebit(const h::Event&,Id,float){++credits;}
    bool Issue(const h::Event& e,const h::Observation&,unsigned){
        ++ordinary;Set(reinterpret_cast<void*>(pool),int(e.health.after));return true;
    }
    bool Confirm(const h::Event&,const h::Observation&)const{return true;}
};
inline void Run(){
    const bool priorHost=gc::activeHost,priorGuest=gc::activeGuest,practice=native_join::practiceProfile.exchange(false);
    const auto debit=std::exchange(gc::originalHealth,&Debit);
    const auto setter=std::exchange(gc::originalSet,&Set);
    for(bool host:{false,true})for(unsigned partner:{0u,1u}){
        impact_release_tests::Contact c(host,partner);c.Play(0,partner);
        gc::activeHost=host;gc::activeGuest=!host;
        const auto body=c.pair.defenderBody;
        alignas(16) std::array<std::byte,0x58> storage{};
        const auto pool=Address(storage);
        Put(body+0x610,pool);Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);
        gc::WeaponAttack attack{};
        attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);
        attack.Put(0x20,h::SwitchbladeWeapon);attack.Put(0x40,h::SwitchbladeFinishAmount);
        const auto event=Address(attack.data);
        gc::PhysicalBlow hit{};hit.incomingTarget=body;hit.incomingEvent=event;
        auto* prior=gc::physicalBlow.Set(&hit);
        const std::array<Id,2> controller{0,body};
        const auto reaction=[&]{return gate::Reaction(Address(controller),event);};
        const auto strike=[&](float amount){gc::HealthHookImplementation(reinterpret_cast<void*>(pool),amount,0,0,0,0,nullptr);};
        Put(pool+0x40,10);strike(4);
        Require(Health(pool)==6&&reaction()==bool(partner),"only the outside strike skips its reaction");
        strike(20);Require(Health(pool)==(partner?1:0),"outside hit stops at one, owner finisher kills");
        if(partner){
            strike(20);Require(Health(pool)==1,"repeated hit cannot spend the last HP");
            Put(pool+0x40,10);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);
            Require(Health(pool)==1,"absolute finishing setter stops at one");
            Put(pool+0x40,10);attack.Put(0x18,0u);attack.Put(0x20,nr_runner::Sid("pistol-beretta"));
            Require(!reaction(),"gun reaction passes");strike(20);Require(!Health(pool),"gun still kills");
            Put(pool+0x40,10);attack.Put(0x18,1u);attack.Put(0x20,standalone::player_shots::PipeBombItem);
            Require(!reaction(),"explosive reaction passes");strike(20);Require(!Health(pool),"explosive still kills");
            attack.Put(0x20,h::SwitchbladeWeapon);
            Put(pool+0x40,10);auto bad=mem::Seat(1);++bad.generation;
            Put(Address(c.s.f.playerRow)+0xd0,bad);
            Require(!reaction(),"stale pair passes");strike(20);Require(!Health(pool),"unreadable pair keeps stock HP");
            Put(Address(c.s.f.playerRow)+0xd0,mem::Seat(1));
        }
        gc::physicalBlow.Set(prior);
        const auto direct=[&](int* value,int expected){
            Put(pool+0x40,10);
            gc::WeaponResponse(&Response,reinterpret_cast<void*>(body),reinterpret_cast<void*>(event),value,0,0);
            Require(Health(pool)==expected&&!gc::physicalBlow.Get(),"only the actual response write can lower HP");
        };
        int surviving=6,zero=0;
        direct(nullptr,10);direct(&surviving,6);direct(&zero,partner?1:0);
        if(host){
            World world{body,pool,c.pair.defender};
            h::Event e{{101,202,1,1},91,{c.row.key.spawner,0,c.row.peerId,c.row.key.id},10,h::Cause::MeasuredMelee};
            e.health={10,0};
            h::Progress p{};Put(pool+0x40,10);
            Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==(partner?0:1)&&
                world.protectedWrites==1-partner&&world.ordinary==partner&&world.credits==1-partner,
                "host applies one signed hit and preserves the guest owner's lethal hit");
            if(!partner){
                p={};++e.serial;
                Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==1&&world.protectedWrites==1,
                    "a second guest strike at one is settled without a write");
            }
        }
        c.s.NpcAction({});
        direct(nullptr,10);direct(&surviving,6);direct(&zero,0);
        prior=gc::physicalBlow.Set(&hit);
        Put(pool+0x40,10);Require(!reaction(),"release restores ordinary reactions");strike(20);
        Require(!Health(pool),"free enemy dies on the first ordinary hit after release");
        gc::physicalBlow.Set(prior);
    }
    gc::activeHost=priorHost;gc::activeGuest=priorGuest;native_join::practiceProfile=practice;
    gc::originalHealth=debit;gc::originalSet=setter;
    const auto journal=gate::gateJournal.Json();
    for(auto path:{"paired melee clamp","paired melee reaction","paired melee relay clamp"})
        Require(journal.find(path)!=std::string::npos,"paired hit decisions traced");
    std::puts("PASS r609 both seats protect only the other player's registered opponent at one HP and skip the reaction");
    std::puts("PASS r609 owner finisher, gun, explosive, stale record and first free hit retain ordinary damage");
    std::puts("PASS r609 signed guest debit settles once at the host, including a repeat at one HP");
    std::puts("PASS r609 direct NPC response keeps dry and four-point knife contacts and clamps only an outside lethal setter");
}
}
