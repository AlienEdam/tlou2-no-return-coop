#pragma once
#include "../src/peer_death_damage.hpp"
#include "../src/host_hit_writes.hpp"

namespace standalone::peer_death_damage::historical_fixture {
inline constexpr std::uintptr_t Amount=0x2affea8,DebitMethod=0x1d4fbb0;
inline bool Invoke(std::uintptr_t base,std::uintptr_t body,float amount,int& after){
    using Debit=int(__fastcall*)(std::uintptr_t,float,std::uint8_t,std::uint8_t,std::uint8_t);
    __try{after=reinterpret_cast<Debit>(base+DebitMethod)(body,amount,0,1,0);return true;}
    __except(NR_FREEZE_FILTER(110, r15_context::NativeException(GetExceptionCode()))){return false;}
}
template<class Current,class Attempt,class Abandon> bool Apply(std::uintptr_t base,const Target& target,Current current,Receipt& receipt,Attempt attempt,Abandon abandon){
    if(!Supported(base,target)||!current()||!target.Same())return false;
    std::uintptr_t healthTable{},hp{},max{};float amount{};
    if(!mem::Read(target.component,healthTable)||!healthTable||
       !mem::Read(healthTable+0xb8,hp)||!mem::Read(healthTable+0xc8,max)||
       !tw_player_locator::MatchImagePointers(base,[&](auto image){return hp==image+CurrentHp&&max==image+MaxHp;})||
       !mem::Read(base+Amount,amount)||!std::isfinite(amount)||amount<=0.f)return false;
    const auto before=ReadHp(base,target.component);
    std::uintptr_t tableAgain{};
    if(before<=0||!current()||!target.Same()||!mem::Read(target.component,tableAgain)||tableAgain!=healthTable)return false;
    if(!attempt())return false;
    if(!target.Same()){abandon();return false;}
    const enemies::HealthScope mirror(target.actor.id);
    // The confirmed-death helper marks the resolved NPC before the health call.
    mem::Write(target.body+0x32,std::uint8_t{1});
    int after{};
    if(!Invoke(base,target.body,amount,after))return false;
    receipt={amount,before,target.Same()?std::optional<int>{after}:std::nullopt};
    return true;
}
template<class Current> bool Apply(std::uintptr_t base,const Target& target,Current current,Receipt& receipt){
    return historical_fixture::Apply(base,target,current,receipt,[]{return true;},[]{});
}
}
namespace r52_native {bool Initialize();std::uintptr_t RetailBase();void Close();}
namespace r60_death_tests {
namespace debit=standalone::peer_death_damage;
namespace retail=standalone::enemy_death::retail;
using Id=std::uint64_t;
struct Enemy {
    alignas(16) std::array<std::uint8_t,0x630> body{};
    alignas(16) std::array<std::uint8_t,0x68> health{};
    std::array<std::uintptr_t,2> entry{};
    std::array<std::uintptr_t,0x220/8> methods{};
    unsigned calls{};
    bool retireOnReturn{};
    int minimumHp{};
    Id id{};
    std::uintptr_t base{};
    inline static thread_local Enemy* receiving{};
    template<class T> static std::uintptr_t Address(T& a){return reinterpret_cast<std::uintptr_t>(a.data());}
    template<class T> static void Put(auto& buffer,unsigned offset,T value){std::memcpy(buffer.data()+offset,&value,sizeof(value));}
    void HP(int value){Put(health,0x40,value);}
    void Init(std::uintptr_t image,Id local,int hp,int capacity,unsigned kind=0){
        base=image;id=local;calls=0;retireOnReturn=false;minimumHp=0;
        body={};health={};methods={};
        entry[1]=Address(body);
        Put(body,0,base+retail::Classes.at(kind));Put(body,0x80,Address(entry));
        Put(body,0x94,std::uint32_t{6});Put(body,0xc0,id);Put(body,0x610,Address(health));
        methods[0x18/8]=reinterpret_cast<std::uintptr_t>(&ComponentDebit);
        methods[0x28/8]=base+0x1feca60;methods[0xb8/8]=base+debit::CurrentHp;methods[0xc8/8]=base+debit::MaxHp;
        Put(health,0,Address(methods));Put(health,0x4c,capacity);HP(hp);
    }
    static void __fastcall ComponentDebit(std::uintptr_t component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
        auto& e=*receiving;
        Check(component==Address(e.health)&&amount==10000.f&&a==0&&b==0&&c==1&&d==0,"retail NPC forwarded the amount and four flags to the exact HP component");
        Check(e.body[0x32]==1&&standalone::enemies::applyingHostHealth==e.id&&!standalone::guest_combat::issuingComponent,
              "peer roster death is isolated from original weapon or melee-hit attribution");
        const auto before=debit::ReadHp(e.base,component);
        e.HP((std::max)(e.minimumHp,before-static_cast<int>(amount)));++e.calls;
        if(e.retireOnReturn)e.entry[1]=0;
    }
    debit::Target Target(){return debit::Identify(Address(body),id);}
    bool Dead(){const auto state=retail::Invoke(base,Address(body));Check(state.has_value(),"stock NPC death predicate returned");return *state;}
    template<class Gate> bool Apply(const debit::Target& target,Gate gate,debit::Receipt& receipt){
        receiving=this;
        const bool entered=debit::historical_fixture::Apply(base,target,gate,receipt);
        receiving=nullptr;
        return entered;
    }
};
inline void Controls(std::uintptr_t base){
    Check(debit::Verify(base),"native peer death method, table slots and amount match the mapped retail image");
    Enemy e;e.Init(base,58933,12000,15000,2);
    const auto t=e.Target();const auto accept=[]{return true;};
    debit::Receipt first{},second{};
    Check(t.Same()&&debit::Lookup(e.id,[](int kind,int flags){Check(kind==16&&!flags,"stock process service and flags");return std::uintptr_t{87};},
          [&](auto registry,Id id,int mode){Check(registry==87&&id==e.id&&mode==7,"registry receives the actual script ID");return Enemy::Address(e.body);})==t.body,
          "exact NPC process returned");
    Check(e.Apply(t,accept,first)&&first.amount==10000.f&&first.before==12000&&first.after==2000&&!e.Dead(),
          "an enemy above ten thousand current HP survives the first confirmed-death debit");
    Check(e.Apply(t,accept,second)&&second.before==2000&&second.after==0&&e.Dead()&&e.calls==2,
          "an independently permitted second attempt reaches the native death predicate");
    Check(!e.Apply(t,accept,second)&&e.calls==2,"already-dead enemy receives no more damage");
    e.Init(base,31386,70,850);e.minimumHp=-25;
    Check(e.Apply(e.Target(),accept,second)&&second.after==-25&&second.CanConfirmDeath()&&e.Dead(),
          "negative returned HP is distinguishable from an unavailable post-call observation");
    e.Init(base,31386,70,850);
    const auto old=e.Target();
    unsigned reads{};
    Check(!e.Apply(old,[&]{return ++reads==1;},second)&&e.calls==0&&!e.body[0x32],"a withdrawn roster cannot dispatch after the HP read");
    reads=0;
    Check(!e.Apply(old,[&]{if(++reads==2)Enemy::Put(e.body,0x94,std::uint32_t{7});return true;},second)&&!e.calls,
          "reused native serial between the HP read and debit protects the new occupant");
    Enemy::Put(e.body,0x94,std::uint32_t{6});
    reads=0;
    Check(!e.Apply(old,[&]{if(++reads==2)Enemy::Put(e.body,0x610,std::uintptr_t{});return true;},second)&&!e.calls,
          "detached HP component is never debited");
    e.Init(base,31386,70,850);e.entry[1]=0;
    Check(!old.Same()&&!e.Apply(old,accept,second)&&!e.calls&&!e.body[0x32],"retired handle cannot apply a delayed death");
    Enemy moved;moved.Init(base,31386,70,850,1);
    Check(!debit::Identify(Enemy::Address(moved.body),58933).actor.id&&moved.Target().actor.handle.generation==old.actor.handle.generation&&
          moved.Apply(moved.Target(),accept,second)&&second.before==70&&second.after==0&&moved.calls==1&&!e.calls,
          "fresh script-ID resolution can address a moved process with the same native serial");
}
struct Fixture {
    std::uintptr_t base{};
    std::array<Enemy,3> enemies{};
    explicit Fixture(const std::array<Id,3>& ids,bool enabled){
        if(!enabled||!r52_native::Initialize())return;
        base=r52_native::RetailBase();Controls(base);
        for(unsigned i=0;i<ids.size();++i)enemies[i].Init(base,ids[i],i==2?150:70,i==2?600:850,i);
    }
    ~Fixture(){if(base)r52_native::Close();}
};
}
