#pragma once
#include "src/player_dodge_native.hpp"
#include "tests_r25_defender_snapshot.hpp"

namespace r82_infected_opening {
namespace vr=standalone::victim_roots;
using r21_enemy_evaluation_fixture::Store;

inline void OpeningMessages(const vr::Pair& pair,const standalone::guest_combat::Actor& physical){
    enum class Sequence {Recover,Expired,ClockReversed,Ended,NativeDeclines};
    for(bool receiverHost:{false,true})for(auto sequence:{Sequence::Recover,Sequence::Expired,Sequence::ClockReversed,
            Sequence::Ended,Sequence::NativeDeclines}){
        vr::HostRoot mirror{};
        vr::Move move{};move.name=vr::StandingTell;move.episode=22;move.serial=22;move.npcAttacks=true;
        move.spawner=pair.enemy.spawner;move.ordinal=pair.enemy.occurrence;
        move.hostId=receiverHost?pair.attacker.id:pair.peer;move.guestId=receiverHost?pair.peer:pair.attacker.id;
        alignas(16) std::array<std::byte,0xd50> action{};
        unsigned attempts{},calls{};
        const auto deliver=[&](std::uint64_t now,const vr::Move& message,const vr::Pair& observed,bool occupied){
            return mirror.Apply(3,message,observed,[&]{
                ++attempts;vr::OpeningAction source{};
                source.definition=reinterpret_cast<std::uintptr_t>(&message.name);
                source.actors[0]=pair.attacker.handle;
                if(occupied)source.actors[1]=physical.handle;
                Store(reinterpret_cast<std::uintptr_t>(&source)+0x3c0,vr::Lineage{});
                vr::Replay request{};request.link.host=receiverHost;request.move=message;
                request.preparedOpening=&source;request.pair=observed;
                vr::SubmitSelected(request,&source,[]{return true;},[&](void* selected){
                    ++calls;const auto actual=vr::ReadDescriptor(selected);
                    Check(actual.name==message.name&&actual.a==pair.attackerBody&&actual.b==pair.defenderBody,
                          "a retry must reach the game with the original enemy and defender");
                    return sequence==Sequence::NativeDeclines?std::uintptr_t{}:reinterpret_cast<std::uintptr_t>(action.data());
                });
                const bool waiting=request.selectedOtherParticipants&&!request.entered;
                return vr::Submission{request.result,waiting,0,waiting};
            },[]()->std::optional<vr::Action>{return {};},[](const vr::Action&){return vr::EndResult::Unrelated;},{},now);
        };
        deliver(1000,move,pair,true);
        Check(mirror.retryable&&mirror.waitingForOpeningActors&&!calls&&attempts==1,"a physical defender keeps its independent move");
        deliver(1010,move,pair,false);
        auto changedPair=pair;changedPair.defender=physical;
        ++move.serial;deliver(1020,move,changedPair,false);
        auto old=move;--old.episode;deliver(1030,old,pair,false);
        Check(!calls&&attempts==1,"duplicates, stale episodes and a changed pair cannot open an attack");
        if(sequence==Sequence::Ended){
            auto end=move;end.ended=true;deliver(1040,end,pair,false);++move.serial;
            deliver(1050,move,pair,false);
            Check(mirror.closed&&attempts==1&&!calls,"the owner's end discards a pending opening");continue;
        }
        const bool expired=sequence==Sequence::Expired||sequence==Sequence::ClockReversed;
        const auto observed=deliver(sequence==Sequence::Expired?1501:sequence==Sequence::ClockReversed?999:1500,move,pair,false);
        Check((observed==vr::EndResult::OpeningExpired)==expired,"the deadline applies to the same unfinished opening");
        Check(!mirror.waitingForOpeningActors&&!mirror.retryable&&attempts==(expired?1u:2u)&&calls==unsigned(!expired)&&
              bool(mirror.action.instance)==(sequence==Sequence::Recover),"exactly one native decision when the owner refreshes in time");
        ++move.serial;deliver(1600,move,pair,false);
        Check(attempts==(expired?1u:2u)&&calls==unsigned(!expired),"a terminal result consumes later owner messages");
    }
}

inline void Exercise(r21_enemy_evaluation_fixture::State& bodies){
    const auto attacker=standalone::guest_combat::Identify(bodies.npc.address);
    const auto defender=standalone::guest_combat::Identify(bodies.partner.address);
    const auto physical=standalone::guest_combat::Identify(bodies.host.address);
    const vr::Pair pair{{1,1,1,54,attacker.id,0},73,attacker,defender,bodies.npc.address,bodies.partner.address};
    constexpr std::array<std::uint64_t,4> moves{0x47e83685417cb440,0x0677e62a24430d69,0x4f0fbf524eb5cc69,0x2c2148bb41be6b7e};
    enum class Case {Ready,MissingEnemy,MissingPartner,MissingBoth,PhysicalDefender,StaleEnemy,ExtraActor,
                     ForeignAuxiliary,PriorAction,OtherOutput,OtherMove,Followup,Offer,LostOwnership,NativeDeclines};
    for(auto move:moves)for(bool receiverHost:{false,true})for(auto sample:{Case::Ready,Case::MissingEnemy,
            Case::MissingPartner,Case::MissingBoth,Case::PhysicalDefender,Case::StaleEnemy,Case::ExtraActor,
            Case::ForeignAuxiliary,Case::PriorAction,Case::OtherOutput,Case::OtherMove,Case::Followup,Case::Offer,
            Case::LostOwnership,Case::NativeDeclines}){
        vr::OpeningAction source{},unrelated{};
        auto definition=move;
        source.definition=reinterpret_cast<std::uintptr_t>(&definition);
        source.actors[0]=attacker.handle;
        const auto address=reinterpret_cast<std::uintptr_t>(&source);
        Store(address+0x3c0,vr::Lineage{});
        Store(address+0x3f4,2.25f);
        Store(address+0xf0,attacker.handle);
        vr::Replay request{};
        request.link.host=receiverHost;request.move.name=move;request.move.episode=17;
        request.move.npcAttacks=true;request.pair=pair;request.preparedOpening=&source;
        if(sample==Case::Ready||sample==Case::MissingEnemy)source.actors[1]=defender.handle;
        if(sample==Case::MissingEnemy||sample==Case::MissingBoth)source.actors[0]={};
        if(sample==Case::PhysicalDefender)source.actors[1]=physical.handle;
        if(sample==Case::StaleEnemy)++source.actors[0].generation;
        if(sample==Case::ExtraActor)source.actors[2]=physical.handle;
        if(sample==Case::ForeignAuxiliary)Store(address+0x330,physical.handle);
        if(sample==Case::PriorAction)Store(address+0x3c0,vr::Lineage{74,2,3});
        if(sample==Case::OtherOutput)request.preparedOpening=&unrelated;
        if(sample==Case::OtherMove)definition=move==moves.front()?moves.back():moves.front();
        if(sample==Case::Followup)request.move.phase={move,move,1};
        if(sample==Case::Offer)request.move.partnerTarget=true;
        source.actors[0].reserved=0xc4080213;source.actors[1].reserved=0x7f260153;
        const auto original=source;
        auto wanted=source;wanted.actors[0]=attacker.handle;wanted.actors[1]=defender.handle;
        wanted.actors[0].reserved=source.actors[0].reserved;wanted.actors[1].reserved=source.actors[1].reserved;
        alignas(16) std::array<std::byte,0xd50> action{};
        unsigned calls{};
        const auto owns=[&]{return sample!=Case::LostOwnership;};
        const auto start=[&](void* chosen){
            ++calls;
            const auto actors=vr::ReadDescriptor(chosen);
            Check(actors.a==bodies.npc.address&&actors.b==bodies.partner.address&&actors.name==move,
                  "the original receives the signed NPC, partner and move");
            Check(std::memcmp(chosen,&wanted,sizeof(wanted))==0,"preserve every locally prepared property");
            Check((chosen==&source)==(sample==Case::Ready),"only a missing role uses the private description");
            return sample==Case::NativeDeclines?std::uintptr_t{}:reinterpret_cast<std::uintptr_t>(action.data());
        };
        const bool accepted=sample==Case::Ready||sample==Case::MissingEnemy||sample==Case::MissingPartner||sample==Case::MissingBoth;
        const auto result=vr::SubmitSelected(request,&source,owns,start);
        Check(bool(result)==accepted&&calls==unsigned(accepted||sample==Case::NativeDeclines),"qualified opening reaches the original once");
        Check(std::memcmp(&source,&original,sizeof(original))==0,"retain the game's source descriptor");
        if(request.entered){
            Check(!vr::SubmitSelected(request,&source,owns,start)&&calls==1,"never resubmit an accepted or engine-declined selection");
        }
    }
    OpeningMessages(pair,physical);
    std::cout<<"PASS r82 four infected opening moves on both receivers, native actor binding, duplicate and ownership controls\n";
}
}
