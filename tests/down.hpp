#pragma once
#include "revive_transport.hpp"
#include "../src/coop_revive_damage.hpp"
#include "../src/coop_revive_environment.hpp"
#include <cstring>
#include <iostream>

namespace r259_down_tests {
namespace t=r249_revive_transport_tests;
namespace h=standalone::coop_revive_health;
namespace rv=standalone::coop_revive;
using t::Check;

struct AttackRecord {
    static constexpr std::uintptr_t image=0x100000,packet=0x1000,info=0x2000;
    std::array<unsigned char,0x130> event{};
    std::array<unsigned char,0x58> data{};
    template<class V> void Put(std::uintptr_t addr,V v){
        if(addr>=info)std::memcpy(data.data()+addr-info,&v,sizeof(v));
        else std::memcpy(event.data()+addr-packet,&v,sizeof(v));
    }
    AttackRecord(std::uintptr_t table,int kind,float amount){
        Put(packet+0x128,std::int16_t{1});Put(packet+0x34,std::uint16_t{0x18});Put(packet+0x28,info);
        Put(info,image+table);Put(info+0x18,kind);Put(info+0x40,amount);
    }
    h::Exposure Read()const{
        return h::ReadExposure(image,packet,[&](std::uintptr_t addr,auto& value){
            if(addr>=info&&addr+sizeof(value)<=info+data.size())std::memcpy(&value,data.data()+addr-info,sizeof(value));
            else if(addr>=packet&&addr+sizeof(value)<=packet+event.size())std::memcpy(&value,event.data()+addr-packet,sizeof(value));
            else return false;
            return true;
        });
    }
};
inline void Schema(){
    AttackRecord acid(h::AcidAttackTable,3,.18f),fire(h::FireAttackTable,4,1.f);
    Check(acid.Read()==h::Exposure::ShamblerGas&&fire.Read()==h::Exposure::Fire,"typed stock acid and fire records");
    acid.Put(acid.info+0x18,4);Check(acid.Read()==h::Exposure::None,"wrong concrete damage kind");
    fire.Put(fire.info+0x40,std::numeric_limits<float>::infinity());Check(fire.Read()==h::Exposure::None,"unusable damage");
    acid=AttackRecord(h::AcidAttackTable,3,2.f);acid.Put(acid.packet+0x34,std::uint16_t{7});
    Check(acid.Read()==h::Exposure::None,"an actor SID is not a borrowed attack object");
    acid.Put(acid.packet+0x34,std::uint16_t{0x18});acid.Put(acid.packet+0x128,std::int16_t{0});
    Check(acid.Read()==h::Exposure::None,"no parameter cannot grant authority");
    using Context=h::DeliveryScope<AttackRecord>;
    Context::Invoke(&acid,[&]{
        Check(Context::current==&acid,"outer stock callback carries its own physical hit");
        Context::Invoke(nullptr,[&]{Check(!Context::current,"unrelated nested event has no injury authority");});
        Context::Invoke(&fire,[&]{Check(Context::current==&fire,"a nested fire event keeps its own cause");});
        Check(Context::current==&acid,"return to outer native event");
    });
    Check(!Context::current,"event references cannot escape their native callback");
    const h::ExposureWindow pending{5000,7};
    Check(h::OwnsDamageNotice(true,12,40,3,12,77,5)&&!h::OwnsDamageNotice(true,12,40,3,15,40,3)&&
        h::OwnsDamageNotice(false,12,40,3,0,40,3)&&!h::OwnsDamageNotice(false,12,40,3,0,40,4)&&
        !h::OwnsDamageNotice(false,12,40,3,0,0,0)&&!h::OwnsDamageNotice(true,12,40,3,0,0,0),
        "named physical victim, NPC sender may be attacker, different victim, recycled actor, anonymous stock deaths");
    Check(pending.Current(5025,8)&&!pending.Current(5025,9)&&!pending.Current(5101,8)&&!pending.Current(4999,7)&&
          h::DepletedPrimary(2,0,false,true)&&!h::DepletedPrimary(2,1,false,true)&&!h::DepletedPrimary(0,0,false,true)&&
          !h::DepletedPrimary(2,0,true,true)&&!h::DepletedPrimary(2,0,false,false),"only a measured primary-pool depletion can carry to the following simulation frame");
    std::cout<<"PASS r259 typed Shambler gas and fire delivery, nested events, and bounded primary-pool continuation\n";
}
struct HealthPools {
    int primary=3,secondary{},writes{};
    bool current=true,writeWorks=true;
    bool Dead()const{return primary<=0&&secondary<=0;}
    h::DeathFloor Probe(t::Seat& patient,std::uint64_t at,std::uint64_t binding){
        return h::CoverPhysicalDeath(patient.channel,patient.Time(at),binding,[&]{return current;},[&]{return Dead();},[&]{
            ++writes;if(writeWorks)primary=1;return writeWorks;
        });
    }
};
template<class Sign> void Sustained(const Sign& sign,bool hostVictim,bool bleed){
    t::Pair pair(sign);pair.Ready();
    auto& patient=hostVictim?pair.host:pair.guest;auto& partner=hostVictim?pair.guest:pair.host;
    HealthPools pools;const auto binding=patient.See(pair.at).binding;
    --pools.primary;
    Check(pools.Probe(patient,pair.at,binding)==h::DeathFloor::Alive&&!pools.writes&&!patient.See(pair.at).localDown,
        "an ordinary or nonlethal cloud hit retains stock health and the standing phase");
    pools.primary=0;pools.secondary=1;
    Check(pools.Probe(patient,pair.at,binding)==h::DeathFloor::Alive&&!pools.writes,"native second pool still alive");
    pair.Step(25);pools.secondary=0;
    pools.writeWorks=false;
    Check(pools.Probe(patient,pair.at,binding)==h::DeathFloor::Failed&&!patient.See(pair.at).localDown,
        "an unsuccessful verified stock HP write cannot publish a phantom patient");
    pools.writeWorks=true;
    Check(pools.Probe(patient,pair.at,binding)==h::DeathFloor::Covered&&pools.primary==1,"real native death gets a verified physical HP floor");
    const auto started=patient.See(pair.at);
    Check(started.localDown&&started.localEpisode&&started.bleedRemainingMs==rv::InitialBleedMs,"first native lethal starts a full rescue window");
    // Simulate the direct writer that bypassed the normal debit. Re-enter the
    // real signed health gate every half-second during uninterrupted exposure.
    unsigned repeated{};
    for(unsigned elapsed=500;elapsed<rv::InitialBleedMs;elapsed+=500){
        pair.Run(500);pools.primary=0;
        Check(pools.Probe(patient,pair.at,binding)==h::DeathFloor::Covered&&pools.primary==1&&
            patient.See(pair.at).localEpisode==started.localEpisode&&patient.See(pair.at).bleedRemainingMs==rv::InitialBleedMs-elapsed&&
            partner.See(pair.at).remoteEpisode==started.localEpisode&&!partner.See(pair.at).localDown,
            "repeated environmental writes preserve the same injury, standing partner and deadline");
        ++repeated;
        if(!bleed&&elapsed>=1000)break;
    }
    if(bleed){
        pair.Run(1300);pools.primary=0;const int writes=pools.writes;
        Check(patient.See(pair.at).terminal&&partner.See(pair.at).terminal&&
            pools.Probe(patient,pair.at,binding)==h::DeathFloor::Ineligible&&pools.writes==writes&&pools.Dead(),
            "genuine bleed-out reaches stock with zero HP on its injured owner");
    }else{
        partner.held=true;pair.Run(5550);auto v=patient.See(pair.at);
        Check(v.restorePending&&patient.channel.ApplyRestore(patient.Time(pair.at),v.localEpisode,binding,[&]{pools.primary=40;return true;}),
            "live partner can complete a rescue during a continuous cloud");
        pair.Run(250);pools.primary-=2;
        Check(!patient.See(pair.at).localDown&&pools.Probe(patient,pair.at,binding)==h::DeathFloor::Alive&&pools.primary==38,
            "standing player takes normal damage after rescue");
    }
    const auto final=patient.See(pair.at);
    std::cout<<"CASE r259 owner="<<(hostVictim?"host":"guest")<<" result="<<(bleed?"bleed-out":"rescue")
        <<" initialMs="<<started.bleedRemainingMs<<" repeated="<<repeated<<" floorWrites="<<pools.writes
        <<" primaryHP="<<pools.primary<<" terminal="<<final.terminal<<" ownerEpisode="<<started.localEpisode<<'\n';
}
template<class Sign> void Eligibility(const Sign& sign){
    t::Pair pair(sign);HealthPools pools;pools.primary=0;pair.hg=pair.gh=false;pair.Step(25);
    Check(pools.Probe(pair.host,pair.at,pair.host.See(pair.at).binding)==h::DeathFloor::Ineligible&&!pools.writes,"unpaired local death is stock");
    pair.hg=pair.gh=true;pair.Ready();const auto host=pair.host.See(pair.at),guest=pair.guest.See(pair.at);
    pools.current=false;
    Check(pools.Probe(pair.host,pair.at,host.binding)==h::DeathFloor::Ineligible&&!pools.writes,"stale body, observer or foreign victim cannot claim a physical down");
    pools.current=true;
    Check(pools.Probe(pair.host,pair.at,host.binding+1)==h::DeathFloor::Ineligible&&!pools.writes,"stale binding cannot floor a new avatar");
    for(unsigned fault:{1u,2u,3u}){
        unsigned reads{},writes{};
        const auto result=h::CoverPhysicalDeath(pair.host.channel,pair.host.Time(pair.at),host.binding,[]{return true;},
            [&]()->std::optional<bool>{if(++reads==fault)return {};return !writes;},[&]{++writes;return true;});
        Check(result==(fault==3?h::DeathFloor::Failed:h::DeathFloor::Ineligible)&&writes==(fault==3?1u:0u)&&
              !pair.host.See(pair.at).localDown,"unknown initial, pre-write or final native state cannot authorize a new injury");
    }
    Check(pools.Probe(pair.host,pair.at,host.binding)==h::DeathFloor::Covered,"first authenticated physical down");
    pair.Run(225);HealthPools second;second.primary=0;
    Check(second.Probe(pair.guest,pair.at,guest.binding)==h::DeathFloor::Covered,"last standing player's real lethal enters agreed two-down verdict");
    pair.Run(1200);second.primary=0;
    Check(pair.host.See(pair.at).terminal&&pair.guest.See(pair.at).terminal&&
          second.Probe(pair.guest,pair.at,guest.binding)==h::DeathFloor::Ineligible&&second.Dead(),"both-down release cannot open a new episode");
    t::Pair closed(sign);closed.Ready();const auto prior=closed.host.See(closed.at);
    closed.host.channel.CloseEncounter(prior.run,prior.encounter);HealthPools last;last.primary=0;
    Check(last.Probe(closed.host,closed.at,prior.binding)==h::DeathFloor::Ineligible&&!last.writes,"stock completed, failed or abandoned card stays closed");
    std::cout<<"PASS r259 native lethal rejects solo, stale body and closed card, releases true two-down and bleed-out\n";
}
inline void Run(){
    Schema();
    nr_enemy::Signer key(encounter_join::Digest{});const auto sign=[&](auto bytes){return key.Mac(bytes);};
    for(bool host:{false,true})for(bool bleed:{false,true})Sustained(sign,host,bleed);
    std::cout<<"PASS r259 environmental lethal on both owners, sustained exposure, full rescue window, rescue and bleed-out\n";
    Eligibility(sign);
}
}
