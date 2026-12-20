// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay_checks.hpp"

namespace standing_bite_tests {
namespace gr=standalone::grab_replay;
namespace rv=standalone::coop_revive;
namespace bite=standalone::deadly_bite;
namespace sim=grab_replay_checks;
using sim::Check;
inline void Run(){
    const auto sign=[](rv::Bytes bytes){
        std::array<std::uint8_t,32> mac{};
        for(size_t i=0;i<bytes.size();++i)mac[i%32]=static_cast<std::uint8_t>(mac[i%32]*17+bytes[i]);
        return mac;
    };
    const bool enabled=gr::enabled,standing=gr::standingPlayback;
    const auto peer=gr::peerScope.load(),savedStandingPeer=gr::standingPeer.load();
    const auto capture=gr::capture;const auto bound=rv::canPresent;
    const auto sample=sim::sample;
    gr::capture=&sim::Sample;rv::canPresent=&sim::Binding;gr::enabled=true;
    for(bool host:{false,true})for(const auto& hold:bite::holds)for(int mode=0;mode<6;++mode){
        sim::rescue::Pair p(sign);p.guest.room.generation=p.host.room.generation;p.Ready();
        auto& v=host?p.host:p.guest;auto& h=host?p.guest:p.host;
        const auto scope=v.room.generation;
        gr::peerScope=scope;gr::standingPeer=mode==1?0:scope;gr::standingPlayback=mode!=2;
        auto& c=sim::sample;
        c={{hold.name,33,41,42,{},1},v.physical.entry,83,v.physical.generation,11,{12,3,1},true};
        c.patientAction=100;c.holderAction=200;c.patientGeneration=8;c.holderGeneration=9;c.patientBody=10;c.holderBody=20;
        gr::Request plan{};plan.local=true;plan.cast=c;plan.scope=scope;plan.binding=v.See(p.at).binding;
        plan.received=v.Time(p.at);plan.cue.move=c.move;plan.cue.move.action=gr::standingMove;
        plan.cue.move.clips=gr::standingClips;plan.cue.standing=true;
        plan.bite={hold.name,v.physical.id,0,0,c.playerGeneration,c.enemyGeneration,8,9,c.lineage,{2.03333354f,1.9f}};
        v.channel.PrepareBite(plan);
        if(mode==3)++c.patientGeneration;
        {
            const auto holder=mode==4?48u:41u;
            standalone::injuries::Damage hit({"physical hit",77,host?holder:42u,host?42u:holder,33,1,0,12.f});
            p.Knock(v);
        }
        rv::Buffer down{};std::vector<std::uint8_t> start;
        v.channel.Send(v.Time(p.at),sign,[&](rv::Bytes bytes){
            if(bytes.size()==rv::WireSize)std::copy(bytes.begin(),bytes.end(),down.begin());
            else start.assign(bytes.begin(),bytes.end());
        });
        rv::Packet ordinary{};
        Check(rv::Decode(down,ordinary)&&ordinary.offer&&!ordinary.visual.episode,"down must advertise help independently");
        const bool expected=hold.move==bite::standing&&(mode==0||mode==5);
        Check(expected==(start.size()==rv::BiteMessage::Size),"wrong holder, generation, hold or capability signed");
        if(!expected)continue;
        Check(!v.channel.Bite().Active(),"signed hit opened a stock death answer");
        gr::End why{};
        const auto local=v.channel.Visual(v.Time(p.at),why);
        Check(local.cue.standing&&local.bite.hit==77&&local.bite.at==v.Time(p.at),"decision changed after hit");
        auto bad=start;bad[bad.size()-rv::MacSize-1]^=1;
        Check(!p.Read(h,bad),"changed placement accepted");
        gr::standingPeer=0;Check(!p.Read(h,start),"mixed peer accepted animation");gr::standingPeer=scope;
        if(mode==5){
            v.channel.StopVisual(local,v.Time(p.at),gr::End::Failed);
            v.channel.Send(v.Time(p.at),sign,[&](rv::Bytes bytes){
                if(bytes.size()==rv::BiteMessage::Size)Check(p.Read(h,bytes),"early release rejected");
            });
        }
        Check(p.Read(h,start)&&!h.channel.Visual(h.Time(p.at),why).cue.episode,"animation created a down");
        Check(p.Read(h,down),"matching ordinary down rejected");
        const auto remote=h.channel.Visual(h.Time(p.at),why);
        if(mode==5){Check(!remote.cue.episode,"late start reopened released pair");continue;}
        Check(remote.bite==local.bite&&remote.cue.move==local.cue.move,"decision did not survive transport");
        p.at+=16;
        Check(p.Read(h,start)&&h.channel.Visual(h.Time(p.at),why).received==remote.received,"duplicate rebased playback");
        Check(v.See(p.at).bleedRemainingMs==rv::InitialBleedMs-16,"signing changed bleed time");
        Check(v.channel.StartVisual(local,v.Time(p.at),2034,false)&&
              v.See(p.at).bleedRemainingMs==rv::InitialBleedMs-16,"signed play alone changed bleed time");
        h.held=true;h.Frame(p.at);p.Transfer(h,v,true);v.Frame(p.at);
        Check(v.See(p.at).beingHelped&&!v.channel.Visual(v.Time(p.at),why).cue.episode,"accepted help left playback active");
        Check(p.Read(h,start)&&!h.channel.Visual(h.Time(p.at),why).cue.episode,"repeat interrupted help");
    }
    gr::capture=capture;rv::canPresent=bound;sim::sample=sample;
    gr::enabled=enabled;gr::standingPlayback=standing;gr::peerScope=peer;gr::standingPeer=savedStandingPeer;
    std::puts("PASS r699 both patients, signed decision before playback, separate offer, repeat and release order, mixed and off");
}
}
