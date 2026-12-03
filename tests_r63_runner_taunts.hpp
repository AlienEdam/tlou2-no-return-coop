#pragma once
#include "tests_r42_victim_roots.hpp"

namespace r63_taunts {
namespace ml=standalone::r97_melee;
namespace vr=standalone::victim_roots;
namespace gc=standalone::guest_combat;
using ml::Id;
struct Case {std::string_view name;bool hostOwner;Id hostEnemy,guestEnemy;unsigned variant,duration;};
constexpr std::array Cases{
    Case{"jackson-c",true,58917,54767,2,812},Case{"jackson-a",true,58853,54695,0,594},
    Case{"guest-d",false,56614,64842,3,219},Case{"guest-b",false,56614,64842,1,2203}
};
inline vr::Pair Actors(const nr_enemy::View& view,NavigationActor& npc,NavigationActor& defender){
    const auto id=view.key.id,player=Id{7043};
    std::memcpy(npc.object.data()+0xc0,&id,sizeof id);
    std::memcpy(defender.object.data()+0xc0,&player,sizeof player);
    return {view.key,view.peerId,gc::Identify(npc.Address()),gc::Identify(defender.Address()),npc.Address(),defender.Address()};
}
inline void Units(){
    NavigationActor npc{2,34},other{1,12},moved{2,34},third{3,15};const auto view=r42_root_tests::View(true);
    auto recorded=Actors(view,npc,other);auto replacement=Actors(view,moved,other);
    Check(!vr::SameParticipants(recorded,replacement),"two concurrently live bodies cannot claim the same selection");
    npc.slot[1]=0;
    auto bad=replacement;bad.peer++;
    Check(!vr::SameParticipants(recorded,bad),"another peer roster cannot claim an old action");
    bad=replacement;bad.defenderBody=third.Address();
    Check(!vr::SameParticipants(recorded,bad),"a changed victim keeps the original action separate");
    bad=replacement;++bad.attacker.handle.generation;
    Check(!vr::SameParticipants(recorded,bad),"a recycled generation cannot inherit the taunt");
    const auto wrong=view.key.id+1;std::memcpy(moved.object.data()+0xc0,&wrong,sizeof wrong);
    Check(!vr::SameParticipants(recorded,replacement),"the live body must still expose the original script identity");
    std::memcpy(moved.object.data()+0xc0,&view.key.id,sizeof view.key.id);
    Check(vr::SameParticipants(recorded,replacement)&&recorded.attacker==replacement.attacker,
          "a new validated handle for the same roster identity and generation can follow a retired slot");
    const auto active=ml::Playback::PartnerDefender;
    for(auto name:ml::RunnerTaunts){
        Check(!ml::NpcStage(name)&&!ml::OrdinaryNpcAttack(name)&&!ml::VictimAttack(name)&&!ml::PairedAction(name),
              "a directed taunt cannot be classified as a strike, grab, or player attack");
        Check(ml::StartFromAttackerFrame(name,active)&&!ml::StartFromAttackerFrame(name,ml::Playback::LocalDefender),
              "only the on-screen partner is eligible for a network taunt");
        ml::Move m{};m.name=name;
        Check(ml::ValidVictimPhase(m)&&!ml::ValidPlayerDodge(m),"only the directed root channel accepts the taunt");
        std::array<Id,9> descriptor{};descriptor[0]=reinterpret_cast<std::uintptr_t>(&name);
        std::memcpy(&descriptor[1],&moved.handle,sizeof moved.handle);std::memcpy(&descriptor[3],&other.handle,sizeof other.handle);
        const auto selected=vr::ReadDescriptor(descriptor.data());
        Check(selected.name==name&&selected.a==moved.Address()&&selected.b==other.Address(),"retail descriptor requires both resolved participants");
        std::memcpy(&descriptor[5],&third.handle,sizeof third.handle);
        Check(!vr::ReadDescriptor(descriptor.data()).name,"a third participant prevents taking ownership");
    }
    auto wrongRoot=ml::Move{};wrongRoot.name=0x12345678;
    Check(!ml::ValidVictimPhase(wrongRoot),"undocumented animation names keep their native path");
    const auto name=ml::RunnerTaunts[2];unsigned reads{};
    auto target=[&](Id& id){++reads;id=77;return true;};
    Check(!ml::NpcInReach(name,{0,0,0},{5.35f,0,0})&&vr::OfferedMoveTargetsGuest(true,name,77,target)&&
          !vr::OfferedMoveTargetsGuest(true,name,88,target)&&!vr::OfferedMoveTargetsGuest(false,name,77,target)&&
          !vr::OfferedMoveTargetsGuest(true,vr::RunningSwingEntry,77,target)&&reads==2,
          "a matching native target and fresh taunt offer permit selection across the observed distance");
    unsigned aligned{},stock{};
    const auto fail=[&](auto){++aligned;return false;};
    const auto start=[&](auto){++stock;return ml::StartResult::Submitted;};
    Check(ml::CommitNpcFrame(0,true,fail,start)==ml::StartResult::Unavailable&&
          ml::CommitNpcFrame(91,false,fail,start)==ml::StartResult::Unavailable&&aligned==1&&!stock,
          "a missing engine frame or failed ordinary alignment cannot submit a move");
}
inline void Endpoint(bool guest,unsigned port,std::string_view scenario){
    const auto which=std::find_if(Cases.begin(),Cases.end(),[&](const auto& c){return c.name==scenario;});
    Check(which!=Cases.end(),"recorded runner taunt case");const auto& c=*which;
    const bool host=!guest, owner=host==c.hostOwner;const auto move=ml::RunnerTaunts[c.variant];
    auto view=r42_root_tests::View(host);view.key.id=host?c.hostEnemy:c.guestEnemy;view.peerId=host?c.guestEnemy:c.hostEnemy;
    const Id scope=host?7:14;
    NavigationActor npc{2,56},moved{2,0},defender{owner?0u:1u,12},physical{0,92};
    auto pair=Actors(view,npc,defender);
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"taunt WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto digest){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
    ml::Messages channel(true);vr::HostRoot copy;vr::History history;
    ml::Move source=ml::ActionOf(view,r42_root_tests::Link(host,1),move,true,false);
    alignas(16) std::array<std::byte,0xd30> action{};vr::Action live{};
    unsigned starts{},ends{},alreadyOver{},alignments{},relocations{};bool dropped{};
    std::array<float,4> frame{0.0f,0.0f,5.35f,1.0f};const auto original=frame;
    const auto began=GetTickCount64();Id done{};
    while(GetTickCount64()-began<6500){
        const Id now=GetTickCount64();const auto link=r42_root_tests::Link(host,now);
        if(owner&&!source.episode){
            const auto route=vr::RouteFor(host,defender.Address(),defender.Address(),physical.Address());
            Check(route==(host?vr::Route::LocalHost:vr::Route::LocalGuest),"real recipient selects the taunt");
            vr::CommitForVictim(false,[&]{return reinterpret_cast<std::uintptr_t>(action.data());},[]{},[&](auto instance){
                live=vr::AcceptedAction(instance,move);source.episode=channel.Publish(scope,now,source);
                Check(source.episode!=0,"native-selected taunt published");++starts;
                history.Note(source,host?"host-owner-started":"guest-started",link);
            });
        }
        if(owner&&!relocations&&now-began>=70){
            std::memcpy(moved.object.data(),npc.object.data(),npc.object.size());npc.slot[1]=moved.Address();
            auto observed=pair;observed.attackerBody=moved.Address();observed.attacker=gc::Identify(moved.Address());
            Check(vr::SameParticipants(pair,observed)&&pair.attacker.Matches(moved.Address())&&live.name==move,
                  "relocated owner keeps the exact active action and the original episode");++relocations;
        }
        std::array<std::uint8_t,256> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes))
            Check(peer.Same(from)&&channel.Receive(std::span(bytes).first(static_cast<unsigned>(n)),link,scope,now,verify),"signed peer taunt");
        ml::Move received{};
        while(channel.Take(scope,now,received)){
            Check(!owner&&vr::SameEnemy(received,view,host)&&received.name==move&&!received.partnerTarget,"bound owner selected the received taunt");
            if(received.ended)live={}; // in all four recordings the copy had already completed its own action
            const auto result=copy.Apply(scope,received,pair,[&]{
                vr::Replay req{};req.move=received;req.pair=pair;
                const vr::Descriptor selected{received.name,pair.attackerBody,pair.defenderBody};
                const auto invoke=[&]()->std::uintptr_t{
                    const auto keep=ml::StartFromAttackerFrame(received.name,ml::Playback::PartnerDefender);
                    const auto align=[&](auto){++alignments;frame[2]=0;return true;};
                    const auto commit=[&](auto arg){
                        Check(arg==reinterpret_cast<std::uintptr_t>(frame.data())&&frame==original,
                              "the runner starts at its own frame even five metres from the partner");
                        return ml::InvokeStockIfOwned(ml::Playback::PartnerDefender,keep,pair.attackerBody,pair.defenderBody,
                            physical.Address(),defender.Address(),[&]{++starts;return true;});
                    };
                    return ml::CommitNpcFrame(reinterpret_cast<std::uintptr_t>(frame.data()),keep,align,commit)==ml::StartResult::Submitted?
                        reinterpret_cast<std::uintptr_t>(action.data()):0;
                };
                vr::CommitSelected(req,selected,[]{return true;},invoke);vr::CommitSelected(req,selected,[]{return true;},invoke);
                Check(req.result.instance&&req.result.name==move,"local engine accepted the recorded move once");
                live=req.result;history.Note(received,host?"host-started":"guest-copy-started",link);
                return vr::Submission{live,false};
            },[&]{return live;},[](auto)->vr::EndResult{throw std::runtime_error("finished native taunt was cancelled");});
            if(received.ended){
                Check(result==vr::EndResult::AlreadyEnded,"the signed end leaves a locally finished taunt alone");
                ++alreadyOver;++ends;history.Note(received,host?"already-ended":"guest-copy-already-ended",link);
            }
        }
        if(owner&&!ends&&now-began>=c.duration&&channel.wireAcknowledged==1){
            Check(relocations==1&&pair.attackerBody==moved.Address(),"no premature end on actor relocation");
            source.ended=true;channel.Publish(scope,now,source);++ends;
            history.Note(source,host?"host-owner-ended":"guest-ended",link);
        }
        const auto send=[&](auto packet){
            if(!dropped&&c.variant==3){dropped=true;return true;}
            Check(udp.Send(peer,packet)&&udp.Send(peer,packet),"taunt and receipt delivered twice");return true;
        };
        channel.Send(link,scope,now,sign,send);
        if(ends&&(!owner||channel.wireAcknowledged==2)){
            if(!done)done=now;
            if(now-done>=220){
                Check(starts==1&&ends==1&&!alignments&&frame==original&&alreadyOver==unsigned(!owner),"taunt converged once without repositioning");
                std::cout<<"{\"hostId\":"<<c.hostEnemy<<",\"guestId\":"<<c.guestEnemy<<",\"move\":\""<<move
                         <<"\",\"hostOwner\":"<<(c.hostOwner?"true":"false")<<",\"starts\":"<<starts<<",\"ends\":"<<ends
                         <<",\"alreadyOver\":"<<alreadyOver<<",\"relocations\":"<<relocations<<",\"alignmentWrites\":"<<alignments
                         <<",\"referenceDurationMs\":"<<c.duration<<",\"history\":"<<history.Json()<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("bound runner taunt timed out");
}
}
