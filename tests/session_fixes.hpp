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
    for(unsigned change=0;change<3;++change){
        es::HuntedEncounter room;
        room.Update(k,false,true,es::Defaults,200,100,"eligible");
        auto partial=k;partial.start=0;
        room.Update(partial,false,true,{},0,101,"no pairing");
        check(room.Read({},true,102).cap==2&&room.HostActive());
        room.Update(partial,false,true,{},0,103,"peer absent");
        std::ostringstream data;room.Json(data);
        check(data.str().find("\"leaseLoss\":101,\"reason\":\"no pairing\"")!=std::string::npos);
        if(!change)++partial.node;else if(change==1)++partial.sub;else ++partial.seed;
        room.Update(partial,false,true,{},0,104,"no pairing");
        check(room.Read({},true,105).cap==1&&!room.HostActive());
    }
    std::puts("PASS r572 Hunted start zero preserves loss and clears on a changed node, sub or seed");
    nr_enemy::Link host{1,2,3,4,100,true,true,true},guest=host;guest.host=false;
    spores::Channel tx,rx;spores::Event e{};e.type=spores::Types[0];e.duration=4500;e.xyz={1,2,3};
    tx.Created(host,e,100);
    std::vector<std::uint8_t> wire;
    auto sign=[](auto){return std::array<std::uint8_t,32>{};};
    auto send=[&](auto b){wire.assign(b.begin(),b.end());return true;};
    auto valid=[](auto,auto){return true;};
    auto ready=[](){return true;};
    tx.Send(host,102,false,sign,send);check(wire.empty());
    tx.Send(host,103,true,sign,send);check(wire.empty());
    guest.at=9100;
    rx.Send(guest,9100,true,sign,send);
    check(tx.Receive(wire,host,104,true,valid));
    tx.Send(host,105,true,sign,send);check(spores::Marker(wire));
    check(!rx.Receive(wire,guest,9110,true,[](auto,auto){return false;}));
    check(!rx.Receive(wire,host,110,true,valid));
    auto stale=guest;stale.encounter++;
    check(!rx.Receive(wire,stale,9110,true,valid));
    check(rx.Receive(wire,guest,9110,true,valid)&&rx.Receive(wire,guest,9111,true,valid));
    spores::Event got;
    check(!rx.Take(guest,9120,got,ready)&&rx.Take(guest,9190,got,ready)&&got.xyz==e.xyz&&got.start==100&&
          got.duration==4500&&got.age==5&&got.echo==9100&&!rx.Take(guest,9191,got,ready));
    spores::Recent recent;recent.Add(got,9100,false);
    auto other=got;other.type=spores::Types[1];
    check(!recent.Matched(other,9200,true)&&recent.Matched(got,9200,true)&&!recent.Matched(got,9201,true));
    recent.Add(got,9300,true);check(recent.Matched(got,9350,false));
    const auto validEvent=got;
    got.xyz[0]=NAN;check(!got.Valid());got=validEvent;got.type=0;check(!got.Valid());
    got=validEvent;got.age=got.duration;check(!got.Valid());
    got=validEvent;got.age=1201;check(!got.Valid());
    std::puts("PASS r572 signed cloud queue, deadlines, peer authority and two-way duplicate matching");
    auto packet=[&](spores::Event event){
        std::memcpy(wire.data(),&event,sizeof(event));return wire;
    };
    auto repeated=validEvent;
    check(!rx.Take(stale,9200,got,ready)&&rx.Receive(packet(repeated),guest,9201,true,valid));
    check(!rx.Take(guest,9300,got,ready));
    ++repeated.serial;
    check(!rx.Receive(packet(repeated),guest,9210,false,valid));
    check(rx.Receive(wire,guest,9211,true,valid)&&!rx.Take(guest,9310,got,ready));
    for(const auto delay:{1475u,5000u}){
        ++repeated.serial;repeated.echo=9100;
        guest.at=9105+delay;
        check(!rx.Receive(packet(repeated),guest,guest.at,true,valid));
        repeated.echo=guest.at;
        check(rx.Receive(packet(repeated),guest,guest.at+1,true,valid)&&!rx.Take(guest,guest.at+90,got,ready));
    }
    auto boundary=repeated;boundary.duration=200;
    check(boundary.Timely(guest.at+162)&&!boundary.Timely(guest.at+163));
    repeated.serial=100;
    check(rx.Receive(packet(repeated),guest,guest.at,true,valid));
    repeated.serial=99;check(rx.Receive(packet(repeated),guest,guest.at,true,valid));
    repeated.serial=36;check(rx.Receive(packet(repeated),guest,guest.at,true,valid));
    check(rx.Take(guest,guest.at+90,got,ready)&&got.serial==100);
    check(rx.Take(guest,guest.at+90,got,ready)&&got.serial==99&&!rx.Take(guest,guest.at+90,got,ready));
    for(unsigned n=0;n<33;++n){
        repeated.serial=101+n;
        check(rx.Receive(packet(repeated),guest,guest.at,true,valid)==(n<32));
    }
    for(unsigned n=0;n<32;++n)check(rx.Take(guest,guest.at+90,got,ready));
    check(rx.Receive(wire,guest,guest.at+91,true,valid)&&!rx.Take(guest,guest.at+190,got,ready));
    std::puts("PASS r572 delayed first cloud, nominal end, refused serial, overflow and replay window");
    spores::Channel failed;failed.Created(host,e,100);
    rx.Send(guest,guest.at,true,sign,send);check(failed.Receive(wire,host,101,true,valid));
    unsigned attempts{};const auto before=spores::journal.count;
    for(auto tick:{105,106,195,285,375})failed.Send(host,tick,true,sign,[&](auto){++attempts;return false;});
    check(attempts==3&&spores::journal.count==before+3);
    for(unsigned n=0;n<3;++n)check(std::string_view(spores::journal.rows[(before+n)%128].action)=="send failed");
    std::puts("PASS r572 three failed UDP writes produce zero sent records");
    struct Key {evidence::Id spawner,occurrence;};
    for(bool repair:{false,true}){
        evidence::Spawns spawns;
        const evidence::Spawn sample{1,2,3,4,0,0,5,false,{},{},{},{1,0,0,true}};
        if(!repair)spawns.Note(sample);
        spawns.Constructor({1,2,3,4,6,7,0,false,{19,0,0,true}},repair);
        check(!spawns.rows[0].at&&!spawns.rows[0].position.known);
        spawns.Landing(1,Key{2,3},6,0,8,std::array{1.f,0.f,0.f});
        if(repair)spawns.Note(sample);
        spawns.Landing(1,Key{2,3},6,4,9,std::array{22.f,0.f,0.f});
        spawns.Note({1,2,3,4,6,0,9,false,{},{},{},{7,0,0,true}});
        const auto& seen=spawns.rows[0];
        check(spawns.count==1&&seen.sampleAt==5&&seen.position.Distance(seen.sample)==0&&
              seen.at==8&&seen.constructorAt==7&&seen.constructor.x==19&&seen.repair==repair);
        std::ostringstream trace;spawns.Json(trace);
        check(trace.str().find("\"firstLanding\":[1,0,0],\"placementError\":0")!=std::string::npos);
    }
    std::puts("PASS r572 normal and repair constructor positions stay separate from verified landings");
    {injuries::Damage d({"physical hit",22});injuries::Decision row(101,2,3,4,5,6,7);
     injuries::Check(false,"roles absent");}
    injuries::Sample(105,2,6,8,true);injuries::Sample(106,2,6,7,true);injuries::Sample(107,2,6,7,true);
    injuries::Sample(108,2,6,7,false,900);
    const auto& row=injuries::journal.rows[(injuries::journal.count-1)%32];
    check(row.victimDraw==106&&row.damage.hit==22&&row.stockMove==900&&std::string_view(row.gate)=="roles absent");
    std::puts("PASS r572 first guest placement, injury source, refusal and generation-bound draws");
}
}
