#pragma once
#include "tests_r108_dodge_targets.hpp"

namespace r118_dodge_world_tests {
using namespace contextual_dodge_motion_tests;
namespace vr=standalone::victim_roots;

inline void OneRole(bool guest,bool witnessed){
    Fixture f;NativeLease native(f,guest);
    constexpr Id moveName=9777220599417369600ULL; // P2 evades the stalker, episode 25
    r98_dodge_targets::StockAction stock{f,witnessed?moveName:melee::PlayerDodgeRoot};stock.Select();
    alignas(16) std::array<std::byte,0x70> pause{};
    constexpr std::uintptr_t pauseSlot=0x360e568;
    Require(VirtualAlloc(reinterpret_cast<void*>(f.image.base+(pauseSlot&~std::uintptr_t{4095})),4096,
                         MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture game pause state");
    Put(f.image.base+pauseSlot,Address(pause));
    const replay::Pair pair{{native.link.run,native.link.encounter,1,5454861603677196160ULL,enemyId,0},
                            enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    auto& mirror=replay::mirror;mirror={};
    const auto ready=[](const auto&){return replay::Occupancy::Ready;};
    auto live=f.proof.action;bool enemyOnly=false;
    // ReadCurrent calls the stock virtual physical-participant lookup. Model its
    // return, not the position grant. Real stock participant records are supplied below.
    const auto read=[&](const auto&){return std::optional<replay::Action>{enemyOnly?replay::Action{}:live};};
    const auto tick=[&]{replay::MaintainObserver(native.link,GetTickCount64(),[&](const auto& p){return p==pair;},read,ready,
        [](const auto&,const auto&){return false;},[](const auto&,const auto&){return false;});};
    SignedMoves(native.link,f.scope,!guest,[&](const auto& exchange,const auto&){
        auto first=Opening(0);first.spawner=pair.enemy.spawner;first.ordinal=0;first.hostId=first.guestId=enemyId;
        first.name=stock.name;first.witnessedPair=witnessed;first=exchange(first);
        const auto now=GetTickCount64();
        const auto result=witnessed?mirror.PlayerMelee(f.scope,now,first,pair,[&]{return read(pair);},[&]{return ready(pair);},
            [](const auto&){return true;},[&](const auto&){return vr::Submission{live,false};},[&]{return now;}):
            mirror.StartOrAdvance(f.scope,now,first,pair,[&]{return read(pair);},[&](const auto&){return live;},[&]{return now;});
        Require(result==replay::Result::Started,"opposite role received and accepted the actual signed dodge opening");
        if(!witnessed){
            melee::Move direction{};Require(replay::Next(first,melee::DodgeBack,direction),"calculate the recorded paired direction");
            direction=exchange(direction);f.SetAction(direction.name,directionLineage);live=f.proof.action;
            Require(mirror.StartOrAdvance(f.scope,now,direction,pair,[&]{return read(pair);},[&](const auto&){return live;},[&]{return now;})
                    ==replay::Result::AlreadyPlaying,"the host's recorded back dodge reached the observer");
        }
        tick();const auto action=live.instance;
        // The verified NetCharacter participant getter resolves the same playable
        // handle. The old strict reader discards this entire observation.
        Put(Address(f.playerRow),f.image.base+paired::NetCharacterRow);
        Put(action+0x1118,mem::Handle{});Put(action+0x1128,mem::Handle{});
        tick();
        auto access=owner::Access(f.actor,GetTickCount64());
        Require(access.mode==owner::RootMode::ContextualDodge,"signed owner position must continue for the unpaired partner during enemy pressure");
        for(unsigned i=1;i<=20;++i){
            const auto at=GetTickCount64();
            const float frac=static_cast<float>(i)/20;
            const float x=witnessed?403.49f+1.03f*frac:402.12f-.29f*frac;
            const float z=witnessed?233.47f+.27f*frac:234.43f+1.70f*frac;
            const Body sent{{x,1.74f,z,1.f,0.f,0.f,0.f,1.f}};
            const auto draw=f.DrawSigned(guest,i,sent,at);
            if(!draw.locatorValid)continue;
            tick();access=owner::Access(f.actor,GetTickCount64());
            const auto applied=f.Place(draw.locator,access,GetTickCount64());
            Require(f.Read(f.actor+0x100).v==applied.v&&f.Selected(),"the authenticated draw reaches the observer's physical frame and cache");
        }
        Put(action+0x10f0,Address(f.enemyRow));
        Require(!f.Selected()&&owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Blocked,
                "a real enrolled grab invalidates the last applied locator before another script tick");
        Put(action+0x10f0,std::uintptr_t{});
        Put(action+0x1118,f.physical.handle);tick();
        Require(owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Blocked,"a living third target cannot inherit the window");
        Put(action+0x1118,f.enemyHandle);tick();
        Require(owner::Mode(f.actor,GetTickCount64())==owner::RootMode::ContextualDodge,"the exact pair can resume after fresh evidence");
        Put(Address(pause)+0x63,std::uint8_t{1});
        Require(owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Blocked,"pausing invalidates the cached native grant");
        Put(Address(pause)+0x63,std::uint8_t{0});
#if __has_include("src/tw_player_dodge_world.hpp")
        Require(owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Blocked,"resuming from pause cannot revive an old SET");
        enemyOnly=true;
        f.definition[0]=standalone::stalker_swings::LeftDownward.strike;
        Put(action+0x10e8,Address(f.enemyRow));Put(action+0x1108,f.enemyHandle);Put(action+0x1118,f.replica.handle);
        tick();dodge::Episode evidence{};
        Require(standalone::tw_player_dodge_world::Current(f.actor,GetTickCount64(),f.session,evidence)&&
                owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Ordinary,
                "a stalker-only track can target the partner while its ordinary signed locator stays active");
        Put(action+0x10f0,Address(f.playerRow));
        Require(!standalone::tw_player_dodge_world::Current(f.actor,GetTickCount64(),f.session,evidence),
                "enrolling the actual player in the stalker action invalidates its earlier standalone NPC evidence");
        Put(action+0x10f0,std::uintptr_t{});
        Require(!standalone::tw_player_dodge_world::Current(f.actor,GetTickCount64(),f.session,evidence),
                "a grab releasing its row does not revive the previous granted epoch");
        enemyOnly=false;f.definition[0]=live.name;
        Put(action+0x10e8,Address(f.playerRow));Put(action+0x1108,f.replica.handle);Put(action+0x1118,f.enemyHandle);tick();
#endif
        if(witnessed){
            auto hit=first;hit.name=0xd02b61ee2930108eULL;hit.phase={first.name,first.name,1};hit=exchange(hit);
            const auto wait=mirror.PlayerMelee(f.scope,now,hit,pair,[&]{return read(pair);},[]{return replay::Occupancy::Unknown;},
                [](const auto&){return false;},[](const auto&){return vr::Submission{};},[&]{return now;},&dodge::Clear);
            Require(wait==replay::Result::Wait&&owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Blocked,
                    "an ordered infected hit revokes the evasion while the native hit is pending");
        }else{
            auto end=mirror.last;end.ended=true;end.playedMs=625;end=exchange(end);
            Require(mirror.End(f.scope,end,pair),"accept owner end for this exact signed back dodge");tick();
            Require(owner::Mode(f.actor,GetTickCount64())!=owner::RootMode::ContextualDodge,
                    "the same local animation cannot keep moving the partner after its signed handback");
        }
    });
}
inline void Run(){
    for(bool guest:{false,true})for(bool witnessed:{false,true})OneRole(guest,witnessed);
    std::puts("PASS r118 owner dodge world position through enemy pressure and signed handback on both observers");
}
}
