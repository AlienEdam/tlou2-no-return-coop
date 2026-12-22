#pragma once
#include "../src/spore_cloud.hpp"
#include "../src/injury_evidence.hpp"
#include <source_location>
namespace session_fix_tests {
inline void Run(){
    using namespace standalone;
    auto check=[](bool ok,std::source_location line=std::source_location::current()){
        if(!ok){std::fprintf(stderr,"session fixes regression at line %u\n",line.line());throw std::runtime_error("session fixes regression");}
    };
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
    nr_enemy::Signer auth{encounter_join::Digest{}};
    auto sign=[&](spores::Bytes bytes){return auth.Mac(bytes);};
    auto valid=[&](spores::Bytes bytes,spores::Bytes tag){
        const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    std::vector<std::uint8_t> wire;
    auto send=[&](auto b){wire.assign(b.begin(),b.end());return true;};
    auto seal=[&](){
        const auto mac=sign(spores::Bytes(wire).first(wire.size()-32));
        std::copy(mac.begin(),mac.end(),wire.end()-32);
    };
    {
        namespace j=encounter_join;
        j::Signer signer(j::Digest{});
        j::BoardState board{true,{},4};board.digest[0]=8;
        for(bool ready:{false,true}){
            j::Session hSeat(j::Role::Host,11),gSeat(j::Role::Join,12);
            j::JoinLatch latch;
            j::Message hello{},start{};
            auto copy=[&](const j::Message& m){
                auto packet=signer.Sign(m);j::Message decoded{};
                check(signer.Authentic(packet)&&j::Decode(spores::Bytes(packet).first(j::PayloadBytes),decoded));
                packet[36]^=1;check(!signer.Authentic(packet));
                if(m.type==j::Type::Hello)hello=decoded;
                else if(m.type==j::Type::Start)start=decoded;
            };
            auto fresh=[&]{return board;};
            gSeat.AdvertisePairOwner(ready);
            hSeat.CloudReadiness(true);gSeat.CloudReadiness(ready);
            hSeat.Tick(100,true,board,nullptr,copy);gSeat.Receive(hello,101,&latch,fresh,copy);
            gSeat.Tick(102,true,board,&latch,copy);hSeat.Receive(hello,103,nullptr,fresh,copy);
            check(hSeat.PeerBoard()==board&&hSeat.SupportsPairOwner()==ready&&!gSeat.SupportsPairOwner());
            check(hSeat.SupportsShotPairing()&&hSeat.SupportsShotTrails()&&!gSeat.SupportsShotPairing());
            auto audioOnly=hello;audioOnly.index&=~j::ShotTrails;
            hSeat.Receive(audioOnly,103,nullptr,fresh,copy);
            check(hSeat.SupportsShotPairing()&&!hSeat.SupportsShotTrails()&&hSeat.PeerBoard()==board);
            auto legacy=hello;legacy.index&=~j::ShotPairing;
            hSeat.Receive(legacy,103,nullptr,fresh,copy);
            check(!hSeat.SupportsShotPairing()&&!hSeat.SupportsShotTrails()&&hSeat.PeerBoard()==board);
            legacy.index&=~j::ShotTrails;
            hSeat.Receive(legacy,103,nullptr,fresh,copy);
            check(!hSeat.SupportsShotPairing()&&!hSeat.SupportsShotTrails()&&hSeat.PeerBoard()==board);
            hSeat.Receive(hello,103,nullptr,fresh,copy);check(hSeat.SupportsShotPairing());
            hSeat.BeginStart(1,false,board,104);hSeat.Tick(105,true,board,nullptr,copy);
            check(start.seq==1&&hSeat.HostClouds()==ready);
            gSeat.Receive(start,106,&latch,fresh,copy); // discard confirmation
            check(gSeat.HostClouds()==ready&&latch.Begin());latch.Finish(107);
            gSeat.CloudReadiness(!ready);gSeat.Tick(110,true,board,&latch,copy);
            hSeat.Receive(hello,111,nullptr,fresh,copy);
            hSeat.Tick(310,true,board,nullptr,copy);
            check(hSeat.HostClouds()==ready&&(start.spawn==j::CloudStart)==ready);
            start.spawn=ready?0:j::CloudStart; // even conflicting duplicate starts cannot flip the choice
            gSeat.Receive(start,311,&latch,fresh,copy);
            check(gSeat.HostClouds()==ready&&!gSeat.PeerPresent(6000));
            hSeat.Tick(12000,true,board,nullptr,copy);gSeat.Receive(hello,12001,&latch,fresh,copy);
            check(gSeat.HostClouds()==ready&&gSeat.SupportsShotPairing()&&gSeat.SupportsShotTrails()&&gSeat.PeerBoard()==board);
            gSeat.Tick(12002,true,board,&latch,copy);hSeat.Receive(hello,12003,nullptr,fresh,copy);
            hSeat.BeginStart(2,false,board,12004);hSeat.Tick(12005,true,board,nullptr,copy);
            gSeat.Receive(start,12006,&latch,fresh,copy);
            check(start.seq==2&&gSeat.HostClouds()!=ready&&hSeat.HostClouds()!=ready);
        }
        std::puts("PASS r749 shot pairing follows the addressed Hello and preserves the board count for legacy peers");
        std::puts("PASS r576 signed board choice survives lost reply, mid-fight readiness, retry and reconnection until next start");
    }
    wire.clear();
    spores::Channel tx,rx;spores::Event e{};e.type=spores::Types[0];e.duration=4500;e.xyz={1,2,3};
    tx.Created(host,e,100);
    auto ready=[](){return true;};
    tx.Send(host,102,false,sign,send);check(wire.empty());
    tx.Send(host,105,true,sign,send);check(spores::Marker(wire));
    wire.back()^=1;check(!rx.Receive(wire,guest,9110,true,valid));wire.back()^=1;
    check(!rx.Receive(wire,host,110,true,valid));
    auto stale=guest;stale.encounter++;
    check(!rx.Receive(wire,stale,9110,true,valid));
    check(rx.Receive(wire,guest,9110,true,valid));
    tx.Send(host,195,true,sign,send);
    spores::Event retry{};std::memcpy(&retry,wire.data(),sizeof(retry));
    check(retry.remaining==4405&&rx.Receive(wire,guest,9111,true,valid));
    spores::Event got{};
    check(rx.Take(guest,9120,got,ready)&&got.xyz==e.xyz&&got.duration==4500&&got.remaining==4495&&
        got.serial==retry.serial&&!rx.Take(guest,9191,got,ready));
    wire.clear();tx.Send(host,4600,true,sign,send);check(wire.empty());
    wire.resize(sizeof(got)+32);
    const auto validEvent=got;
    got.xyz[0]=NAN;check(!got.Valid());got=validEvent;got.type=0;check(!got.Valid());
    got=validEvent;got.remaining=4501;check(!got.Valid());
    std::puts("PASS r572 authenticated cloud, host remaining duration per send and one guest start");
    auto packet=[&](spores::Event event){
        std::memcpy(wire.data(),&event,sizeof(event));seal();return wire;
    };
    auto repeated=validEvent;
    check(!rx.Take(stale,9200,got,ready)&&rx.Receive(packet(repeated),guest,9201,true,valid));
    check(!rx.Take(guest,9300,got,ready));
    ++repeated.serial;
    check(!rx.Receive(packet(repeated),guest,9210,false,valid));
    check(rx.Receive(wire,guest,9211,true,valid)&&!rx.Take(guest,9310,got,ready));
    ++repeated.serial;repeated.remaining=0;
    check(!rx.Receive(packet(repeated),guest,9311,true,valid));
    repeated.remaining=1;
    check(rx.Receive(packet(repeated),guest,9312,true,valid)&&!rx.Take(guest,9313,got,ready));
    repeated.serial=100;
    check(rx.Receive(packet(repeated),guest,9400,true,valid));
    repeated.serial=99;check(rx.Receive(packet(repeated),guest,9400,true,valid));
    repeated.serial=36;check(rx.Receive(packet(repeated),guest,9400,true,valid));
    check(rx.Take(guest,9400,got,ready)&&got.serial==100);
    check(rx.Take(guest,9400,got,ready)&&got.serial==99&&!rx.Take(guest,9400,got,ready));
    for(unsigned n=0;n<33;++n){
        repeated.serial=101+n;
        check(rx.Receive(packet(repeated),guest,9500,true,valid)==(n<32));
    }
    for(unsigned n=0;n<32;++n)check(rx.Take(guest,9500,got,ready));
    check(rx.Receive(wire,guest,9501,true,valid)&&!rx.Take(guest,9502,got,ready));
    ++repeated.serial;check(rx.Receive(packet(repeated),guest,9600,true,valid));rx.Reset(9601);
    const auto& reset=spores::journal.rows[(spores::journal.count-1)%128];
    check(reset.at==9601&&std::string_view(reset.why)=="disconnected");
    check(rx.Receive(wire,guest,9601,true,valid)&&!rx.Take(guest,9602,got,ready));
    ++guest.hostBoot;repeated.host=guest.hostBoot;repeated.serial=1;
    check(rx.Receive(packet(repeated),guest,9610,true,valid)&&rx.Take(guest,9611,got,ready));
    std::puts("PASS r572 zero remaining, reordered serials, queue overflow, reconnect and new host");
    spores::Channel failed;failed.Created(host,e,100);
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
    for(unsigned path=0;path<3;++path){
        namespace w=wave_spawns;
        namespace f=r57_binding_tests;
        auto ledger=std::make_unique<w::Ledger>();ledger->Link(f::Room,false);
        auto birth=f::Birth(0);birth.slot=1;
        const w::LocalBody body{700,640,9,16};
        const w::Point observed{19,2,3};
        const auto scope=700u+path;
        const auto beforeBind=evidence::spawns.count;
        check(ledger->RememberEarly(f::Room,birth.spawner,body,100,&birth.point,path==2?nullptr:&observed,7,scope));
        w::Message msg{f::Room,birth,1,false,true};
        if(!path)msg.signature=f::RunnerType;
        check(ledger->Receive(msg,110));
        const auto choice=ledger->Peek(f::Room);
        if(!path){
            check(!ledger->Bind(f::Room,choice,body,{w::Match::Identity,0},[]{return false;}));
            check(evidence::spawns.count==beforeBind);
            check(ledger->Bind(f::Room,choice,body,{w::Match::Identity,0},[]{return true;},{9,150}));
        }else check(ledger->BindOrdinal(f::Room,choice,body,150,[]{return true;},9));
        const auto& row=evidence::spawns.rows[beforeBind%256];
        check(evidence::spawns.count==beforeBind+1&&row.scope==scope&&row.localId==body.id&&
            row.hostId==birth.hostId&&row.constructorAt==100&&!row.at&&!row.repair&&
            (path==2?!row.constructor.known:row.constructor==evidence::Point::From(observed)));
        evidence::spawns.Landing(scope,birth,body.id,birth.hostId,180,birth.point);
        check(row.at==180&&row.constructorAt==100&&row.position==evidence::Point::From(birth.point));
    }
    std::puts("PASS r572 signed and ordinal early bindings preserve constructor time, observation and unknown position");
    {injuries::Damage d({"physical hit",22});injuries::Decision row(101,2,3,4,5,6,7);
     injuries::Check(false,"roles absent");}
    injuries::Sample(105,2,6,8,true);injuries::Sample(106,2,6,7,true);injuries::Sample(107,2,6,7,true);
    injuries::Sample(108,2,6,7,false,900);
    const auto& row=injuries::journal.rows[(injuries::journal.count-1)%32];
    check(row.victimDraw==106&&row.damage.hit==22&&row.stockMove==900&&std::string_view(row.gate)=="roles absent");
    std::puts("PASS r572 first guest placement, injury source, refusal and generation-bound draws");
}
}
