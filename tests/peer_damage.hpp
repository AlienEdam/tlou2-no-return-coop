#pragma once
#include "../src/enemies.hpp"

namespace enemy_fixture {
namespace victim = standalone::r28_victim;
namespace grab = standalone::r28_grab;
struct PeerDamage {
    using Id = std::uint64_t;
    using Cause = nr_enemy::HitCause;
    using Decision = victim::Decision;
    static constexpr Id swing=0xdfa2ba6576015fd1ULL, hold=0x5338de5a78a316a6ULL;
    static constexpr Id escape=0x77d513f986eac2b4ULL, dodge=0x014db27fc4fa9e45ULL;
    struct Contact { unsigned time; Cause cause; Id episode,move; bool ranged; Decision expected; };
    static constexpr std::array<Contact,6> cases{{
        {1120,Cause::Ordinary,21,swing,false,Decision::Dodge},
        { 940,Cause::Ordinary,21,swing,false,Decision::Apply},
        {1460,Cause::Ordinary,22,swing,false,Decision::Apply},
        {1660,Cause::Grab,23,hold,false,Decision::NativeGrab},
        {1780,Cause::Other,0,0,false,Decision::NativeGrab},
        {1110,Cause::Other,0,0,true,Decision::Other}}};
    std::array<bool,cases.size()> received{};
    bool queued{};
    unsigned mirrored{},native{},health{100};

    void Offer(const nr_enemy::Link& link,const nr_enemy::View& view,Id now){
        namespace en=standalone::enemies;
        if(queued||(en::channel.PeerCapabilities()&nr_enemy::CapHits)==0)return;
        for(const auto& c:cases){
            const nr_enemy::HitAttack attack{view.key.id,view.peerId,c.episode,c.move,c.time*1000u,c.cause};
            Check(en::channel.QueueHit(view.key.spawner,view.key.occurrence,5,now,c.cause==Cause::Grab,
                  &link,c.ranged,nullptr,attack),"host queued contact for the authenticated guest victim");
        }
        queued=true;
    }
    void Receive(const nr_enemy::View& view,const nr_enemy::Binding& npc,Id scope,Id now){
        namespace en=standalone::enemies;
        std::array<nr_enemy::Hit,32> inbound{};
        const auto nowUs=standalone::enemy_animation::Micros();
        const auto count=en::channel.DrainReadyHits(inbound,4,[&](nr_enemy::Hit& hit){
            return victim::Ready(hit,scope,now,nowUs);
        });
        for(unsigned i=0;i<count;++i){
            const auto& hit=inbound[i];
            const auto match=std::find_if(cases.begin(),cases.end(),[&](const Contact& c){
                return c.time*1000u==hit.attack.capturedUs;
            });
            Check(match!=cases.end(),"receiver recognized the original contact timestamp");
            const auto index=static_cast<std::size_t>(match-cases.begin());
            Check(!received[index]&&hit.serial&&hit.spawner==view.key.spawner&&hit.occurrence==view.key.occurrence&&
                  hit.attack.hostId==view.peerId&&hit.attack.guestId==view.key.id&&hit.attack.cause==match->cause&&
                  hit.attack.episode==match->episode&&hit.attack.move==match->move&&hit.ranged==match->ranged&&
                  hit.grab==(match->cause==Cause::Grab)&&hit.amount==5,
                  "reordered authenticated damage retained its participants, class, timing and amount exactly once");
            received[index]=true;
            const victim::Owner owner{scope,411,0x30100,27};
            const victim::Source source{view.peerId,view.key.id};
            // Express the recorded player timeline on the presentation clock selected by the production receiver.
            Check(hit.contactAt>match->time,"resolved contact belongs to the receiver clock");
            const Id base=hit.contactAt-match->time;
            auto stages=std::make_unique<victim::Stages>();
            const auto stage=[&](Id episode,Id move,unsigned time){
                const victim::Phase phase{scope,episode,move,view.key.spawner,source.host,source.guest,owner.id,
                    npc.actor,owner.body,npc.generation,owner.generation,view.key.occurrence,false};
                stages->Note(view.slot,phase,base+time,false);
            };
            stage(21,swing,850);stage(21,swing,1050);
            victim::Dodges dodges;
            dodges.Observe(owner,{dodge,owner.id,0,true},base+1070,*stages);
            dodges.Observe(owner,{0,0,0,true},base+1240,*stages);
            stage(22,swing,1380);stage(23,hold,1580);stage(24,escape,1760);
            const bool held=match->time==1660;
            const auto local=grab::ResolveNative(npc.actor,owner.body,[]{return true;},
                [&]{return grab::Action{0x30200,held?hold:escape};},[&]{return grab::Bodies{npc.actor,owner.body};});
            const bool nativeDamage=grab::Holds(local);
            const auto verdict=victim::Decide(hit,view.slot,owner,source,npc.actor,npc.generation,nativeDamage,*stages,dodges);
            Check(verdict.decision==match->expected,"signed damage respected guest dodge, clean swing, ranged hit and grab ownership");
            Check(en::SettlePlayerHit(verdict,[&]{++mirrored;health-=5;return true;}),"guest settled signed contact");
            if(nativeDamage){++native;health-=5;}
        }
    }
    bool Complete(bool guest)const{
        return guest?(std::all_of(received.begin(),received.end(),[](bool seen){return seen;})&&
                      mirrored==3&&native==1&&health==80):queued;
    }
    template<class Transmit> void Send(Id now,Transmit&& transmit){
        // Force both out-of-order and duplicate datagrams through the actual peer socket.
        std::vector<nr_enemy::Wire> hits;
        standalone::enemies::Send(now,[&](std::span<const std::uint8_t> bytes){
            nr_enemy::Packet packet;
            if(bytes.size()!=nr_enemy::WireBytes||!nr_enemy::Decode(bytes.first(nr_enemy::PayloadBytes),packet)||
                    packet.kind!=nr_enemy::Kind::Hit)return transmit(bytes);
            auto& copy=hits.emplace_back();std::copy(bytes.begin(),bytes.end(),copy.begin());return true;
        });
        for(auto it=hits.rbegin();it!=hits.rend();++it){
            Check(transmit(*it)&&transmit(*it),"loopback socket sent duplicated contact");
        }
    }
};
}
