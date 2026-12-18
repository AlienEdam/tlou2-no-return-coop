#pragma once
#include "host_hits.hpp"
namespace engaged_buddy_tests {
using namespace contextual_dodge_motion_tests;
namespace e=standalone::engaged;
namespace g=standalone::grapple_rescue;
namespace gc=standalone::guest_combat;
using engaged_tests::Check;

// The damage envelope gives TakeHit a weapon and victim, but no rescue move
// name. Exercise that nested call while the two stock controllers own the sync.
inline bool expectedBlock{};
inline Id reactionCommit{};
inline void __fastcall Hit(void* victim,void*,void*,Id,Id){
    const std::array<Id,2> controller{0,reinterpret_cast<Id>(victim)};
    Check(e::Reaction(Address(controller),1)==expectedBlock);
    Check(e::Selection(reactionCommit)==expectedBlock);
}
inline void Run(){
    wchar_t path[MAX_PATH]{};
    Check(GetEnvironmentVariableW(L"NR_RESCUE_STOCK",path,MAX_PATH)>0);
    std::ifstream input(std::filesystem::path(path),std::ios::binary);
    std::vector<char> bytes{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    const auto pointer=[&](Id offset,size_t size){
        Check(offset&&offset<=bytes.size()&&size<=bytes.size()-offset);
        return reinterpret_cast<Id>(bytes.data()+offset);
    };
    const bool oldPractice=native_join::practiceProfile.exchange(false);
    for(unsigned seat:{0u,1u}){
        impact_release_tests::Contact c(true,seat);auto& f=c.s.f;
        const auto body=c.pair.defenderBody;const auto helper=c.pair.attacker.handle;
        const auto enemy=c.pair.defender.handle;
        const e::Target target{c.row.key.spawner,c.row.key.occurrence,c.row.peerId,c.row.key.id};
        e::state.Route(c.scope,true);
        alignas(16) std::array<std::byte,0x58> hp{};
        Put(Address(hp),mem::game+gc::HealthVtable);Put(Address(hp)+0x40,35);Put(Address(hp)+0x4c,70);
        Put(body+0x610,Address(hp));
        std::array<Id,40> flinch{};flinch[0]=standalone::r97_melee::InfectedReactionNames[0];
        std::array<Id,10> descriptor{},wound{};wound[0]=Address(flinch);
        reactionCommit=Address(wound);Put(reactionCommit+8,helper);Put(reactionCommit+24,enemy);
        gc::WeaponAttack attack{};attack.Put(8,helper);attack.Put(0x18,1u);
        attack.Put(0x20,r34_weapon_tests::Bat);attack.Put(0x40,12.f);
        const auto contact=[&](bool block){
            expectedBlock=block;standalone::hits::MeleeApplication applied{};
            Check(gc::RespondWeapon(&Hit,reinterpret_cast<void*>(body),attack,applied));
        };
        const auto suppressed=[&]{return e::counts.suppressed[0][!seat].load()+e::counts.suppressed[1][!seat].load()+e::counts.lethal.load();};
        for(unsigned i=0;i<g::Moves.size();++i){
            const auto& move=g::Moves[i];const std::array names{move.entry,move.sync,move.victim};
            for(unsigned stage=0;stage<names.size();++stage){
                const auto now=GetTickCount64();e::state.Edge(c.scope,target,bool(seat),0,1,e::Stage::Hold,now,now);
                c.Play(0,seat);f.SetAction(names[stage],{27,stage,117});
                const auto archived=pointer(grapple_rescue_tests::RetailOffsets[i][stage],sizeof(f.definition));
                std::memcpy(f.definition.data(),reinterpret_cast<const void*>(archived),sizeof(f.definition));
                Check(f.definition[0]==names[stage]&&f.definition[1]==g::Symbol("buddy-melee-struggle-saves"));
                for(unsigned role:{0u,1u}){
                    auto& track=f.definition[0x68/8+role];if(track)track=pointer(track,0x28);
                }
                descriptor[0]=Address(f.definition);
                Put(Address(descriptor)+8,stage==2?mem::Seat(1-seat):helper);
                Put(Address(descriptor)+24,stage==2?mem::Handle{}:enemy);
                const auto before=suppressed();
                Check(!e::Selection(Address(descriptor)));
                const std::array<Id,2> controller{0,body};
                Check(!gc::reactionSource.Get()&&!e::Reaction(Address(controller),1));
                if(stage==1){
                    Check(e::BuddySaveSync(body,helper,c.pair.defender));
                    contact(false);
                    if(!seat&&!i){
                        // The signed page still names the previous partner when the helper takes over.
                        const bool priorGuest=gc::activeGuest.exchange(true);
                        const bool priorHost=gc::activeHost.exchange(false);
                        auto& roster=standalone::enemies::book;
                        const auto id=c.pair.defender.id;
                        auto host=std::make_unique<ej::EnemyBook>();
                        host_hit_fixture::Roster sample;sample.reading.health=35;
                        const Id tick=GetTickCount64()-600;sample.now=tick;
                        for(auto* book:{&roster,host.get()}){
                            book->Configure(book==&roster?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
                            book->HostAuthority(true);book->Link(117,true);book->EnterStandaloneEncounter();
                            book->Spawned(c.row.key.spawner,88,id,tick);
                        }
                        sample.now+=ej::EnemyPollMs+1;
                        host->AfterStandaloneFrame(sample,ej::VmCallSite,1);
                        ej::EnemyPage page{};
                        Check(host->Build(sample.now,true,101,202,page,nullptr,true));
                        page.entries[0].partner=seat?ej::PairOwner::Guest:ej::PairOwner::Host;
                        roster.Receive(page,GetTickCount64());
                        // Bind with the same time base as the signed sample.
                        sample.now=GetTickCount64();
                        roster.AfterStandaloneFrame(sample,ej::VmCallSite,1);
                        Check(roster.HostPartner(id,GetTickCount64())==page.entries[0].partner);
                        contact(false);
                        roster.Link(0,false);gc::activeGuest=priorGuest;gc::activeHost=priorHost;
                    }
                    Check(suppressed()==before);
                    auto& clip=f.definition[0x70/8];const auto saved=std::exchange(clip,f.definition[0x68/8]);
                    contact(true);clip=saved;
                    c.s.NpcAction({});contact(true);
                    Check(suppressed()==before+4);
                }else{
                    Check(suppressed()==before);contact(true);
                    Check(suppressed()==before+2);
                }
            }
        }
        e::state.Route(0,false);
    }
    native_join::practiceProfile=oldPractice;
    std::puts("PASS eighteen archived buddy-save stages pass both seats and only the verified paired sync exempts nested melee reactions");
}
}
