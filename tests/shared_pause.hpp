#pragma once
#include "../src/shared_pause.hpp"
#include <cstdio>
#include <vector>

namespace shared_pause_tests {
namespace sp=standalone::shared_pause;
using Id=sp::Id;
using Packet=std::vector<std::uint8_t>;
struct Side {
    sp::Channel channel;std::vector<Packet> out;
    explicit Side(bool host){channel.Link({11,22,host});}
    void Send(const encounter_join::Signer& s,Id now,bool playing=true){
        channel.SendDue(s,now,playing,[&](sp::Bytes b){out.emplace_back(b.begin(),b.end());});
    }
};
inline void Deliver(const encounter_join::Signer& s,Side& from,Side& to,Id now){
    for(const auto& p:from.out)Check(to.channel.Receive(s,p,now),"known packet");
    from.out.clear();
}
inline void Rule(const encounter_join::Signer& signer){
    Side host(true),guest(false);
    Check(host.channel.Stops(true,1000)&&!host.channel.Stops(false,1000),"alone the menu stops the game");
    // Every pair of menus, in every order of opening and closing.
    Id now=2000;
    for(unsigned order=0;order<256;++order){
        for(unsigned step=0;step<4;++step){
            const bool a=order>>(2*step)&1,b=order>>(2*step+1)&1;
            now+=16;host.channel.Stops(a,now);guest.channel.Stops(b,now);
            host.Send(signer,now);guest.Send(signer,now);
            Deliver(signer,host,guest,now+5);Deliver(signer,guest,host,now+5);
            const bool x=host.channel.Stops(a,now+8),y=guest.channel.Stops(b,now+8);
            Check(x==(a&&b)&&y==(a&&b),"only two open menus stop the game, on both PCs");
        }
    }
}
inline void Link(const encounter_join::Signer& signer){
    Side host(true),guest(false);
    Id now=5000;
    host.Send(signer,now);guest.Send(signer,now);
    Check(host.out.size()==1&&host.out[0].size()==64,"one small packet");
    Deliver(signer,host,guest,now);Deliver(signer,guest,host,now);
    host.Send(signer,now+99);Check(host.out.empty(),"no more than ten a second");
    host.channel.Stops(true,now+99);host.Send(signer,now+99);Check(host.out.size()==1,"a change is sent at once");
    host.Send(signer,now+150);Check(host.out.size()==1,"and not twice");
    host.Send(signer,now+199);Check(host.out.size()==2,"then repeated");
    // The first one is lost, the second arrives, then the first one late.
    const auto late=host.out[0];host.out.erase(host.out.begin());
    Deliver(signer,host,guest,now+200);
    Check(guest.channel.Stops(true,now+201),"both open");
    const auto refused=guest.channel.refused.load();
    Check(guest.channel.Receive(signer,late,now+202)&&guest.channel.refused==refused+1,"an old packet changes nothing");
    host.channel.Stops(false,now+210);host.Send(signer,now+210);const auto closed=host.out[0];Deliver(signer,host,guest,now+211);
    Check(!guest.channel.Stops(true,now+212),"one goes on, both go on");
    Check(!guest.channel.Stops(true,now+211+sp::Fresh-1),"a short gap changes nothing");
    Check(guest.channel.Stops(true,now+211+sp::Fresh),"a partner who is gone leaves the stock pause");
    host.channel.Stops(true,now);host.Send(signer,now+400,false);Check(host.out.empty(),"nothing outside a run");
    // Wrong key, changed byte, own packet, other pair, wrong size, other kinds.
    encounter_join::Digest other{};other[0]=1;const encounter_join::Signer stranger(other);
    Side fresh(false);
    Check(fresh.channel.Receive(stranger,closed,now)&&!fresh.channel.received,"another key");
    auto bad=closed;bad[5]^=1;Check(fresh.channel.Receive(signer,bad,now)&&!fresh.channel.received,"a changed answer");
    bad=closed;bad.pop_back();Check(fresh.channel.Receive(signer,bad,now)&&!fresh.channel.received,"a short packet");
    Side same(true);Check(same.channel.Receive(signer,closed,now)&&!same.channel.received,"our own side");
    fresh.channel.Link({11,23,false});Check(fresh.channel.Receive(signer,closed,now)&&!fresh.channel.received,"another partner");
    fresh.channel.Link({});Check(fresh.channel.Receive(signer,closed,now)&&!fresh.channel.received,"no partner");
    fresh.Send(signer,now);Check(fresh.out.empty(),"nobody to tell");
    fresh.channel.Link({11,22,false});Check(fresh.channel.Receive(signer,closed,now)&&fresh.channel.received==1,"the right one");
    Check(!fresh.channel.Stops(true,now+1),"heard");
    fresh.channel.Link({11,24,false});Check(fresh.channel.Stops(true,now+1),"a new partner has to be heard first");
    const std::array<std::uint8_t,4> foreign{'N','C','S','2'};
    Check(!fresh.channel.Receive(signer,foreign,now),"other packets are left alone");
}
inline void Run(){
    const encounter_join::Signer signer(encounter_join::Digest{});
    Rule(signer);Link(signer);
    std::puts("PASS r845 the pause menu stops the game only while both players have it open");
}
}
