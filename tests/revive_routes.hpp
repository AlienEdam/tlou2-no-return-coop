#pragma once
#include "../src/enemies.hpp"
#include <stdexcept>

namespace r249_revive_route_tests {
namespace rv=standalone::coop_revive;
namespace en=standalone::enemies;
namespace melee=standalone::paired_melee;
namespace anim=standalone::enemy_animation;
using Id=std::uint64_t;
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline void Route(bool host){
    const encounter_join::Digest key{0x24,0x91,0x88};
    nr_enemy::Signer signer(key);
    const auto sign=[&](auto b){return signer.Mac(b);};
    const auto verify=[&](auto b,auto tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin());};
    const auto peer=encounter_join::MakeAddress(L"127.0.0.1",40139);
    const Id start=GetTickCount64();
    const auto generation=en::scopeVersion.load();
    static std::atomic<Id> nextRoom{};
    const auto boot=0x249a00+2*++nextRoom;
    rv::Room here{{boot,boot+1,29,1,start,true,host,true},generation,{37,49}};
    auto there=here;there.link.host=!host;
    en::channel.Reset();en::Pair(key);rv::channel.Clear();rv::channel.SetCapable(true);melee::channel.Reset();
    rv::Channel partner;partner.SetCapable(true);
    auto receive=[&](auto packet,Id at){return en::Receive(packet,peer.value,peer,at);};
    auto prime=[&](Id at){
        en::channel.LinkState(here.link);
        nr_enemy::Packet offer{};
        offer.kind=nr_enemy::Kind::Offer;offer.host=!host;offer.hostBoot=here.link.hostBoot;offer.joinBoot=here.link.joinBoot;
        offer.run=here.link.run;offer.encounter=here.link.encounter;offer.serial=at;
        Require(receive(signer.Sign(offer),at)&&en::channel.Context(at).Fresh(at),"signed offer reached real enemy dispatcher");
    };
    auto transfer=[&](Id at){
        here.link.at=there.link.at=at;prime(at);rv::channel.Set(here,at);partner.Set(there,at);
        rv::channel.Tick(at,1.3f,false);partner.Tick(at,1.3f,false);
        rv::channel.Send(at,sign,[&](auto bytes){Require(partner.Receive(bytes,at,verify),"remote revive receiver accepted real packet");return true;});
        partner.Send(at,sign,[&](auto bytes){
            Require(receive(bytes,at),"signed revive traffic reached production enemy dispatcher");return true;
        });
    };
    for(unsigned i=0;i<=8;++i)transfer(start+25*i);
    const auto at=start+200;
    Require(rv::channel.Inspect(at).armed&&partner.Inspect(at).armed,"the signed reply armed a real dispatch recipient");
    auto& sink=melee::channel;
    const auto previous=sink.accepted.load();
    melee::Sample pose{};
    if(host){
        alignas(16) static std::array<std::uint8_t,16> actor{};
        std::array<anim::Map,anim::Slots> maps{};
        maps[0]={reinterpret_cast<std::uintptr_t>(actor.data()),111,54,921,generation,17,0,987};
        anim::MapActors(maps,1,true);anim::active=true;
        pose.scope=melee::From(here.link);pose.pair={921,987,111,0x99d38b85ddd14d84ULL,0,false};
        pose.serial=1;pose.count=1;pose.joints[0]={23,{0.f,0.f,0.f,1.f}};
        const auto wire=melee::Encode(pose,sign);
        Require(receive(wire,at)&&sink.accepted.load()==previous+1&&sink.MayShow(maps[0].actor)&&!rv::channel.Inspect(at).remoteDown,
                "first signed guest haymaker pose reached the actual host melee recipient");
        Require(receive(wire,at)&&sink.accepted.load()==previous+1,"repeated melee serial had no effect");
    }
    const auto poses=sink.accepted.load();
    Require(partner.Down(at,partner.Inspect(at).binding),"direct native hit opens an independent remote down");
    transfer(at+25);
    const auto down=rv::channel.Inspect(at+25);
    Require(down.remoteDown&&down.remoteEpisode==partner.Inspect(at+25).localEpisode&&!down.localDown&&sink.accepted.load()==poses,
            "first fresh owner-down reached actual receiver without entering the melee channel");
    if(host){
        ++pose.serial;pose.pair.npcAttacker=true;
        Require(receive(melee::Encode(pose,sign),at+25)&&sink.accepted.load()==poses+1&&
                rv::channel.Inspect(at+25).remoteEpisode==down.remoteEpisode,
                "a different, fresh melee serial after an accepted revive still reaches its own recipient");
    }
    anim::active=false;anim::MapActors({},0,false);melee::channel.Reset();
    rv::channel.Clear();rv::channel.SetCapable(false);en::channel.Reset();en::authentication.reset();
}
inline void Run(){
    WSADATA ws{};Require(!WSAStartup(MAKEWORD(2,2),&ws),"initialize signed dispatch fixture");
    Route(true);Route(false);WSACleanup();
    std::puts("PASS r249 paired melee and revive reach distinct signed production receive paths");
}
}
