// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay_checks.hpp"

namespace standing_bite_tests {
inline std::ostream* packets{};
namespace gr=standalone::grab_replay;
namespace rv=standalone::coop_revive;
namespace bite=standalone::deadly_bite;
namespace sim=grab_replay_checks;
using sim::Check;
inline void Run(){
    gr::Playback pair{};pair.request.local=true;pair.seconds={2.f,2.f};pair.mask=3;
    auto& role=pair.issued[0];role.instance=7;role.clip=11;role.command=42;role.started=16;
    Check(role.Owns(7,11,64)&&!role.Owns(8,11,64)&&!role.Owns(7,12,64)&&!role.Owns(7,11,15),"wrong pending layer");
    role.borrowed=true;
    Check(!role.Owns(7,11,64)&&pair.Begin(160,160,[](unsigned,float){return false;})==gr::End::None,
          "borrowed layer claimed or takeover resubmitted");
    std::puts("PASS r699 pending layer identity and takeover without a second command");
    pair.issued[1]=role;pair.issued[1].borrowed=false;
    pair.TakeOver({});
    Check(pair.takeover&&!role.retained&&pair.issued[1].retained&&pair.issued[1].Owns(7,11,160),
          "takeover changed layer ownership");
    std::puts("PASS r699 takeover retains only the locally issued role for cleanup");
    const auto sign=[](rv::Bytes bytes){
        std::array<std::uint8_t,32> mac{};
        for(size_t i=0;i<bytes.size();++i)mac[i%32]=static_cast<std::uint8_t>(mac[i%32]*17+bytes[i]);
        return mac;
    };
    const bool enabled=gr::enabled,standing=gr::standingPlayback,previousGate=bite::enabled;
    bite::enabled=true;
    const auto peer=gr::peerScope.load(),savedStandingPeer=gr::standingPeer.load();
    const auto capture=gr::capture;const auto bound=rv::canPresent;
    const auto sample=sim::sample;
    gr::capture=&sim::Sample;rv::canPresent=&sim::Binding;gr::enabled=true;
    for(bool host:{false,true})for(const auto& hold:bite::holds)for(int mode=0;mode<8;++mode){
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
        const auto time=v.Time(p.at);
        auto& gate=v.channel.Bite();
        Check(!v.channel.Fallback(time).cue.episode,"pending stock choice was displaced");
        if(hold.move==bite::standing&&mode>=6){
            Check(gate.Active(),"signing took the stock failure check");
            if(mode==7){
                auto t=gate.Read();
                Check(gate.Change(t,bite::Answered),"stock answer missing");
                gate.Refuse(t);
                Check(v.channel.Fallback(time).cue.standing,"refused attempt left no record");
            }
            const auto age=mode==6?16u:160u;
            p.at+=age;
            c.struggle=false;c.move=plan.cue.move;++c.lineage.step;
            const auto at=v.Time(p.at);
            gr::WaitCheck proof{};proof.request=v.channel.Waiting(at);
            gr::End why{};
            const auto stock=v.channel.Visual(at,why,gr::End::None,proof);
            Check(!stock.cue.standing&&stock.cast.successor&&stock.cue.move==plan.cue.move,
                  "signed preparation displaced stock");
            Check(v.channel.StartVisual(stock,at,2034)&&!v.channel.StartVisual(stock,at,2034)&&
                  !v.channel.Fallback(at).cue.episode,"stock did not own exactly one start");
            unsigned sent{};
            v.channel.Send(at,sign,[&](rv::Bytes data){
                Check(data.size()==rv::WireSize+gr::Extra&&p.Read(h,data),"stock packet changed");
                ++sent;
            });
            Check(sent==1&&!v.See(p.at).patientOffer&&v.See(p.at).bleedRemainingMs==rv::InitialBleedMs,
                  "stock start gained a second packet or lost time");
            const auto other=h.channel.Visual(h.Time(p.at),why);
            Check(!other.cue.standing&&other.cue.move==stock.cue.move,"observer lost stock");
            v.channel.StopVisual(stock,at,gr::End::Stun);
            Check(v.See(p.at+3008-age).bleedRemainingMs==rv::InitialBleedMs-974,"allowance repeated or revoked after stun");
            continue;
        }
        if(gate.Active()){
            auto t=gate.Read();
            Check(gate.Change(t,bite::Answered),"no stock answer");
            Check(!v.channel.Fallback(time).cue.episode,"a pending answer counted as a refusal");
            gate.Refuse(t);
        }
        rv::Buffer down{};std::vector<std::uint8_t> start;
        v.channel.Send(v.Time(p.at),sign,[&](rv::Bytes bytes){
            if(bytes.size()==rv::WireSize)std::copy(bytes.begin(),bytes.end(),down.begin());
            else start.assign(bytes.begin(),bytes.end());
        });
        if(packets){
            packets->write(reinterpret_cast<const char*>(down.data()),down.size());
            if(!start.empty())packets->write(reinterpret_cast<const char*>(start.data()),start.size());
        }
        rv::Packet ordinary{};
        Check(rv::Decode(down,ordinary)&&ordinary.offer&&!ordinary.visual.episode,"down must advertise help independently");
        const bool expected=hold.move==bite::standing&&(mode==0||mode==5);
        Check(expected==(start.size()==rv::BiteMessage::Size),"wrong holder, generation, hold or capability signed");
        if(!expected)continue;
        Check(gate.Refused(),"stock refusal lost");
        const auto local=v.channel.Fallback(v.Time(p.at));
        Check(local.cue.standing&&local.bite.hit==77&&local.bite.at==v.Time(p.at),"decision changed after hit");
        auto bad=start;bad[bad.size()-rv::MacSize-1]^=1;
        Check(!p.Read(h,bad),"changed placement accepted");
        gr::standingPeer=0;Check(!p.Read(h,start),"mixed peer accepted animation");gr::standingPeer=scope;
        if(mode==5){
            v.channel.StopVisual(local,v.Time(p.at),gr::End::Stun);
            p.at+=80;
            bool released{};
            v.channel.Send(v.Time(p.at),sign,[&](rv::Bytes bytes){
                if(bytes.size()==rv::BiteMessage::Size){
                    if(packets)packets->write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
                    released=p.Read(h,bytes);
                }
            });
            Check(released,"early release rejected");
        }
        Check(p.Read(h,start)&&!h.channel.Fallback(h.Time(p.at)).cue.episode,"animation created a down");
        Check(p.Read(h,down),"matching ordinary down rejected");
        const auto remote=h.channel.Fallback(h.Time(p.at));
        if(mode==5){Check(!remote.cue.episode,"late start reopened released pair");continue;}
        Check(remote.bite==local.bite&&remote.cue.move==local.cue.move,"decision did not survive transport");
        p.at+=16;
        Check(p.Read(h,start)&&h.channel.Fallback(h.Time(p.at)).received==remote.received,"duplicate rebased playback");
        Check(v.See(p.at).bleedRemainingMs==rv::InitialBleedMs-16,"signing changed bleed time");
        Check(!v.channel.StartVisual(local,v.Time(p.at),2034)&&
              v.See(p.at).bleedRemainingMs==rv::InitialBleedMs-16,"signed play alone changed bleed time");
        h.held=true;h.Frame(p.at);p.Transfer(h,v,true);v.Frame(p.at);
        Check(v.See(p.at).beingHelped&&!v.channel.Fallback(v.Time(p.at)).cue.episode,"accepted help left playback active");
        Check(p.Read(h,start)&&!h.channel.Fallback(h.Time(p.at)).cue.episode,"repeat interrupted help");
    }
    bite::enabled=previousGate;
    gr::capture=capture;rv::canPresent=bound;sim::sample=sample;
    gr::enabled=enabled;gr::standingPlayback=standing;gr::peerScope=peer;gr::standingPeer=savedStandingPeer;
    std::puts("PASS r699 stock priority on both seats, one allowance at 16 or 160 ms, no allowance on signed playback");
    std::puts("PASS r699 both patients, signed decision before playback, separate offer, repeat and release order, mixed and off");
}
}
