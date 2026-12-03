#pragma once
#include "src/r20_off_guard.hpp"

namespace r20_off_guard_fixture {
namespace guard=standalone::r20_off_guard;
using guard::Id;
inline guard::Candidate Sample(){
    guard::Candidate c{};
    c.npc={0x10100,0x20000,17,4};c.player={0x40100,0x50000,81,2};c.partner={0x60100,0x70000,99,3};
    c.scope=7;c.sampled=1000;c.expires=1750;c.proofRevision=5;c.flags=guard::Signed|guard::Exposed|guard::Readable;
    c.health=c.maximum=70;return c;
}
inline void Decisions(){
    guard::Candidates rows;auto c=Sample();const unsigned index=13;
    unsigned delivered{};guard::Outcome observation{};
    auto current=[](unsigned,const guard::Candidate&){return true;};
    auto observe=[&](unsigned,const guard::Candidate&,guard::Outcome o,Id){++delivered;observation=o;};
    const auto check=[&](bool original,Id now){return rows.Evaluate(c.npc.body,c.player.body,c.scope,now,original,current,observe);};
    rows.Begin(c.scope);rows.Publish(index,c);
    Check(check(true,1100).outcome==guard::Veto&&observation==guard::Veto,"full-health exposed runner refuses a positive stealth candidate before a move exists");
    Check(check(false,1100).outcome==guard::StockFalse,"original false cannot become eligible or be vetoed");
    c.flags=guard::Signed;rows.Publish(index,c);
    Check(check(true,1110).outcome==guard::StockUnaware,"host explicit clear preserves genuine stealth independent of a move sample");
    c.flags=guard::Readable;rows.Publish(index,c);
    Check(check(true,1100).outcome==guard::StockUnknown,"an unsigned guest awareness bit cannot select ordinary melee");
    c.flags=guard::Signed|guard::Exposed;rows.Publish(index,c);
    Check(check(true,1100).outcome==guard::StockUnknown,"a failed pre-action read leaves native eligibility intact");
    c.flags|=guard::Readable|guard::Occupied;c.move=nr_runner::Sid("switchblade-stab-chest-stun-finisher-sync");rows.Publish(index,c);
    Check(check(true,1100).outcome==guard::StockBusy,"a native stun finisher or active reaction is protected");
    c.flags&=~guard::Occupied;c.move=0;rows.Publish(index,c);
    Check(check(true,999).outcome==guard::StockUnknown&&check(true,1421).outcome==guard::StockUnknown,"local snapshot rejects stale or future samples");
    c.sampled=1600;rows.Publish(index,c);
    Check(check(true,1749).outcome==guard::Veto&&check(true,1750).outcome==guard::StockUnknown,"host deadline is exclusive and never renewed by reading");
    const auto previous=delivered;
    Check(!rows.Evaluate(c.npc.body,c.partner.body,c.scope,1620,true,current,observe).matched&&
          !rows.Evaluate(c.player.body,c.npc.body,c.scope,1620,true,current,observe).matched&&
          !rows.Evaluate(c.npc.body,c.player.body,c.scope+1,1620,true,current,observe).matched&&delivered==previous,
          "P1 proxy, unrelated actors and retired scope never consume a guest decision");
    // Addresses differing by one 32-KiB interval share this small hint bucket.
    auto other=c;other.npc.body+=0x8000;other.npc.id++;other.npc.handle+=0x80;rows.Publish(51,other);
    Check(check(true,1630).slot==index&&rows.Evaluate(other.npc.body,c.player.body,c.scope,1630,true,current,observe).slot==51,
          "a colliding faster lookup cannot donate another runner's eligibility");
    auto cancel=[&](unsigned slot,const guard::Candidate&){rows.Forget(slot);return true;};
    Check(!rows.Evaluate(c.npc.body,c.player.body,c.scope,1630,true,cancel,observe).matched&&!check(true,1630).matched,
          "a row retired during a decision fails open");
    rows.Begin(0);Check(!rows.Evaluate(other.npc.body,c.player.body,c.scope,1630,true,current,observe).matched,"lobby exit clears every row");
}

template<class T> void Store(std::uintptr_t at,const T& v){std::memcpy(reinterpret_cast<void*>(at),&v,sizeof(v));}
struct Object {
    alignas(16) std::array<std::uint8_t,0x620> object{};
    std::array<std::uintptr_t,2> slot{};
    guard::Identity who{};
    Object(Id id,unsigned generation){
        who={reinterpret_cast<std::uintptr_t>(object.data()),reinterpret_cast<std::uintptr_t>(slot.data()),id,generation};
        slot[1]=who.body;Store(who.body+0x80,who.handle);Store(who.body+0x94,generation);Store(who.body+0xc0,id);
    }
    native_join::native::Handle Handle()const{return {who.handle,who.generation,0};}
};
inline void* expectedNpc{};inline void* expectedTarget{};inline std::uint8_t originalByte{};inline unsigned calls{};
inline std::uint8_t __fastcall Native(void* npc,void* target){
    Check(npc==expectedNpc&&target==expectedTarget&&GetLastError()==17,"off-guard selector forwards both actors and incoming last error");
    ++calls;SetLastError(890);return originalByte;
}
template<class Extra> inline void NativeDecision(Extra extra){
    namespace e=standalone::enemies;namespace g=standalone::guest_combat;namespace a=standalone::r15_awareness;
    // Two committed pages stand in for the retail seat table and infected class slot.
    struct Region {
        void* memory=VirtualAlloc(nullptr,0x4130000,MEM_RESERVE,PAGE_NOACCESS);
        ~Region(){if(memory)VirtualFree(memory,0,MEM_RELEASE);}
    } region;
    const auto base=reinterpret_cast<std::uintptr_t>(region.memory);
    Check(base!=0,"fixture reserves a private retail address layout");
    for(const auto at:std::array<std::uintptr_t,2>{0x41227b0,guard::InfectedTable+guard::OffGuardSlot})
        Check(VirtualAlloc(reinterpret_cast<void*>((base+at)&~std::uintptr_t(4095)),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture commits its two data pages");
    Object infected(401,5),p2(502,8),p1(503,12);
    const auto slot=base+guard::InfectedTable+guard::OffGuardSlot,table=base+guard::InfectedTable;
    Store(infected.who.body,table);Store(slot,base+guard::OffGuardRva);
    Store(base+0x41227b0,p2.Handle());Store(base+0x41227c0,p1.Handle());
    alignas(16) std::array<std::uint8_t,0x58> health{};
    const auto component=reinterpret_cast<std::uintptr_t>(health.data());
    Store(infected.who.body+0x610,component);Store(component,base+g::HealthVtable);
    Store(component+0x40,70);Store(component+0x4c,70);
    const auto oldBase=native_join::native::game,oldScope=e::scopeVersion.load();
    const bool oldGuest=g::activeGuest.load(),oldWorld=e::worldActive.load(),oldAllowed=native_join::shared.actorAllowed.load();
    const auto savedOriginal=guard::original;
    const Id now=GetTickCount64(),scope=oldScope+1;const unsigned index=3;
    nr_enemy::Link link{312,819,2,8,now,true,false,true};
    a::channel.authority.Begin(link,scope,now,true);
    const standalone::r20_awareness::Binding proof{{19,400,401,2},3,{401,infected.who.handle,5},{502,p2.who.handle,8},{503,p1.who.handle,12}};
    a::channel.authority.Guest(link,scope,index,proof,now);
    native_join::native::game=base;e::scopeVersion=scope;e::worldActive=true;native_join::shared.actorAllowed=true;
    g::activeGuest=true;guard::Begin(true,scope);guard::original=&Native;
    auto c=Sample();c.scope=scope;c.npc=infected.who;c.player=p2.who;c.partner=p1.who;c.healthComponent=component;
    c.sampled=now;c.expires=now+guard::LocalLifeMs;c.proofRevision=a::channel.authority.Revision(index);
    guard::candidates.Publish(index,c);
    const auto ask=[&](std::uintptr_t target,std::uint8_t stock,std::uint8_t expected){
        expectedNpc=reinterpret_cast<void*>(infected.who.body);expectedTarget=reinterpret_cast<void*>(target);originalByte=stock;
        const auto before=calls;SetLastError(17);
        const auto answer=guard::Eligibility(expectedNpc,expectedTarget);
        Check(answer==expected&&calls==before+1&&GetLastError()==890,"native callback preserves stock byte and LastError except verified veto");
    };
    ask(p2.who.body,0,0);ask(p2.who.body,37,0);ask(p1.who.body,37,37);
    c.flags|=guard::Occupied;guard::candidates.Publish(index,c);ask(p2.who.body,37,37);
    c.flags&=~guard::Occupied;guard::candidates.Publish(index,c);
    g::activeGuest=false;ask(p2.who.body,37,37);g::activeGuest=true;
    Store(component+0x40,0);ask(p2.who.body,37,37);Store(component+0x40,70);
    Store(infected.who.body+0x94,6u);ask(p2.who.body,37,37);Store(infected.who.body+0x94,5u);
    Store(p1.who.body+0x94,13u);ask(p2.who.body,37,37);Store(p1.who.body+0x94,12u);
    Store(p2.who.body+0x94,9u);ask(p2.who.body,37,37);Store(p2.who.body+0x94,8u);
    Store(slot,base+guard::OffGuardRva+16);ask(p2.who.body,37,37);Store(slot,base+guard::OffGuardRva);
    ask(p2.who.body,37,0);
    extra(c,ask,link,index,base);
    guard::candidates.Publish(index,c);
    a::channel.authority.Forget(link,scope,index,now);
    ask(p2.who.body,37,37); // The signed revision changed between script publications.
    guard::Begin(false,scope);a::channel.authority.Begin(link,scope,now,false);
    guard::original=savedOriginal;native_join::native::game=oldBase;e::scopeVersion=oldScope;e::worldActive=oldWorld;
    native_join::shared.actorAllowed=oldAllowed;g::activeGuest=oldGuest;
}
inline void NativeDecision(){NativeDecision([](const auto&...){ });}
inline void TraceSample(){
    const auto c=Sample();guard::Mailbox positive,negative;guard::Sample s{};
    Check(negative.Put(c,guard::StockFalse,1100,0)&&positive.Put(c,guard::Veto,1101,37),"practice retains positive and negative observations independently");
    Check(!positive.Put(c,guard::Veto,1102,37)&&positive.Take(s)&&s.originalByte==37&&s.outcome==guard::Veto&&s.qpc&&s.at==1101&&
          s.candidate.health==70&&s.candidate.move==0&&!positive.Take(s),"a sampled predicate keeps its actual time and pre-action state");
    Check(!positive.Put(c,guard::Veto,1299,37)&&positive.Put(c,guard::Veto,1301,37),"practice samples are rate-limited without blocking native calls");
}
}
inline void R20OffGuardUnits(){
    r20_off_guard_fixture::Decisions();r20_off_guard_fixture::NativeDecision();r20_off_guard_fixture::TraceSample();
}
