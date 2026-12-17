#pragma once
#include "../src/spore_cloud.hpp"
#include "../src/injury_evidence.hpp"
namespace session_fix_tests {
inline void Run(){
    using namespace standalone;
    auto check=[](bool ok){if(!ok)throw std::runtime_error("session fixes regression");};
    namespace es=encounter_scaling;
    es::HuntedEncounter h;
    es::HuntedEncounter::Key k{3,4,5,6};
    h.Update(k,false,true,es::Defaults,200,100,"eligible");
    h.Update(k,false,true,{},0,101,"no pairing");
    auto settings=h.Read({},true,102);
    check(h.HostActive());
    check(settings.cap==2&&settings.rate==2&&settings.boss==1&&settings.holdout==1);
    h.Peak(8);h.Spawn(35);h.Spawn(35);h.Spawn(72);
    h.Update(k,false,true,{},300,103,"eligible");h.Peak(3);
    check(h.Read({},true,104).cap==2&&h.Read({},false,105).cap==1);
    h.Update({},true,true,{},0,106,"no pairing");
    check(!h.HostActive()&&h.Read({},true,107).cap==1);
    ++k.start;h.Update(k,false,true,{},0,108,"no pairing");
    check(h.Read({},true,109).cap==1);
    std::ostringstream status;h.Json(status);
    check(status.str().find("\"peak\":8,\"spawnIds\":[35,72]")!=std::string::npos&&
          status.str().find("no pairing")!=std::string::npos);
    std::puts("PASS r572 Hunted first read after loss, reconnect, peak and rollover");
    nr_enemy::Link host{1,2,3,4,100,true,true,true},guest=host;guest.host=false;
    spores::Channel tx,rx;spores::Event e{};e.type=spores::Types[0];e.duration=4500;e.xyz={1,2,3};
    tx.Created(host,e,100);
    std::vector<std::uint8_t> wire;
    auto sign=[](auto){return std::array<std::uint8_t,32>{};};
    auto send=[&](auto b){wire.assign(b.begin(),b.end());};
    auto valid=[](auto,auto){return true;};
    tx.Send(host,102,false,sign,send);check(wire.empty());
    tx.Send(host,105,true,sign,send);check(spores::Marker(wire));
    check(!rx.Receive(wire,guest,110,true,[](auto,auto){return false;}));
    check(!rx.Receive(wire,host,110,true,valid)&&!rx.Receive(wire,guest,110,false,valid));
    auto stale=guest;stale.encounter++;
    check(!rx.Receive(wire,stale,110,true,valid));
    check(rx.Receive(wire,guest,110,true,valid)&&rx.Receive(wire,guest,111,true,valid));
    spores::Event got;
    check(!rx.Take(guest,120,got)&&rx.Take(guest,190,got)&&got.xyz==e.xyz&&got.start==100&&
          got.duration==4500&&got.age==85&&!rx.Take(guest,191,got));
    spores::Recent recent;recent.Add(got,100,false);
    auto other=got;other.type=spores::Types[1];
    check(!recent.Matched(other,200,true)&&recent.Matched(got,200,true)&&!recent.Matched(got,201,true));
    recent.Add(got,300,true);check(recent.Matched(got,350,false));
    const auto validEvent=got;
    got.xyz[0]=NAN;check(!got.Valid());got=validEvent;got.type=0;check(!got.Valid());
    got=validEvent;got.age=got.duration;check(!got.Valid());
    got=validEvent;got.age=1201;check(!got.Valid());
    std::puts("PASS r572 signed cloud queue, deadlines, peer authority and two-way duplicate matching");
    evidence::Spawns spawns;
    spawns.Note({1,2,3,4,0,0,5,false,{},{},{},{1,0,0,true}});
    spawns.Note({1,2,3,4,6,7,0,false,{4,0,0,true}});
    spawns.Note({1,2,3,4,6,0,9,false,{},{},{},{7,0,0,true}});
    check(spawns.count==1&&spawns.rows[0].sampleAt==5&&spawns.rows[0].position.Distance(spawns.rows[0].sample)==3);
    {injuries::Damage d({"physical hit",22});injuries::Decision row(101,2,3,4,5,6,7);
     injuries::Check(false,"roles absent");}
    injuries::Sample(105,2,6,8,true);injuries::Sample(106,2,6,7,true);injuries::Sample(107,2,6,7,true);
    injuries::Sample(108,2,6,7,false,900);
    const auto& row=injuries::journal.rows[(injuries::journal.count-1)%32];
    check(row.victimDraw==106&&row.damage.hit==22&&row.stockMove==900&&std::string_view(row.gate)=="roles absent");
    std::puts("PASS r572 first guest placement, injury source, refusal and generation-bound draws");
}
}
