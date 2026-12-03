#pragma once
#include "tests_r31_bullets.hpp"

namespace r32_bullet_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
using Bytes=std::array<std::uint8_t,0x140>;

struct Replay {
    const h::Event& signedHit;
    h::BulletApplication& observation;
    float& hostHealth;
    unsigned& hostCalls;
};

struct StockHandler {
    static inline thread_local StockHandler* active{};
    const h::Event& shot;
    gc::Actor shooter,target;
    std::uintptr_t hp;
    unsigned calls{};

    static std::uint8_t __fastcall Receive(void* payload,void* victim){
        auto& f=*active;
        const auto event=reinterpret_cast<std::uintptr_t>(payload);
        const auto body=reinterpret_cast<std::uintptr_t>(victim);
        gc::HostBulletResponse::Header identity{};
        std::uintptr_t component{};float damage{};int before{};
        Check(f.target.Matches(body)&&native::Read(body+0x610,component)&&component==f.hp,"the original handler receives the bound host NPC");
        Check(native::Read(event+8,identity)&&identity.kind==0&&identity.weapon==f.shot.bullet.weapon&&
              identity.source.slot==f.shooter.handle.slot&&identity.source.generation==f.shooter.handle.generation&&
              f.shooter.Matches(native::Resolve(identity.source))&&native::Resolve(identity.source)!=native::Player(0),
              "the original handler resolves P2 through this host's own seat and reads P2's Beretta from the event");
        Check(native::Read(event+0x40,damage)&&damage==f.shot.amount&&native::Read(component+0x40,before)&&before==100,
              "the original handler sees the signed damage on the live enemy");
        Check(native::Write(component+0x40,(std::max)(0,before-static_cast<int>(damage))),"the modeled engine writes health through the actual target component");
        ++f.calls;return 73;
    }
};

inline bool Dispatch(Replay& replay,const nr_enemy::View& row,gc::Actor shooter,gc::Actor victim,std::uintptr_t hp){
    const auto& shot=replay.signedHit;
    const auto body=native::Resolve(victim.handle);
    const auto call=standalone::retail::positionalHitReturn;
    const auto now=GetTickCount64();
    Check(!replay.hostCalls&&native::Write(hp+0x40,100),"the host damage path starts with the independently allocated NPC at 100 HP");
    return r31_bullet_tests::Replay(shot,r31_bullet_tests::Jackson(shot.amount==1020.f),&replay.observation,[&]{
        // Construct the blank header and normalized ray observed in the exact retail wrapper.
        alignas(16) Bytes bytes{};
        const auto addr=reinterpret_cast<std::uintptr_t>(bytes.data());
        native::Write(addr,native::game+gc::HitEvent);
        native::Write(addr+0x40,shot.amount);native::Write(addr+0x44,1u);
        const auto& point=replay.observation.point;auto ray=replay.observation.direction;
        const auto length=std::sqrt(nr_impact::Length2(ray));for(float& axis:ray)axis/=length;
        native::Write(addr+0x110,point);native::Write(addr+0x120,ray);
        const auto blank=bytes;
        {
            auto result=replay.observation;
            gc::HostBulletResponse watch(result,shot,row.key,shooter,victim,body,hp);
            Check(watch.Prepare(addr,body,call+1,now)&&bytes==blank&&!result.stockEvent,"an unrelated native caller retains its original event");
            Check(watch.Prepare(addr,native::Player(0),call,now)&&bytes==blank&&!result.stockEvent,"a different target cannot inherit this shot");
            native::Write(addr+8,native::Seat(0));const auto hostShot=bytes;
            Check(watch.Prepare(addr,body,call,now)&&bytes==hostShot&&!result.stockEvent,"a real host shooter's handle is preserved");
            bytes=blank;auto different=point;different[2]+=1;
            native::Write(addr+0x110,different);const auto otherContact=bytes;
            Check(watch.Prepare(addr,body,call,now)&&bytes==otherContact&&!result.stockEvent,"another impact on the same NPC stays independent");
            bytes=blank;native::Write(addr+0x44,2u);const auto multiple=bytes;
            Check(watch.Prepare(addr,body,call,now)&&bytes==multiple&&!result.stockEvent,"a different contact count cannot borrow the signed shooter");
        }
        bytes=blank;
        {
            auto result=replay.observation;auto old=shooter;++old.handle.generation;
            gc::HostBulletResponse stale(result,shot,row.key,old,victim,body,hp);
            Check(!gc::DispatchFrom(bytes.data(),reinterpret_cast<void*>(body),call)&&result.withheld&&bytes==blank,
                  "a reused shooter cannot forward a previously signed hit to the game");
        }
        {
            auto result=replay.observation;auto old=victim;++old.id;
            gc::HostBulletResponse stale(result,shot,row.key,shooter,old,body,hp);
            Check(!gc::DispatchFrom(bytes.data(),reinterpret_cast<void*>(body),call)&&result.withheld&&bytes==blank,
                  "a reused target cannot inherit a previously signed hit");
        }
        {
            auto unknown=shot;unknown.bullet.weapon=0xfedcba9876543210ULL;auto result=replay.observation;
            gc::HostBulletResponse watch(result,unknown,row.key,shooter,victim,body,hp);
            Check(watch.Prepare(addr,body,call,now)&&result.guestSource&&!result.withheld&&!result.stockWeapon,
                  "a weapon without a local definition keeps the default while its shooter remains P2");
        }
        bytes=blank;
        StockHandler handler{shot,shooter,victim,hp};
        const auto saved=gc::original;
        StockHandler::active=&handler;gc::original=StockHandler::Receive;
        const gc::HostBulletResponse watch(replay.observation,shot,row.key,shooter,victim,body,hp);
        const auto answer=gc::DispatchFrom(bytes.data(),reinterpret_cast<void*>(body),call);
        gc::original=saved;StockHandler::active=nullptr;
        int after=-1;
        Check(answer==73&&handler.calls==1&&native::Read(hp+0x40,after)&&after==0&&replay.observation.guestSource&&
              replay.observation.stockWeapon==shot.bullet.weapon&&replay.observation.anonymousAtEntry&&!replay.observation.withheld,
              "one original call consumed both verified identities and changed the target's actual test HP");
        replay.hostCalls+=handler.calls;replay.hostHealth=static_cast<float>(after);
        return true;
    });
}
}
