#pragma once
#include "victim_roots.hpp"
#include "enemy_evaluation.hpp"

namespace r84_grab_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;
constexpr Id BackEnter=0x4bbc569803db42f7ULL, Hold=0x5338de5a78a316a6ULL;

inline void ExerciseFor(r21_enemy_evaluation_fixture::State& bodies,Id spawner){
    const auto npc=standalone::guest_combat::Identify(bodies.npc.address);
    const auto partner=standalone::guest_combat::Identify(bodies.partner.address);
    const auto physical=standalone::guest_combat::Identify(bodies.host.address);
    const vr::Pair pair{{5,1,2,spawner,npc.id,0},73,npc,partner,bodies.npc.address,bodies.partner.address};
    for(const bool ownerHost:{false,true}){
        const auto owner=r42_root_tests::Link(ownerHost,1000),receiver=r42_root_tests::Link(!ownerHost,1000);
        ml::Messages outgoing(true),incoming(true);
        vr::HostRoot mirror{};
        vr::History history{};
        auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
        auto verify=[&](auto bytes,auto digest){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
        std::vector<std::uint8_t> packet;
        auto collect=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
        alignas(16) std::array<std::array<std::byte,0xd50>,3> instances{};
        unsigned calls{};
        for(auto name:{BackEnter,Hold,Id{0x77d513f986eac2b4ULL}}){
            auto move=ml::ActionOf(r42_root_tests::View(ownerHost),owner,name,true,false);
            move.spawner=pair.enemy.spawner;move.hostId=receiver.host?npc.id:pair.peer;move.guestId=receiver.host?pair.peer:npc.id;
            for(unsigned i=0;i<5;++i){
                auto invalid=move;
                if(i==0)invalid.partnerTarget=true;
                if(i==1)invalid.npcAttacks=false;
                if(i==2)invalid.alignment=7;
                if(i==3)invalid.phase={vr::StandingTell,vr::StandingTell,1};
                if(i==4)invalid.witnessedPair=true;
                Check(!outgoing.Publish(3,1000,invalid),"only the observed victim can publish a connected grab");
            }
            Check(ml::CanCopyStandingGrab(ml::Playback::PartnerDefender,true,name)&&
                  !ml::CanCopyStandingGrab(ml::Playback::PartnerDefender,false,name)&&
                  !ml::CanCopyStandingGrab(ml::Playback::LocalDefender,true,name),"a signed grab belongs only to the observer's partner");
            const auto episode=outgoing.Publish(3,1000,move);
            Check(episode!=0,"a native victim stage publishes with its own identity");
            packet.clear();outgoing.Send(owner,3,1000,sign,collect);
            Check(ml::Messages::RootMarker(packet),"the real victim stream carries the contact");
            incoming.Receive(packet,receiver,6,1000,verify);incoming.Receive(packet,receiver,6,1000,verify);
            vr::Move decoded{},extra{};
            Check(incoming.Take(6,1000,decoded)&&decoded.name==name&&decoded.episode==episode&&decoded.hostId==move.hostId&&
                  decoded.guestId==move.guestId&&!incoming.Take(6,1000,extra),"two deliveries expose exactly one matching registered enemy");
            packet.clear();incoming.Send(receiver,6,1000,sign,collect);outgoing.Receive(packet,owner,3,1000,verify);
            const auto before=calls;
            auto start=[&]{
                vr::Replay replay{};replay.link=receiver;replay.move=decoded;replay.pair=pair;
                vr::OpeningAction selected{};selected.definition=reinterpret_cast<std::uintptr_t>(&decoded.name);
                selected.actors[0]=npc.handle;selected.actors[1]=partner.handle;replay.preparedOpening=&selected;
                vr::SubmitSelected(replay,&selected,[]{return true;},[&](void* args){
                    const auto actual=vr::ReadDescriptor(args);
                    Check(actual.a==bodies.npc.address&&actual.b==bodies.partner.address&&actual.name==name,
                          "the engine receives the runner and the other player's body");
                    return reinterpret_cast<std::uintptr_t>(instances.at(calls++).data());
                });
                return vr::Submission{replay.result,false};
            };
            const auto apply=[&]{mirror.Apply(6,decoded,pair,start,[]()->std::optional<vr::Action>{return {};},
                [](const vr::Action&){return vr::EndResult::Unrelated;},{},1000);};
            apply();++decoded.serial;apply();
            Check(calls==before+1&&mirror.action.instance&&mirror.action.name==name,"one native start per connected stage including retries");
            const auto attachedAction=mirror.action;
            for(unsigned scenario=0;scenario<6;++scenario){
                auto actors=pair;vr::Action evidence{};
                if(scenario==4)++actors.enemy.spawner;
                if(scenario==5)actors.defenderBody=actors.attackerBody;
                auto read=[&](const auto& actor,auto body,vr::Action& observed){
                    observed=attachedAction;
                    if(actor==npc)return body==bodies.npc.address;
                    if(actor!=partner||body!=bodies.partner.address)return false;
                    if(scenario==1)++observed.instance;
                    if(scenario==2)observed.name=vr::StandingTell;
                    return scenario!=3;
                };
                Check(vr::AttachedStandingGrab(actors,name,evidence,read)==(scenario==0),"only the shared live action on both exact bodies proves attachment");
            }
            vr::OpeningAction wrong{};wrong.definition=reinterpret_cast<std::uintptr_t>(&decoded.name);
            wrong.actors[0]=npc.handle;wrong.actors[1]=physical.handle;
            vr::Replay blocked{};blocked.link=receiver;blocked.move=decoded;blocked.pair=pair;blocked.preparedOpening=&wrong;
            Check(!vr::SubmitSelected(blocked,&wrong,[]{return true;},[](void*){return std::uintptr_t{1};})&&!blocked.entered,
                  "a template that grabs the observer's physical body cannot start");
            history.Note(decoded,"checked-both-bodies",receiver);
        }
        auto windup=r42_root_tests::Move(true,vr::StandingTell);
        for(unsigned i=0;i<80;++i)history.Note(windup,"offer",owner);
        Check(history.Json().find("checked-both-bodies")==std::string::npos&&
              history.Json(true).find("checked-both-bodies")!=std::string::npos&&history.Json(true).find("offer")==std::string::npos,
              "the grab evidence survives ordinary offer traffic");
    }
}
inline void Exercise(r21_enemy_evaluation_fixture::State& bodies){
    ExerciseFor(bodies,standalone::enemy_segments::RunnerSpawner);
    std::cout<<"PASS r84 standing runner grabs on both receivers, victim proof, native participants, duplicate and observer controls\n";
}
inline void Units(){r21_enemy_evaluation_fixture::NativeBoundary(&Exercise);}
}
