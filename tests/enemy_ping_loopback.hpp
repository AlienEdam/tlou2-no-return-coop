#pragma once
#include "../src/enemy_ping.hpp"
#include "../src/enemy_ping_voice.hpp"
#include "../src/lib/enemy/wire.hpp"

namespace enemy_ping_loopback_tests {
namespace ping=standalone::enemy_ping;
namespace net=encounter_join;
using Id=ping::Id;

struct Peer {
    ping::Channel channel;
    ping::Room room;
    net::Udp socket;
    net::Address address;
    Id enemySid{};
    std::array<Id,2> spoken{}; // index zero is this player's real body, one is the partner copy
    unsigned frames{};
    Peer(bool host,net::Address bind,Id sid):room{{901,902,3,1,1000,true,host,true},
        host?71u:104u,{31,251}},socket(bind),address(net::MakeAddress(L"127.0.0.1",socket.Port())),enemySid(sid) {}

    void Render(ping::Target target,Id now) {
        channel.Present(room,now,
            [&](ping::Target requested) {
                Check(requested==target,"the wire preserved the enemy spawn occurrence");
                return ping::Resolved{ping::Availability::Live,enemySid,room.link.host?11u:12u};
            },
            [&](Id sid,unsigned age) {
                Check(sid==enemySid&&age<ping::LifetimeMs,"the mark follows this machine's own enemy");
                ++frames;
            },
            [&](bool local,Id cue,Id) {
                auto& result=spoken[local?0:1];
                Check(!result,"one spoken quote per mark");
                result=cue;
                return ping::VoiceResult::Played;
            });
    }
};

inline void Run() {
    WSADATA ws{};
    Check(!WSAStartup(MAKEWORD(2,2),&ws),"start loopback for enemy ping");
    struct Winsock {~Winsock(){WSACleanup();}} winsock;
    net::Address bind{};
    bind.value.sin_family=AF_INET;
    bind.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    // Each socket binds an ephemeral port, so simultaneous test instances can coexist.
    Peer host(true,bind,80011),guest(false,bind,99021);
    const ping::Target target{0x81c21,4};
    const Id hostCue=standalone::ping_voice::Select(0xb24049aeb2888ba3ULL,1);  // Ellie, patrol
    const Id guestCue=standalone::ping_voice::Select(0x86be255a91b57160ULL,1); // Dina, patrol
    Check(hostCue&&guestCue&&hostCue!=guestCue&&standalone::ping_voice::Allowed(hostCue)&&
          standalone::ping_voice::Allowed(guestCue),"both marking characters have a different real warning take");
    net::Digest fixtureKey{};
    fixtureKey.front()=71;
    nr_enemy::Signer signer(fixtureKey);
    auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto tag){
        const auto expected=sign(data);
        return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());
    };
    auto service=[&](Peer& here,Peer& there,Id now){
        here.room.link.at=now;
        here.channel.Set(here.room,now);
        here.channel.Send(now,sign,[&](auto bytes){Check(here.socket.Send(there.address,bytes),"ping datagram sent on loopback");});
        std::array<std::uint8_t,256> buffer{};
        sockaddr_in source{};
        for(int size;(size=here.socket.Receive(source,buffer))>=0;){
            Check(there.address.Same(source),"ping source matches the paired peer");
            const ping::Bytes wire(buffer.data(),static_cast<size_t>(size));
            Check(here.channel.Receive(wire,now,verify),"peer accepted signed ping datagram");
        }
        here.Render(target,now);
    };
    for(auto* peer:{&host,&guest})peer->channel.Set(peer->room,1000);
    Check(host.channel.Publish(host.room,target,hostCue,1000)&&guest.channel.Publish(guest.room,target,guestCue,1000),
          "both players can mark the same enemy at the same time");
    for(unsigned i=0;i<90&&(!host.spoken[1]||!guest.spoken[1]);++i){
        service(host,guest,1000+i*10);service(guest,host,1000+i*10);
        Sleep(1);
    }
    Check(host.frames&&guest.frames&&host.spoken==std::array<Id,2>{hostCue,guestCue}&&
          guest.spoken==std::array<Id,2>{guestCue,hostCue},"each PC shows its enemy and speaks the two original cues on the right bodies");
    const auto hostFrames=host.frames,guestFrames=guest.frames;
    for(auto* peer:{&host,&guest}){
        for(Id t=peer->room.link.at;t<4000;t+=250){peer->room.link.at=t;peer->channel.Set(peer->room,t);}
        peer->room.link.at=4000;peer->channel.Set(peer->room,4000);peer->Render(target,4000);
    }
    Check(host.frames==hostFrames&&guest.frames==guestFrames,"both marks expired");
    std::puts("PASS r247 signed UDP loopback with simultaneous host and guest marks on different local enemy IDs");
}
}
