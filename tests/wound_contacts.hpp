#pragma once
#include "../src/guest_combat.hpp"
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace r267_wound_contact_tests {
namespace gc=standalone::guest_combat;
namespace hs=standalone::r15_host_audio;
namespace hit=standalone::hits;
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
constexpr Ptr image=0x140000000;
constexpr std::uint64_t revolver=2437210214528333943ULL;
constexpr DWORD InterruptedContact=0xe2670101UL;
constexpr hit::Scope room{267011,267012,91,2};
inline void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}

struct Actor {
    alignas(16) std::array<std::uint8_t,0x5540> bytes{};
    std::array<Ptr,2> slot{};
    mem::Handle handle{};
    Ptr Address(){return reinterpret_cast<Ptr>(bytes.data());}
    void Init(unsigned ix,unsigned generation,std::uint64_t id){
        slot[1]=Address();handle={reinterpret_cast<Ptr>(slot.data()),generation,0};
        mem::Write(Address()+0x80,handle.slot);mem::Write(Address()+0x94,generation);
        mem::Write(Address()+0xc0,id);mem::Write(Address()+0x5528,ix);
    }
};
struct Room {
    const bool host;
    Actor owner{};std::array<Actor,2> victims{};
    alignas(16) std::array<std::array<std::uint8_t,0x80>,2> health{};
    std::array<nr_enemy::View,2> rows{};
    gc::ProtectedCopies copies;
    hit::Channel channel;
    encounter_join::Digest key{};
    void* caller{};
    Ptr Hp(unsigned i){return reinterpret_cast<Ptr>(health[i].data());}
    static hit::Target Target(unsigned i){return {267101,static_cast<std::uint16_t>(i),26101ULL+i,26201ULL+i};}
    explicit Room(bool isHost,void* fiber):host(isHost),channel(isHost?hit::Origin::Host:hit::Origin::Guest),caller(fiber){
        owner.Init(0,86,267501);
        key[1]=219;channel.Pair(key);channel.Link(room,host,GetTickCount64());copies.Select(room);
        for(unsigned i=0;i<2;++i){
            const auto t=Target(i);const auto local=host?t.hostId:t.guestId;
            victims[i].Init(i+2,96+i,local);
            mem::Write(victims[i].Address()+0x610,Hp(i));mem::Write(Hp(i),image+gc::HealthVtable);
            mem::Write(Hp(i)+0x40,150);mem::Write(Hp(i)+0x4c,200);
            auto& row=rows[i];row.key={room.run,room.encounter,31,t.spawner,local,t.occurrence};
            row.slot=i;row.paired=row.alive=row.peerAlive=true;row.peerId=host?t.guestId:t.hostId;
            copies.Remember(room,row,gc::Identify(victims[i].Address()));
        }
        for(auto& victim:victims)Check(static_cast<bool>(copies.FindCopy(room,gc::Identify(victim.Address())).key),
                                      "each injured actor needs its own signed roster slot");
    }
};
struct Trial {
    Room& game;unsigned slot{},loss{},writes{},nested{};
    bool matched{},foreignMasked{},nestedRestored{},clean{},interrupt{};std::uint8_t returned{};
    std::unique_ptr<gc::WeaponAttack> event=std::make_unique<gc::WeaponAttack>();
    Trial(Room& g,unsigned i,unsigned amount):game(g),slot(i),loss(amount){
        event->Put(0,image+gc::HitEvent);event->Put(8,g.owner.handle);
        event->Put(0x18,0u);event->Put(0x20,revolver);event->Put(0x40,static_cast<float>(loss));
        event->Put(0x68,this);
    }
    void StockDebit(){++writes;mem::Write(game.Hp(slot)+0x40,150-static_cast<int>(loss));}
};
inline Trial* From(void* event){Trial* result{};mem::Read(reinterpret_cast<Ptr>(event)+0x68,result);return result;}
inline bool NoSelector(){
    return !standalone::clicker_reaction::observing.Get()&&!standalone::enemy_wound_surface::Current();
}
inline bool Clear(){return !gc::effectiveContact.Get()&&!hs::contactWatch.Get()&&NoSelector();}
inline std::uint8_t __fastcall MaskedGuest(void* event,void*){
    auto& t=*From(event);t.foreignMasked=!gc::effectiveContact.Get()&&NoSelector()&&
        !gc::CaptureDebit(room,t.game.owner.handle,t.game.Hp(t.slot),1.f,GetTickCount64());
    ++t.nested;return 17;
}
inline std::uint8_t __fastcall GuestStock(void* event,void* victim){
    auto& t=*From(event);auto& g=t.game;auto* first=gc::effectiveContact.Get();
    if(t.interrupt){RaiseException(InterruptedContact,0,0,nullptr);return 0;}
    SwitchToFiber(g.caller);
    auto* own=gc::effectiveContact.Get();
    t.matched=first&&own==first&&own->victim==reinterpret_cast<Ptr>(victim)&&own->local.handle==g.owner.handle;
    t.nestedRestored=gc::WithEffective(nullptr,&MaskedGuest,event,victim)==17&&gc::effectiveContact.Get()==first;
    const auto now=GetTickCount64();const auto hp=g.Hp(t.slot);
    if(!gc::CaptureDebit(room,g.owner.handle,hp,static_cast<float>(t.loss),now)&&
       !gc::CaptureSet(room,g.owner.handle,hp,150-static_cast<int>(t.loss),now))t.StockDebit();
    return 73;
}
inline std::uint8_t HostTrack(Trial& t){
    auto& g=t.game;const auto body=g.victims[t.slot].Address();const auto now=GetTickCount64();
    const auto lookup=[&](gc::Actor owner,gc::Actor victim,hit::Time tick){
        hs::Action a{};a.link={room.hostBoot,room.guestBoot,room.run,room.encounter,tick,true,true,true};
        a.key=g.rows[t.slot].key;a.peer=g.rows[t.slot].peerId;a.player=owner;a.victim=victim;return a;
    };
    const auto valid=[&](const hs::Action& a,hit::Time,bool){
        return a.key==g.rows[t.slot].key&&a.player.Matches(g.owner.Address())&&a.victim.Matches(body);
    };
    auto* e=t.event->data.data();auto* v=reinterpret_cast<void*>(body);
    return hs::Track(e,v,now,false,image,g.owner.handle,lookup,valid,g.channel,[&](void*,void*){
        auto* first=hs::contactWatch.Get();
        if(t.interrupt){RaiseException(InterruptedContact,0,0,nullptr);return std::uint8_t{0};}
        SwitchToFiber(g.caller);
        auto* own=hs::contactWatch.Get();
        t.matched=first&&own==first&&own->body==body&&own->source==g.owner.handle;
        hs::Track(nullptr,nullptr,now,false,image,g.owner.handle,lookup,valid,g.channel,[&](void*,void*){
            auto* mask=hs::contactWatch.Get();t.foreignMasked=mask&&mask!=first&&!mask->component&&NoSelector();return std::uint8_t{0};
        });
        return hs::Track(e,v,now,true,image,g.owner.handle,lookup,valid,g.channel,[&](void*,void*){
            ++t.nested;t.nestedRestored=hs::contactWatch.Get()==first;hs::Note(g.Hp(t.slot));t.StockDebit();return std::uint8_t{73};
        });
    });
}
inline void Dispatch(Trial& t){
    auto& g=t.game;
    t.returned=g.host?HostTrack(t):gc::RunContact(g.copies,g.channel,room,g.owner.handle,image,
        reinterpret_cast<Ptr>(t.event->data.data()),g.victims[t.slot].Address(),GetTickCount64(),&GuestStock,false,{},nullptr,true);
}
inline bool Interrupted(Trial& t){
    __try{Dispatch(t);return false;}
    __except(GetExceptionCode()==InterruptedContact?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
}
inline void WINAPI RunContact(void* data){
    auto& t=*static_cast<Trial*>(data);auto& g=t.game;
    Dispatch(t);
    t.clean=Clear();
    SwitchToFiber(g.caller);
}
inline void Compare(bool host,bool overlapping,void* caller){
    auto g=std::make_unique<Room>(host,caller);
    Trial a{*g,0,51},b{*g,1,27};
    auto* af=CreateFiber(0,&RunContact,&a);auto* bf=CreateFiber(0,&RunContact,&b);
    if(!af||!bf){if(af)DeleteFiber(af);if(bf)DeleteFiber(bf);throw std::runtime_error("create wound comparison fibers");}
    SwitchToFiber(af);
    const bool callerClean=Clear();
    if(overlapping){SwitchToFiber(bf);SwitchToFiber(af);SwitchToFiber(bf);}
    else{SwitchToFiber(af);SwitchToFiber(bf);SwitchToFiber(bf);}
    DeleteFiber(af);DeleteFiber(bf);
    Check(callerClean&&Clear()&&a.clean&&b.clean,"retired or suspended damage callbacks leaked their watch, contact or selector");
    for(const auto* trial:{&a,&b}){
        int hp{};const bool measured=mem::Read(g->Hp(trial->slot)+0x40,hp)&&hp==150-static_cast<int>(trial->loss);
        if(trial->returned!=73||trial->writes!=1||trial->nested!=1||!trial->matched||!trial->foreignMasked||!trial->nestedRestored||!measured){
            std::fprintf(stderr,"wound contact host=%d overlapping=%d victim=%u returned=%u writes=%u nested=%u owner=%d masked=%d restored=%d hp=%d\n",
                         host,overlapping,trial->slot,static_cast<unsigned>(trial->returned),trial->writes,trial->nested,
                         trial->matched,trial->foreignMasked,trial->nestedRestored,hp);
            throw std::runtime_error("the stock debit, owner, victim or nested callback changed during an enemy gunshot");
        }
    }
    const std::string_view label=host?"Standalone-r41-host-enemy-hit":"Standalone-r23-guest-enemy-hit";
    const auto mac=encounter_join::Hmac(g->key,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    std::array<unsigned,2> proofs{};std::array<std::uint64_t,2> serials{};
    g->channel.Flush(GetTickCount64(),[&](hit::Bytes packet){
        hit::Event event{};hit::Kind kind{};unsigned age{};
        Check(hit::Decode(mac,packet,kind,event,age)&&kind==hit::Kind::Request&&event.scope==room&&event.target.occurrence<2,
              "each host or guest sends an authenticated measured debit");
        const unsigned slot=event.target.occurrence,loss=slot?b.loss:a.loss;
        Check(event.target==Room::Target(slot)&&event.cause==hit::Cause::MeasuredBullet&&event.amount==static_cast<float>(loss)&&
              event.health.before==150.f&&event.health.after==150.f-static_cast<float>(loss),"a shot used another enemy's health readback");
        serials[slot]=event.serial;++proofs[slot];
    });
    Check(g->channel.queued==2&&proofs[0]==1&&proofs[1]==1&&serials[0]&&serials[1]&&serials[0]!=serials[1],
          "two simultaneous injuries require two distinct, once-only signed damage events");
    Trial interrupted{*g,0,10};interrupted.interrupt=true;const auto watched=hs::watched.load();
    int unchanged{};
    Check(Interrupted(interrupted)&&Clear()&&hs::watched.load()==watched&&g->channel.queued==2&&
          mem::Read(g->Hp(0)+0x40,unchanged)&&unchanged==99,"an interrupted native submission must release its witness and leave health untouched");
}
inline void Run(){
    const bool converted=!IsThreadAFiber();
    auto* caller=converted?ConvertThreadToFiber(nullptr):GetCurrentFiber();
    Check(caller,"identify the current damage worker");
    try{for(bool host:{false,true})for(bool overlap:{false,true})Compare(host,overlap,caller);}
    catch(...){if(converted)ConvertFiberToThread();throw;}
    if(converted)ConvertFiberToThread();
}
}
