#pragma once
#include "../src/peer_death_native.hpp"
#include "peer_death_damage.hpp"
#include <tuple>

namespace r44_death_tests {
using Id=std::uint64_t;
using State=ej::MeleeAtDeath;
using Reading=ej::DeathReading;
constexpr Id mirrorMove=0xb95b3c9ad7f94698ULL;
constexpr std::array<Id,3> hostIds{58933,31338,31386},guestIds{58235,27002,27976};
constexpr Id spawner=801,hostBoot=44001,guestBoot=44002;

inline void Units(){
    namespace mq=standalone::melee_query;
    const mq::Reading empty{0,0,0,true}, local{8,17,23,true}, partner{mirrorMove,23,25,true};
    Check(mq::DeathRelation(partner,empty,23,17,25)==State::ReplicaPair&&
          mq::DeathRelation({mirrorMove,25,23,true},empty,23,17,25)==State::ReplicaPair,"replica in either role");
    Check(mq::DeathRelation(partner,local,23,17,25)==State::LocalPair&&mq::DeathRelation(local,empty,23,17,25)==State::LocalPair,"physical pair on either participant takes precedence");
    Check(mq::DeathRelation(partner,{},23,17,25)==State::Unavailable&&mq::DeathRelation({8,25,45,true},empty,23,17,25)==State::Free,"incomplete query and unrelated attacker");
    const Reading mirror{State::ReplicaPair,{21,22,800,mirrorMove,3,5}};
    const Reading clear{State::Free,{21,0,0,0,3,0}}, held{State::LocalPair};
    auto exercise=[&](Reading second,Reading after,bool allowCancel,bool allowCommit,ej::DeathAction previous={}){
        unsigned reads{},cancels{},kills{};
        const auto result=ej::SettlePeerDeath(previous,[&]{return ++reads==1?mirror:reads==2?second:after;},
            [&](const auto& stamp){Check(stamp==mirror.action,"exact action passed to cancel");++cancels;return allowCancel;},
            [&]{++kills;return true;},[&](bool reserve){return !reserve||allowCommit;});
        return std::tuple{result,cancels,kills};
    };
    auto replaced=mirror;++replaced.action.instance;
    auto otherGeneration=clear;++otherGeneration.action.generation;
    Check(std::get<1>(exercise(replaced,clear,true,true))==0,"same-named replacement survives");
    Check(std::get<0>(exercise(mirror,held,true,true)).held&&!std::get<2>(exercise(mirror,held,true,true)),"physical move started during cancellation survives");
    Check(!std::get<2>(exercise(mirror,otherGeneration,true,true))&&!std::get<2>(exercise(mirror,replaced,true,true)),"new enemy and newer action survive this attempt");
    Check(!std::get<2>(exercise(mirror,clear,false,true))&&!std::get<1>(exercise(mirror,clear,true,false)),"refused cancellation and stale roster do not kill");
    const Reading holding{State::HoldingGuest,{21,22,800,mirrorMove,3,5,11}};
    const auto hostKill=[&](Reading after){
        unsigned reads{},aborts{},stock{};
        auto result=ej::SettlePeerDeath({},[&]{return ++reads<3?holding:after;},
            [&](const auto&){++aborts;return true;},[&]{++stock;return true;},[](bool){return true;});
        Check(!aborts,"the guest gives stock death the intact grab");
        return result.issued&&stock==1;
    };
    Check(hostKill(holding)&&hostKill(clear),"confirmed host death can break the guest's verified grab through stock");
    auto replacement=holding;++replacement.action.actionGeneration;
    Check(!hostKill(replacement)&&!hostKill(held),"a replacement action or reversed physical role stays protected");
    unsigned hostAborts{};
    const auto hostRelease=[&](bool killed,const Reading& next){
        unsigned samples{};
        return ej::ReleaseKilledGrab([&]{return (++samples==1?holding:next).action;},
            [&](const auto&){return killed;},[&](const auto&){++hostAborts;return true;});
    };
    Check(!hostRelease(false,holding)&&!hostRelease(true,replacement)&&!hostRelease(true,clear)&&
          hostRelease(true,holding)&&hostAborts==1,"host releases only its surviving copy of the killed attacker's grab");
    const auto [prior,cancels,kills]=exercise(mirror,mirror,true,true,mirror.action);
    Check(prior.issued&&!prior.released.instance&&!cancels&&kills==1,"retry of same pending cancellation uses only the stock death");
    std::cout<<"PASS r44 confirmed enemy death and exact melee ownership\n";
}
// r477 human encounter, PC1 process 74148. Native component addresses below
// are fixture storage. The draw trace recorded actor relocation and the entry.
inline void HumanGrabArchive(){
    namespace lc=standalone::lethal_contacts;
    namespace hits=standalone::hits;
    constexpr Id beforeBody=624110998272ULL,afterBody=624110997888ULL;
    constexpr Id serial=2,received=977795593,heldAt=977795906,movedAt=977796125;
    const lc::Key original{{2059879308387525235ULL,305465329840065289ULL,1,1},
        {7087901909546432494ULL,1,7446977580544733368ULL,7446977580544733368ULL},
        {1,66100,624091597344ULL,0x12000}};
    const Reading holding{State::HoldingGuest,{beforeBody,624101478400ULL,624113318528ULL,13552840758097612459ULL,66100,10833,73440}};
    const ej::DeathAction hostGrab{74355336448ULL,74348260864ULL,74357766528ULL,holding.action.move,84343,17517,98984};
    auto hostCopy=hostGrab;
    const auto releaseHost=[&]{return ej::ReleaseKilledGrab([&]{return hostCopy;},
        [&](const auto& grab){return grab==hostGrab;},[&](const auto&){hostCopy={};return true;});};
    Check(releaseHost()&&!releaseHost(),"episode 20 releases the same dead host copy once");
    constexpr unsigned slot=110;
    for(const bool moved:{false,true}){
        auto key=original;
        auto& contact=lc::slots[slot];
        contact={};
        contact.key=original;
        contact.hit.cause=hits::BlowCause::Gun;
        contact.serial=serial;
        contact.verifiedBody=beforeBody;
        hits::Blow blow{};
        Check(lc::Ready(slot,key,serial,received,blow),"PC1 has the unissued numbered host gun contact");
        unsigned dispatches{},aborts{};
        float hp=100;
        const auto forbiddenAbort=[&](const auto&){++aborts;return false;};
        const auto reserve=[](bool){return true;};
        const auto stock=[&]{
            if(!lc::Ready(slot,key,serial,moved?movedAt:heldAt,blow)||
               blow.cause!=hits::BlowCause::Gun||!lc::Claim(slot,key))return false;
            ++dispatches;hp=0;return true;
        };
        const auto old=ej::SettlePeerDeath({},[]{return Reading{State::LocalPair};},forbiddenAbort,stock,reserve);
        Check(old.held&&dispatches==0&&hp==100,"r477 physical-pair hold precedes the stock gun dispatcher");
        if(moved){
            key.victim.component+=0x100;
            Check(!lc::Ready(slot,key,serial,movedAt,blow),"old binding cannot spend the shot at a relocated body");
            Check(lc::CheckDeathBinding(slot,key,afterBody)==lc::BindingStatus::Moved,"same verified life retains shot 2");
        }
        const Reading now=moved?Reading{State::Free,{afterBody,0,0,0,66100,0}}:holding;
        const auto result=ej::SettlePeerDeath({},[&]{return now;},forbiddenAbort,stock,reserve);
        Check(result.issued&&hp==0&&dispatches==1&&!aborts&&!lc::Claim(slot,key),
              "stock issues exactly once on the held attacker or its verified relocated body");
        contact={};
    }
    std::cout<<"PASS r482 r477 human headshot 2, physical pair and relocated life, one stock death each\n";
}
struct Scene : host_hit_fixture::Roster {
    bool guest{};
    r60_death_tests::Fixture* fixture{};
    std::array<bool,3> dead{};
    std::array<unsigned,3> held{},cancels{},calls{};
    unsigned Index(Id id)const{
        const auto& list=guest?guestIds:hostIds;
        auto it=std::find(list.begin(),list.end(),id);
        Check(it!=list.end(),"only the signed local spawn was addressed");
        return static_cast<unsigned>(it-list.begin());
    }
    void LocalDeath(unsigned i){
        if(fixture&&fixture->base)fixture->enemies[i].HP(0);
        dead[i]=true;
    }
    ej::EnemyReading ReadEnemy(Id id)const{
        const auto i=Index(id);
        const auto nativeDead=fixture&&fixture->base?fixture->enemies[i].Dead():dead[i];
        return nativeDead?ej::EnemyReading{false,true}:reading;
    }
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction& previous,Gate gate){
        const auto i=Index(id);Check(peer==(guest?hostIds:guestIds)[i],"peer identity at death");
        const bool local=guest?i==1:i==2;
        const ej::DeathAction mirror{id,222,id+10,mirrorMove,6,3};
        const bool useRetail=fixture&&fixture->base;
        auto read=[&]()->Reading{
            if(useRetail){
                const auto t=fixture->enemies[i].Target();
                if(!t.Same()||!gate(false,t.actor.handle.generation))return {};
                Check(!gate(false,t.actor.handle.generation+1),"a different native serial cannot take this signed death");
            }
            if(local&&held[i]<2)return {State::LocalPair};
            if(guest&&i==0&&!cancels[i])return {State::ReplicaPair,mirror};
            return {State::Free,{id,0,0,0,6,0}};
        };
        ej::PeerDeathDamage damage{};
        auto out=ej::SettlePeerDeath(previous,read,[&](const auto& action){Check(action==mirror,"Jackson action instance");++cancels[i];return true;},
            [&]{
                Check(!dead[i],"each stock kill occurs once");
                if(useRetail){
                    auto& e=fixture->enemies[i];const auto t=e.Target();
                    if(!e.Apply(t,[&]{return gate(false,t.actor.handle.generation);},damage))return false;
                    dead[i]=e.Dead();
                }else dead[i]=true;
                ++calls[i];return true;
            },gate);
        out.damage=damage;
        if(out.held){
            ++held[i];
            // The Jackson guest's local game can finish the enemy before any queued native death.
            if(guest&&i==1&&held[i]==2)LocalDeath(i);
        }
        return out;
    }
};
inline void Endpoint(bool guest,unsigned port,std::string_view waveCase={},bool measureDamage=false){
    const bool observe=!waveCase.empty();
    const bool proofOnly=waveCase=="guest-proof";
    Check(!observe||waveCase=="both"||waveCase=="guest-only"||waveCase=="event-id"||proofOnly,"known Assault fixture");
    r55_wave_tests::Hud hud({{hostBoot,guestBoot,8,1},encounter_start::Sid("t2r-jackson-assault"),!guest});
    unsigned previousAlive=3;
    std::array<bool,3> reportedDead{};
    if(observe){hud.Boundary(standalone::assault_waves::Start);hud.Counts(true,1,3);hud.Counts(false,3,3,true);}
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"r44 Windows sockets");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto address=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto book=std::make_unique<ej::EnemyBook>();Scene scene;scene.guest=guest;
    ej::Digest key{};key[0]=44;ej::Signer signer(key);
    book->Configure(guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
    book->HostAuthority(true);book->Link(8,true);book->EnterStandaloneEncounter();
    const Id self=guest?guestBoot:hostBoot,other=guest?hostBoot:guestBoot;
    const auto& ids=guest?guestIds:hostIds;
    r60_death_tests::Fixture damageFixture(ids,measureDamage);
    if(measureDamage)scene.fixture=&damageFixture;
    for(Id id:ids)book->Spawned(spawner,77,id,GetTickCount64());
    if(proofOnly&&!guest){
        // This simulated native scene uses generation 6 for every host body.
        for(Id id:ids)book->ObserveHostGeneration(book->Local(id),6,GetTickCount64());
    }
    Id pairedAt{},done{};bool dropped{};
    unsigned withheldLastRunner{};
    const auto start=GetTickCount64();
    while(GetTickCount64()-start<8500){
        scene.now=GetTickCount64();
        std::array<std::uint8_t,ej::EnemyWireBytes> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes)){
            ej::EnemyPage page;
            Check(static_cast<unsigned>(n)==bytes.size()&&address.Same(from)&&signer.Authentic(bytes)&&
                ej::DecodeEnemies(std::span(bytes).first(ej::EnemyPayloadBytes),page)&&page.sender==other&&page.receiver==self,"signed peer roster");
            book->Receive(page,scene.now);
        }
        book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
        if(!pairedAt&&book->TrialView(spawner,2).peerAlive)pairedAt=scene.now;
        if(pairedAt&&scene.now>=pairedAt+800){
            if(guest){
                if(!proofOnly||(previousAlive==1&&scene.dead[0]&&scene.dead[1]))scene.LocalDeath(2);
            }else{
                scene.LocalDeath(0);
                if(!proofOnly||previousAlive<3)scene.LocalDeath(1);
            }
        }
        if(observe){
            const auto alive=static_cast<unsigned>(std::count(scene.dead.begin(),scene.dead.end(),false));
            if(alive!=previousAlive){
                if(waveCase=="event-id"||proofOnly){
                    for(unsigned i=0;i<scene.dead.size();++i)if(scene.dead[i]&&!reportedDead[i]){
                        r64_assault_tests::ScriptEvent active(ids[i],ids[i]);
                        if(guest)active.Held(9);
                        hud.Counts(false,static_cast<int>(alive),-1,false,active.Address());
                    }
                    reportedDead=scene.dead;
                }else hud.Counts(false,static_cast<int>(alive),-1);
                previousAlive=alive;
                if(!alive&&(guest||waveCase!="guest-only")){
                    hud.Boundary(standalone::assault_waves::End);
                    if(!proofOnly)hud.Boundary(standalone::assault_waves::End);
                    hud.Boundary(standalone::assault_waves::Start);hud.Counts(true,2,3);hud.Counts(false,4,4,true);
                }
            }
        }
        const auto send=[&](const ej::EnemyPage& page){
            const bool terminal=std::any_of(page.entries.begin(),page.entries.begin()+page.count,[](const auto& e){return e.flags==ej::EnemyDead;});
            if(terminal&&!dropped){dropped=true;return;}
            const auto wire=signer.SignEnemies(page);
            Check(udp.Send(address,wire)&&udp.Send(address,wire),"duplicate signed death delivery");
        };
        ej::EnemyPage normal,proof;
        if(book->Build(scene.now,true,self,other,normal,&proof)){
            if(proofOnly&&guest){
                auto end=normal.entries.begin()+normal.count;
                auto keep=std::remove_if(normal.entries.begin(),end,[&](const auto& e){
                    return e.id==guestIds.back()&&e.flags==ej::EnemyDead;
                });
                withheldLastRunner+=static_cast<unsigned>(end-keep);
                std::fill(keep,end,ej::EnemyEntry{});
                normal.count=static_cast<std::uint8_t>(keep-normal.entries.begin());
            }
            send(normal);
            if(proof.count)send(proof);
        }
        bool bothDead=true;
        for(unsigned i=0;i<ids.size();++i){const auto v=book->TrialView(spawner,static_cast<std::uint16_t>(i));bothDead&=v.killed&&v.peerKilled;}
        if(bothDead){
            if(!done)done=scene.now;
            if(scene.now>=done+500){
                Check(dropped&&scene.cancels[0]==unsigned(guest)&&scene.calls[0]==unsigned(guest)&&
                      !scene.cancels[1]&&!scene.calls[1]&&scene.held[1]==(guest?2u:0u)&&
                      !scene.cancels[2]&&scene.calls[2]==unsigned(!guest)&&scene.held[2]==(guest?0u:2u),"opposite local moves and the replica release have distinct outcomes");
                if(proofOnly&&guest)Check(withheldLastRunner>0,"all guest ordinary dead entries for the last runner were withheld");
                book->Link(0,false);
                if(measureDamage){
                    if(damageFixture.base)for(unsigned i=0;i<ids.size();++i)Check(damageFixture.enemies[i].calls==scene.calls[i],"native health calls equal only independently issued peer deaths");
                    std::cout<<"{\"retail\":"<<(damageFixture.base?"true":"false")<<",\"enemies\":"<<book->Json()<<"}\n";
                }else if(observe)std::cout<<"{\"assaultWaves\":"<<hud.Json()<<",\"enemies\":"<<book->Json()<<"}\n";
                else std::cout<<book->Json()<<"\n";
                return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("r44 qualified peer deaths did not converge: "+book->Json());
}
}
