#pragma once
#include "../src/player_dodge_native.hpp"
#include "defender_snapshot.hpp"

namespace r81_infected_defender {
namespace vr=standalone::victim_roots;
namespace pd=standalone::player_dodge;
namespace rows=standalone::player_melee_participants;
namespace fix=standalone::r25_defender_snapshot;
namespace mem=native_join::native;
using r21_enemy_evaluation_fixture::Store;
template<class F> void __fastcall Enter(void* raw){(*static_cast<F*>(raw))();}

inline void Exercise(r21_enemy_evaluation_fixture::State& actors,r25_defender_snapshot_fixture::Case& f){
    enum class Scenario {Empty,Ready,Swapped,ForeignOwner,WrongSource,LostEnemy,LostAuthority,UnrelatedScript,FinalEmpty,FindDeclined};
    constexpr std::array<std::uint64_t,4> moves{0x47e83685417cb440,0x0677e62a24430d69,0x4f0fbf524eb5cc69,0x2c2148bb41be6b7e};
    const auto partner=standalone::guest_combat::Identify(actors.partner.address);
    const auto npc=standalone::guest_combat::Identify(actors.npc.address);
    const auto physical=standalone::guest_combat::Identify(actors.host.address);
    const vr::Pair pair{{},73,npc,partner,actors.npc.address,actors.partner.address};
    Check(vr::expected.Prepare(),"infected script scope available");
    for(auto move:moves)for(auto kind:{Scenario::Empty,Scenario::Ready,Scenario::Swapped,Scenario::ForeignOwner,Scenario::WrongSource,
                                       Scenario::LostEnemy,Scenario::LostAuthority,Scenario::UnrelatedScript,Scenario::FinalEmpty,Scenario::FindDeclined}){
        alignas(16) std::array<std::byte,0x4b60> stack{};
        vr::OpeningAction descriptor{};
        alignas(16) std::array<std::byte,0xd50> action{};
        const auto params=f.Ptr(stack.data())+0x40,list=params+0x40,desc=f.Ptr(&descriptor);
        Store(desc+0x3c0,vr::Lineage{});
        const auto a=list+(kind==Scenario::Swapped?fix::RowStride:0),b=list+(kind==Scenario::Swapped?0:fix::RowStride);
        const auto source=f.Src();
        Store(f.Ptr(f.manager.data()),f.Ptr(f.managerTable.data()));f.poseError=false;
        Store(actors.partner.address+0x100,f.partnerLocator);
        Store(list+0x49c0,2u);Store(a+fix::RowBytes,std::uint8_t{1});Store(b+fix::RowBytes,std::uint8_t{2});
        Store(a+fix::HandleOffset,npc.handle);Store(b+fix::HandleOffset,partner.handle);Store(params+0x4a40,move);Store(params+0x4a58,2u);
        Store(source+fix::HandleOffset,kind==Scenario::ForeignOwner?physical.handle:mem::Handle{});
        constexpr std::uint32_t padding=0x8a564308;Store(b+0x14c,padding);
        std::array<std::uint64_t,8> arguments{npc.id,partner.id,move},unrelated{};
        standalone::melee_arguments::Cursor cursor{kind==Scenario::UnrelatedScript?unrelated.data():arguments.data(),8,8};
        Store(params-0x38,cursor);
        vr::Replay request{};request.pair=pair;request.move.name=move;request.searchArgs=arguments.data();
        request.move.episode=17;request.move.npcAttacks=true;
        standalone::swing_search::Sample searchSample{};request.searchSample=&searchSample;
        alignas(16) std::array<std::byte,0x50> searchLocator{};
        const nr_enemy::Pose searchPose{{2,3,4},{0,0,0,1}};
        Store(f.Ptr(searchLocator.data())+0x2c,1.f);
        Store(f.Ptr(searchLocator.data())+0x30,searchPose.position);
        Store(f.Ptr(searchLocator.data())+0x40,searchPose.rotation);
        arguments[3]=f.Ptr(searchLocator.data());
        Store(a+fix::LocatorOffset,searchLocator);Store(b+fix::LocatorOffset,searchLocator);
        unsigned searches{},commits{},preparations{};bool bound=true;
        const auto selection=[&]{
            mem::Handle attack{},defend{};
            Check(mem::Read(a+fix::HandleOffset,attack)&&mem::Read(b+fix::HandleOffset,defend),"read both prepared rows");
            Store(desc,f.Ptr(&move));Store(desc+8,attack);Store(desc+24,defend);
            return vr::ReadDescriptor(&descriptor);
        };
        const auto prepare=[&](void* target,std::uint32_t mode){
            Check(f.Ptr(target)==list&&mode==2&&request.copied.row==b,"observe the enemy's partner defender row");
            ++preparations;
            if(kind!=Scenario::Ready&&kind!=Scenario::FinalEmpty&&kind!=Scenario::FindDeclined){
                mem::Handle h{};Check(mem::Read(source+fix::HandleOffset,h),"source owner available");
                Store(b+fix::HandleOffset,h.slot);
                Store(b+fix::HandleOffset+sizeof(h.slot),h.generation);
                pd::Copied(a,source);Check(!request.copied.source,"unrelated attacker copy ignored");
                pd::Copied(b,kind==Scenario::WrongSource?a:source);
                vr::Replay baseline{};baseline.pair=pair;baseline.move.name=move;
                const auto old=vr::CommitSelected(baseline,selection(),[]{return true;},[&]{++commits;return f.Ptr(action.data());});
                Check(!old&&!commits&&std::string_view(baseline.refusal)=="different participants selected","r80 rejected the observed descriptor shape");
            }
            if(kind==Scenario::LostEnemy)Store(a+fix::HandleOffset,physical.handle);
            if(kind==Scenario::LostAuthority)bound=false;
            Store(a+0x1266,std::uint8_t{1});Store(b+0x1266,std::uint8_t{1});
        };
        const auto find=[&](void*,void* output)->std::uint8_t{
            ++searches;
            Check(output==&descriptor&&!request.preparedOpening,"the stock selector owns its output until it returns");
            if(kind==Scenario::FindDeclined)return 0;
            selection();
            if(kind==Scenario::FinalEmpty)descriptor.actors[1]={};
            return 1;
        };
        std::optional<std::uint8_t> found;
        auto run=[&]{
            found=pd::FindForInfected(request,reinterpret_cast<void*>(params),&descriptor,[&]{return bound;},prepare,find);
            if(!found||!*found){Check(!request.preparedOpening,"a failed or unrelated selection supplies no opening");return;}
            Check(request.preparedOpening==&descriptor,"the completed stock search identified its local output");
            if(kind==Scenario::FinalEmpty){
                vr::Replay old{};old.move=request.move;old.pair=pair;
                Check(!vr::CommitSelected(old,vr::ReadDescriptor(&descriptor),[&]{return bound;},[&]{++commits;return f.Ptr(action.data());})&&
                      !old.entered&&!commits,"r81 discarded the correct opening after its final output lost the defender");
            }
            const auto original=[&](void* chosen){
                ++commits;const auto observed=vr::ReadDescriptor(chosen);
                Check(observed.a==actors.npc.address&&observed.b==actors.partner.address&&observed.b!=actors.host.address&&observed.name==move,
                      "the selected game action received the exact enemy, partner and move");
                return f.Ptr(action.data());
            };
            Check(vr::SubmitSelected(request,&descriptor,[&]{return bound;},original)!=0,"the final action started once");
            Check(!vr::SubmitSelected(request,&descriptor,[&]{return bound;},original),"a duplicate final action was not committed");
        };
        vr::expected.Within(&request,&Enter<decltype(run)>,&run);
        const bool changed=kind==Scenario::Empty||kind==Scenario::Swapped,accepted=changed||kind==Scenario::Ready||kind==Scenario::FinalEmpty;
        Check(searchSample.selected==(searches?std::optional<bool>(accepted):std::nullopt),
              "a stock refusal stays distinct from an unentered swing selector");
        if(kind==Scenario::Ready||kind==Scenario::FindDeclined)
            Check(searchSample.argument==searchPose&&searchSample.attackerRow==searchPose&&searchSample.defenderRow==searchPose,
                  "the script input and both prepared world locators survive accepted and refused searches");
        if(kind==Scenario::UnrelatedScript){
            Check(!found&&!preparations&&!searches&&!commits&&request.searchArgs==arguments.data(),"nested script retains its own normal path");continue;
        }
        Check(found&&bool(*found)==accepted&&preparations==1&&searches==unsigned(accepted||kind==Scenario::FindDeclined)&&commits==unsigned(accepted)&&
              request.repairedDefender==changed&&!request.searchArgs,"qualified search and exactly-once action result");
        Check(bool(request.reboundRole)==(kind==Scenario::FinalEmpty),"tell the search-row repair apart from the final action repair");
        if(changed){
            fix::Locator locator{};std::uint32_t reserved{};
            Check(rows::Owned(b,partner,actors.partner.address)&&rows::Empty(source)&&
                  mem::Read(b+fix::LocatorOffset,locator)&&locator==f.partnerLocator&&mem::Read(b+0x14c,reserved)&&reserved==padding,
                  "restored partner position and handle only in the private receiving row");
        }else if(!accepted&&kind!=Scenario::FindDeclined)Check(request.refusal&&request.refusal[0],"refusal includes the observed preparation stage");
    }
    std::puts("PASS r288 infected swing search arguments, both prepared roles, stock refusal and absent selection");
    std::cout<<"PASS r81 four Jackson infected moves, observed defender preparation, local role, duplicate and ownership controls\n";
}
}
