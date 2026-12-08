#pragma once
#include "peer_death_damage.hpp"

namespace r61_credit_tests {
using Id=std::uint64_t;
namespace debit=standalone::peer_death_damage;
inline bool Scenario(std::string_view name){
    return name=="nonlethal-host"||name=="nonlethal-retry"||name=="retired-readback";
}
struct Fight {
    r60_death_tests::Enemy actor;
    const std::string mode;
    bool checkedSurvivor{};
    unsigned localHits{};
    explicit Fight(Id id,std::string_view name):mode(name){
        Check(r52_native::Initialize(),"installed retail image for the two-origin damage comparison");
        const auto base=r52_native::RetailBase();
        Check(debit::Verify(base),"retail health bindings before the ownership comparison");
        actor.Init(base,id,mode=="retired-readback"?100:12000,15000,1);
        actor.retireOnReturn=mode=="retired-readback";
    }
    ~Fight(){r52_native::Close();}
    template<class Gate> ej::DeathAttempt Request(Gate gate){
        const auto target=actor.Target();
        ej::DeathAttempt out{};
        if(!target.Same()||!gate(false,target.actor.handle.generation)||!gate(true,target.actor.handle.generation))return out;
        out.issued=actor.Apply(target,[&]{return gate(false,target.actor.handle.generation);},out.damage);
        return out;
    }
    static void __fastcall PhysicalDebit(std::uintptr_t component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
        auto& e=*r60_death_tests::Enemy::receiving;
        Check(component==r60_death_tests::Enemy::Address(e.health)&&amount==2000.f&&
              !standalone::enemies::applyingHostHealth&&!standalone::guest_combat::issuingComponent&&
              a==0&&b==0&&c==1&&d==0,"P1 applies the remaining 2000 HP outside the guest damage scope");
        Check(debit::ReadHp(e.base,component)==2000,"the host hit follows the first surviving debit");
        e.HP(0);
    }
    void PhysicalFinish(){
        Check(!localHits,"one independent local finish");
        const auto saved=actor.methods[0x18/8];actor.methods[0x18/8]=reinterpret_cast<std::uintptr_t>(&PhysicalDebit);
        r60_death_tests::Enemy::receiving=&actor;
        int after{};
        const bool returned=debit::historical_fixture::Invoke(actor.base,r60_death_tests::Enemy::Address(actor.body),2000.f,after);
        actor.methods[0x18/8]=saved;r60_death_tests::Enemy::receiving=nullptr;
        Check(returned&&after==0&&actor.Dead(),"stock NPC method and local native death complete the host finish");++localHits;
    }
    void Advance(ej::EnemyBook& book,const nr_enemy::View& victim,Id guestId){
        if(actor.calls!=1||checkedSurvivor||mode=="retired-readback")return;
        Check(!actor.Dead()&&!book.MirroredGuestShot(victim,guestId)&&!book.MirroredGuestKill(victim,guestId),
              "a surviving native debit cannot supply any numbered or unnumbered guest kill");
        checkedSurvivor=true;
        if(mode=="nonlethal-host")PhysicalFinish();
    }
};
inline void Units(){
    using D=ej::PeerDeathDamage;
    Check(D{}.CanConfirmDeath()&&D{10000.f,70,0}.CanConfirmDeath()&&D{10000.f,70,-25}.CanConfirmDeath()&&
          !D{10000.f,12000,2000}.CanConfirmDeath()&&!D{10000.f,70,{}}.CanConfirmDeath(),
          "terminal versus positive, negative and unreadable NPC health at attribution");
}
}
