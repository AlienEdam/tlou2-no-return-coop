// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay_checks.hpp"
#include "../src/bite_down_quiet.hpp"
#include "../src/coop_revive_damage.hpp"
#include <algorithm>
#include <limits>

namespace bite_down_tests {
namespace b=standalone::bite_down;
namespace gr=standalone::grab_replay;
namespace rv=standalone::coop_revive;
namespace hp=standalone::coop_revive_health;
namespace bite=standalone::deadly_bite;
namespace sim=grab_replay_checks;
namespace poses=standalone::coop_revive_play::performers;
using sim::Check;
using gr::Id;
using gr::End;
inline constexpr auto sign=[](rv::Bytes bytes){
    std::array<std::uint8_t,32> mac{};
    for(size_t i=0;i<bytes.size();++i)mac[i%32]=static_cast<std::uint8_t>(mac[i%32]*17+bytes[i]);
    return mac;
};
struct Api:sim::Api {
    b::Frame sample{};
    b::Frame LocalBite(const gr::Request&)const{return sample;}
};
constexpr b::Frame layer{true,1001,1002,1003,1004,.25f,2.f};
using Seat=sim::rescue::Seat;
struct Trial {
    sim::rescue::Pair<decltype(sign)> p{sign};
    Seat& v;
    Seat& h;
    Id episode{},binding{},start{};
    int health=3;
    Api api{};
    gr::Driver driver{};
    gr::Cast& c=sim::sample;
    explicit Trial(bool host,bool negotiate=true):v(host?p.host:p.guest),h(host?p.guest:p.host){
        p.guest.room.generation=p.host.room.generation;p.Ready();
        gr::enabled=gr::standingPlayback=negotiate;
        gr::peerScope=gr::standingPeer=negotiate?v.room.generation:0;
        start=p.at;binding=v.See(start).binding;
        c={{bite::holds[0].name,33,41,42,{},1},v.physical.entry,83,v.physical.generation,11,{12,3,1},true};
        c.patientAction=100;c.holderAction=200;c.patientGeneration=8;c.holderGeneration=9;c.patientBody=10;c.holderBody=20;
    }
    void Select(Id move=gr::standingMove){
        ++c.lineage.step;c.struggle=false;c.move.action=move;c.victimAction=87;
        c.move.clips=gr::standingClips;
        ++c.patientAction;++c.holderAction;++c.patientGeneration;++c.holderGeneration;
    }
    void Injure(bool wrong=false){
        const bool host=v.room.link.host;
        const auto enemy=wrong?49u:41u;
        standalone::injuries::Damage hit({"physical hit",398,host?enemy:42u,host?42u:enemy,33,1,0,11.2f});
        const auto t=v.Time(p.at);
        Check(hp::HealthLoss({health,100,0,0,1,1},11.2f).candidate,"fixture must be lethal");
        Check(!v.channel.CoverNativeDeath(t,binding,[]{return false;})&&!v.See(p.at).localDown,
              "failed floor published an injury");
        Check(v.channel.CoverNativeDeath(t,binding,[&]{health=1;return true;}),"verified floor refused");
        const auto view=v.See(p.at);episode=view.localEpisode;
        Check(episode&&view.localDown&&view.patientOffer&&view.bleedRemainingMs==rv::InitialBleedMs&&!view.terminal&&
              !v.channel.Down(t,binding),"injury did not open exactly one ordinary rescue");
    }
    b::Issuer Source(bool holder=false)const{
        return {holder?c.holderAction:c.patientAction,holder?c.holderGeneration:c.patientGeneration,
                holder?c.move.action:c.victimAction,c.patientBody,c.playerSlot,c.enemySlot,c.playerGeneration,c.enemyGeneration};
    }
    bool Quiet()const{return v.channel.QuietBite(binding,episode,v.physical,Source());}
    bool Observe(b::Frame frame,End interrupt=End::None){
        api.sample=frame;
        auto view=v.See(p.at);
        const auto time=v.Time(p.at);
        Check(!driver.Tick(api,v.channel,time,10,interrupt)&&!api.plays&&!api.attempts&&!driver.play.mask,
              "local bite issued playback or cleanup");
        v.channel.PatientFall(view,time,v.physical);
        const bool wait=view.deferFall;
        Check(!wait||(!poses::FirstDown(view,0)&&!poses::PatientStandby(view,poses::Mode::Off,false)),
              "verified local finisher was displaced by a fall");
        auto twice=v.See(p.at);v.channel.PatientFall(twice,time,v.physical);
        Check(!twice.deferFall,"one VM observation postponed two falls");
        return wait;
    }
    void Notify(){
        unsigned sent{};
        v.channel.Send(v.Time(p.at),sign,[&](rv::Bytes data){
            rv::Packet packet{};
            Check(data.size()==rv::WireSize&&rv::Decode(data,packet)&&packet.offer&&!packet.visual.episode&&
                  packet.phase==rv::Phase::Down&&packet.episode==episode&&p.Read(h,data),"wrong down wire");
            ++sent;
        });
        End why{};
        Check(sent==1&&h.See(p.at).remoteDown&&h.See(p.at).canOffer&&!h.channel.Visual(h.Time(p.at),why).cue.episode&&
              !h.channel.Fallback(h.Time(p.at)).cue.episode,"partner waited for a second animation");
    }
};

// Independent event model. The only way to learn the successor is a
// selection read while the window remains open. The read precedes the
// layer scan. Losing the layer releases the pose but does not erase proof.
enum Event { Frame, Lost, Stun, Request, Command, Detach, Duplicate };
struct Model {
    bool known{},open=true,help{},offline{};
    bool Step(Event e){
        if(e==Detach){offline=true;help=false;open=false;}
        if(e==Request&&!offline){help=true;open=false;}
        if(e==Stun)open=false;
        if((e==Frame||e==Lost)&&open)known=true;
        if(e==Lost)open=false;
        return e==Frame&&open;
    }
};
inline void Schedules(){
    unsigned count{};
    for(bool host:{false,true})for(bool direct:{false,true}){
        std::array order{Frame,Lost,Stun,Request,Command,Detach,Duplicate};
        do{
            Trial t(host);
            if(direct)t.Select();
            t.Injure();t.Notify();
            if(!direct)t.Select();
            auto& p=t.p;auto& v=t.v;auto& h=t.h;
            ++p.at;h.held=true;h.Frame(p.at);
            rv::Buffer request{};unsigned sent{};
            h.channel.Send(h.Time(p.at),sign,[&](rv::Bytes bytes){
                rv::Packet packet{};
                Check(bytes.size()==request.size()&&rv::Decode(bytes,packet)&&packet.helpTarget==t.episode&&
                      packet.gesture,"fixture missing a help packet");
                std::copy(bytes.begin(),bytes.end(),request.begin());++sent;
            });
            Check(sent==1,"one helper request");
            Model model{direct};
            for(auto e:order){
                p.at+=8;const auto time=v.Time(p.at);
                const bool defer=model.Step(e);
                switch(e){
                case Frame:Check(t.Observe(layer)==defer,"model pose mismatch");break;
                case Lost:Check(!t.Observe({}),"lost sample held pose");break;
                case Stun:Check(!t.Observe(layer,End::Stun),"stun held pose");break;
                case Request:
                    Check(p.Read(v,request)!=model.offline,"wrong link authority");
                    v.channel.Tick(time,1.5f,false);break;
                case Command:
                    Check(t.Quiet()==model.known,"command claimed without exact issuer");
                    break;
                case Detach:v.channel.Disconnect(time);break;
                case Duplicate:
                    Check(!v.channel.Down(time,t.binding)&&hp::ClaimDown(v.channel,time,t.binding,true),
                          "duplicate reopened or dropped protection");
                    break;
                }
                const auto s=v.See(p.at);
                Check(s.localDown&&!s.terminal&&s.detached==model.offline&&s.beingHelped==model.help&&
                      s.localEpisode==t.episode&&s.binding==t.binding&&s.bleedRemainingMs==rv::InitialBleedMs-(p.at-t.start)&&
                      t.health==1&&t.Quiet()==model.known,"injury diverged from schedule model");
            }
            Check(!t.Observe(layer),"closed window reopened");
            ++count;
        }while(std::next_permutation(order.begin(),order.end()));
    }
    Check(count==20160,"incomplete event permutations");
    std::puts("PASS r755 20160 event schedules, both owners x direct or successor x all 7! orders against independent model");
}
inline void Clocks(){
    // The oracle uses integer quarter turns and known remaining lengths.
    // A 2 s clip starting on quarter q has (4-q)*500 ms left.
    constexpr unsigned times[]{0,16,449,450,1016,2016};
    unsigned total{};
    for(unsigned word=0;word<262144;++word){
        unsigned code=word,until=450,previous=0,identity=0;
        b::Clock clock{};bool expect=true,active=true;
        for(unsigned ms:times){
            const unsigned symbol=code%8;code/=8;
            // 0 empty, 1 read failed, 2-6 quarters 0..4, 7 another layer at 1/4.
            const unsigned q=symbol==7?1:symbol>=2?symbol-2:0;
            const unsigned which=symbol==7?2:1;
            if(ms>=until||symbol==1||symbol==6||(!symbol&&identity))expect=false;
            if(symbol>=2&&expect){
                if(identity&&(which!=identity||q<previous))expect=false;
                if(!identity)until=ms+(4-q)*500;
                identity=which;previous=q;
            }
            b::Frame f=layer;f.phase=float(q)/4.f;f.instance=which;
            if(symbol<2)f={symbol==0};
            active=active&&clock.Continue(f,ms,gr::AcquireMs,gr::MaxClipMs);
            Check(active==expect,"quarter clock model mismatch");
        }
        ++total;
    }
    for(int i=0;i<9;++i){
        auto bad=layer;b::Clock clock{};
        Check(clock.Continue(layer,15,450,30000),"first frame missing");
        switch(i){
        case 0:++bad.sampler;break;
        case 1:++bad.art;break;
        case 2:++bad.data;break;
        case 3:bad.phase=-.1f;break;
        case 4:bad.phase=std::numeric_limits<float>::quiet_NaN();break;
        case 5:bad.seconds=std::numeric_limits<float>::infinity();break;
        case 6:bad.seconds=3.f;break;
        case 7:bad.seconds=0.f;break;
        case 8:bad.seconds=31.f;break;
        }
        Check(!clock.Continue(bad,16,450,30000),"stale or invalid timing accepted");
    }
    Check(total==262144,"clock enumeration incomplete");
    std::puts("PASS r755 all 262144 six-sample clock histories against integer oracle, replacement and malformed timing");
}
inline Id issuing{};
inline void QuietCommands(){
    const auto saved=b::issuer;
    Check(b::quiet.Prepare(),"fiber storage not ready");
    b::issuer=[](){return issuing;};issuing=112;
    for(unsigned i=0;i<4;++i){
        const auto result=b::Command(i==1?2:3,i!=2,i==3?1:0,[&]()->Id{
            Check(b::IssuingAction(false,true)==(i?0:112)&&!b::IssuingAction(true,true)&&!b::IssuingAction(false,false),
                  "deferred, wrong origin, wrong shape or missing identity");
            ++issuing;Check(!b::IssuingAction(false,true),"cross-action command");--issuing;
            b::Command(0,false,0,[]{Check(!b::IssuingAction(false,true),"nested command leaked proof");return 0;});
            Check(b::IssuingAction(false,true)==(i?0:112),"nested return lost outer action");
            SetLastError(123);return 44;
        });
        Check(result==44&&GetLastError()==123&&!b::IssuingAction(false,true),"command contract or lifetime changed");
    }
    b::quiet.Close();b::issuer=saved;issuing=0;
    std::puts("PASS r755 synchronous quiet command shape, nesting, last error, wrong source and deferred delivery");
}
inline void Attribution(){
    for(bool host:{false,true}){
        Trial t(host);t.Select();
        standalone::injuries::Source source{"physical hit",398,host?41u:42u,host?42u:41u,33,1};
        Check(b::Attributed(t.c,source,host)&&!b::Attributed(t.c,source,!host),"seat attribution inverted");
        ++source.ordinal;Check(!b::Attributed(t.c,source,host),"other spawn claimed");
        for(const char* route:{"health set","debit","stock die"}){
            source={route};Check(b::Attributed(t.c,source,host),"direct stock down refused");
        }
        for(const char* route:{"fire","shambler gas","unattributed","physical hit"}){
            source={route};Check(!b::Attributed(t.c,source,host),"unrelated source claimed");
        }
        t.Injure();
        End end{};const auto time=t.v.Time(t.p.at);
        auto stale=t.v.channel.Visual(time,end);
        Check(stale.local&&!t.v.channel.StartVisual(stale,time,3000),"owner acquired extra time");
        ++stale.cast.holderGeneration;
        t.v.channel.LocalBite(stale,time,layer,End::None);
        auto view=t.v.See(t.p.at);t.v.channel.PatientFall(view,time,t.v.physical);
        Check(!view.deferFall,"changed action supplied a stale decision");
        t.v.channel.CloseEncounter(view.run,view.encounter,time);
        Check(!t.Quiet()&&!t.Observe(layer),"closed encounter retained proof");
    }
    std::puts("PASS r755 health source, seat and spawn attribution, stale action, encounter close and refused playback");
}
inline void Outcomes(){
    for(bool host:{false,true}){
        for(const auto& hold:bite::holds){
            Trial t(host,hold.move==bite::standing);
            t.c.move.action=hold.name;t.Injure();
            Check(t.v.channel.Bite().Active()&&!t.Quiet(),"unselected struggle treated as a quiet kill");
            t.p.at+=15;t.Select(hold.move);
            Check(t.Observe({true})&&t.Quiet(),"stock successor lost at 15 ms");
            t.Notify();t.p.at+=16;
            Check(t.Observe(layer),"verified native layer did not retain the pose");
            auto done=layer;done.phase=1.f;
            Check(!t.Observe(done)&&!t.Observe(layer)&&t.Quiet(),"completed layer restarted or lost proof");
        }
        for(auto why:{End::Kill,End::Owner,End::Travel,End::Paused,End::Held,End::Scene,End::Inactive}){
            Trial t(host);t.Select();t.Injure();
            Check(t.Observe(layer)&&!t.Observe(layer,why)&&!t.Observe(layer)&&t.Quiet(),"interrupt lost protection or restarted");
        }
        {
            Trial t(host);t.Injure();t.Select();t.p.at+=450;
            Check(!t.Observe(layer)&&!t.Quiet()&&t.v.See(t.p.at).localDown,"late selection acquired a patient");
        }
        {
            Trial t(host);t.Injure();t.Select();++t.c.lineage.step;
            Check(!t.Observe(layer)&&!t.Quiet(),"skipped lineage admitted");
        }
        {
            Trial t(host);t.Select();t.Injure(true);
            Check(!t.Observe(layer)&&!t.Quiet(),"different damaging enemy claimed the bite");
        }
        {
            Trial t(host,false);t.Select();t.Injure();
            auto& p=t.p;auto& v=t.v;
            const auto current=t.Source();
            Check(t.Quiet()&&v.channel.QuietBite(t.binding,t.episode,v.physical,t.Source(true)),"exact source lost");
            for(unsigned i=0;i<8;++i){
                auto bad=current;
                switch(i){
                case 0:++bad.action;break;
                case 1:++bad.generation;break;
                case 2:++bad.move;break;
                case 3:++bad.actor;break;
                case 4:++bad.patientSlot;break;
                case 5:++bad.enemySlot;break;
                case 6:++bad.patientGeneration;break;
                case 7:++bad.enemyGeneration;break;
                }
                Check(!v.channel.QuietBite(t.binding,t.episode,v.physical,bad),"foreign issuer claimed");
            }
            Check(!v.channel.QuietBite(t.binding+1,t.episode,v.physical,current)&&
                  !v.channel.QuietBite(t.binding,t.episode+1,v.physical,current)&&
                  !v.channel.QuietBite(t.binding,t.episode,t.h.physical,current),"foreign patient claimed");
            Check(t.Observe(layer),"unshared direct finisher missed");
            t.Notify();p.Run(1499);
            Check(t.Observe(layer),"shortened observed clock");
            p.Step(1);
            Check(!t.Observe(layer)&&v.See(p.at).bleedRemainingMs==rv::InitialBleedMs-1500,"stall extended measured deadline");
            p.Run(1232);Check(t.Quiet(),"late command outlived proof");
            t.h.held=true;p.Run(5400);
            const auto pending=v.See(p.at);
            Check(pending.restorePending&&pending.localEpisode==t.episode&&t.Quiet(),"help lost the protected patient");
            const auto restore=[&]{return v.channel.ApplyRestore(v.Time(p.at),t.episode,t.binding,[&]{
                t.health=hp::RestoredHealth(100);return true;
            });};
            Check(restore()&&!restore()&&t.health==40&&!t.Quiet(),"restore repeated or proof outlived the injury");
            p.Run(300);Check(!t.h.See(p.at).remoteDown,"partner retained restored body");
        }
        for(bool rejoin:{false,true}){
            Trial t(host);t.Select();t.Injure();t.Notify();Check(t.Observe(layer),"no initial layer");
            auto& p=t.p;auto& v=t.v;auto& h=t.h;
            v.channel.Disconnect(v.Time(p.at));h.channel.Disconnect(h.Time(p.at));
            p.at+=2732;
            Check(!t.Observe(layer)&&t.Quiet()&&v.See(p.at).bleedRemainingMs==rv::InitialBleedMs-2732,"detach lost owner or extended bleed");
            if(!rejoin){
                p.at=t.start+rv::InitialBleedMs;Check(!v.See(p.at).bleedRemainingMs,"detached deadline reset");
                p.at+=3500;Check(v.See(p.at).terminal&&!t.Quiet()&&!h.See(p.at).terminal,"detached terminal authority");
                continue;
            }
            v.channel.SetCapable(true);h.channel.SetCapable(true);p.Run(800);
            const auto rebound=v.See(p.at);
            Check(rebound.binding!=t.binding&&!t.Quiet()&&rebound.localEpisode==t.episode&&rebound.bleedRemainingMs==rv::InitialBleedMs-3532&&
                  v.channel.QuietBite(rebound.binding,t.episode,v.physical,t.Source()),"new link lost original patient");
            h.held=true;p.Run(5750);
            Check(v.channel.ConfirmRestore(v.Time(p.at),t.episode,rebound.binding),"rejoined helper could not revive");
        }
        for(bool both:{false,true}){
            Trial t(host);t.Select();t.Injure();Check(t.Observe(layer),"no local finisher");
            auto& p=t.p;
            if(both)p.Knock(t.h);
            else p.Run(rv::InitialBleedMs);
            p.dropCommit=2;p.dropReceipt=1;p.Run(1700);
            Check(t.v.See(p.at).terminal&&t.h.See(p.at).terminal&&!t.Quiet(),"terminal vote lost or quiet guard lingered");
        }
    }
    std::puts("PASS r755 six holds and direct selection, ordinary wire, no extra time, 40 HP restore, detach, rejoin, bleed and both down");
}
inline void Run(){
    const bool old=b::enabled,selected=gr::enabled,standing=gr::standingPlayback,gate=bite::enabled,verified=sim::verified;
    const auto scope=gr::peerScope.load(),other=gr::standingPeer.load();
    const auto capture=gr::capture;const auto bound=rv::canPresent;const auto sample=sim::sample;
    b::enabled=false;Check(b::LegacyPair(true)&&!b::LegacyPair(false),"legacy flag changed");
    b::enabled=true;Check(!b::LegacyPair(true),"two authorities for one bite");
    sim::verified=true;bite::enabled=true;gr::capture=&sim::Sample;rv::canPresent=&sim::Binding;
    Clocks();QuietCommands();Attribution();Outcomes();Schedules();
    gr::capture=capture;rv::canPresent=bound;sim::sample=sample;sim::verified=verified;
    gr::enabled=selected;gr::standingPlayback=standing;gr::peerScope=scope;gr::standingPeer=other;
    b::enabled=old;bite::enabled=gate;
}
}
