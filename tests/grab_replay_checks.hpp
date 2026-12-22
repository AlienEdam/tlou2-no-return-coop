// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "revive_transport.hpp"
#include "../src/grab_replay.hpp"
#include "../src/coop_revive_performers.hpp"
#include <optional>
#include <vector>
#include "../src/rescue_trace.hpp"

namespace grab_replay_checks {
namespace gr=standalone::grab_replay;
namespace rescue=r249_revive_transport_tests;
using rescue::Check;
using gr::Id;
using gr::End;
inline gr::Move choice;
inline gr::Cast sample;
inline bool Sample(Id,bool,Id slot,Id,unsigned generation,gr::Cast& c){
    c=sample;c.playerSlot=slot;c.playerGeneration=generation;return c.move.Valid();
}
inline unsigned decisions{};
inline bool verified=true;
inline bool Binding(Id binding,Id scope,const standalone::coop_revive::LocalBody& local,Id){
    struct Handle {Id slot;unsigned generation;};
    struct Actor {Handle handle;Id id;};
    struct Seat {Actor actor;Id body,component;};
    struct Pair {Seat physical,partner;Id binding,version;bool detached;};
    Pair pair{{{{local.entry,local.generation},local.id},100,101},{{{55,8},42},102,103},binding,scope,false};
    if(!verified)pair.physical.component=0;
    return gr::VerifiedPair(pair,binding,scope,local);
}
inline bool Select(Id,bool,Id slot,Id,unsigned generation,gr::Cast& c){
    ++decisions;c={choice,slot,83,generation,93};return true;
}
struct Api {
    End interrupt{};
    unsigned plays{},stops{},final{},fail{},refuse{},attempts{};
    bool successor{};
    float duration=3.f;
    std::array<Id,2> shown{};
    const char* WaitRefusal(const gr::Request&,End&)const{return nullptr;}
    End Check(const gr::Request&,bool,bool){return interrupt;}
    bool OrdinarySource()const{return false;}
    bool Prepare(const gr::Request&,std::array<float,2>& durations,Id){durations={2.8f,duration};return true;}
    bool Play(unsigned i,const gr::Request& request,float phase,gr::Playback& playback,bool){
        auto& token=playback.issued[i];
        token.instance=i+10;token.sampler=i+20;
        rescue::Check(phase>=0.f&&phase<=1.f&&!(plays&(1u<<i)),"repeat play or invalid phase");
        if(fail==i+1)return false;
        shown[i]=request.cue.move.clips[i];plays|=1u<<i;return true;
    }
    std::optional<float> Phase(unsigned i,const gr::Request&,gr::Instance&){return final&(1u<<i)?std::optional<float>{1.f}:std::nullopt;}
    gr::Cleanup Fade(unsigned i,const gr::Request&,gr::Instance& token){
        ++attempts;
        if(refuse){--refuse;return gr::Cleanup::Retry;}
        if(!token.Same(i+10+(successor?1:0),i+20,0,0,.25f))return gr::Cleanup::Replaced;
        rescue::Check(!(stops&(1u<<i)),"duplicate fade");stops|=1u<<i;return gr::Cleanup::Gone;
    }
};
inline void Run(){
    namespace rv=standalone::coop_revive;
    // Hold back a producer through one full lap, then publish it late.
    const auto delayedSequence=gr::reserved.fetch_add(1)+1;
    Check(gr::written.load()<delayedSequence,"reservation published before its row");
    gr::Row row{};row.episode=998877;
    for(unsigned i=1;i<=gr::history.size();++i){
        row.sequence=gr::reserved.fetch_add(1)+1;gr::PublishRow(row);
    }
    row.sequence=delayedSequence;row.episode=998878;gr::PublishRow(row);
    Check(gr::written.load()==delayedSequence+gr::history.size()&&gr::Status().find("998878")==std::string::npos,
          "late producer replaced the newest row");
    const bool saved=gr::enabled;
    const auto oldScope=gr::peerScope.load();const auto old=gr::capture;
    const auto previousCheck=rv::canPresent;
    rv::canPresent=&Binding;
    gr::capture=&Select;
    const auto sign=[](rv::Bytes bytes){
        std::array<std::uint8_t,32> mac{};
        for(size_t i=0;i<bytes.size();++i)mac[i%32]=static_cast<std::uint8_t>(mac[i%32]*17+bytes[i]);
        return mac;
    };
    using Pair=rescue::Pair<decltype(sign)>;
    for(bool host:{false,true})for(bool disabled:{true,false}){
        Pair p(sign);p.Ready();
        auto& owner=host?p.host:p.guest;
        gr::enabled=!disabled;gr::peerScope=0;decisions=0;
        p.Knock(owner);p.Run(150);
        Check(!decisions&&owner.See(p.at).bleedRemainingMs==rv::InitialBleedMs-150,"off or legacy admission changed");
    }
    std::puts("PASS r559d disabled and legacy peers retain ordinary rescue packets and down timing");
    // Stock IDs from the synced-finisher attack group. This list is fixture data only.
    constexpr std::array<gr::Move,4> moves{{
        {7351526084272508116ULL,33,41,42,{15619632348320740927ULL,17115588826622919978ULL},1},
        {8083828409592569798ULL,34,43,44,{11386280692515484533ULL,7550877424118519227ULL},2},
        {5056237512961392902ULL,35,45,46,{17651010883266733988ULL,16926090903365978249ULL},3},
        {474117100996837243ULL,36,47,48,{12525704606263414568ULL,11444219214976238055ULL},4}
    }};
    for(bool host:{false,true})for(const auto& move:moves)
    for(auto why:{End::Complete,End::Stun,End::Kill,End::Replaced,End::Disconnect,End::Travel,End::Bound,End::Failed}){
        Pair p(sign);p.guest.room.generation=p.host.room.generation;p.Ready();choice=move;decisions=0;
        auto& patient=host?p.host:p.guest;auto& other=host?p.guest:p.host;
        const auto scope=patient.room.generation;
        gr::peerScope=scope;gr::enabled=true;
        gr::Driver first{},second{};Api local{},remote{};
        const auto tick=[&](gr::Driver& d,Api& api,rescue::Seat& seat,End reason=End::None){
            gr::peerScope=seat.room.generation;
            return d.Tick(api,seat.channel,seat.Time(p.at),10,reason);
        };
        std::vector<std::uint8_t> savedStart;
        const auto send=[&](rescue::Seat& src,rescue::Seat& dst){
            gr::peerScope=src.room.generation;
            src.channel.Send(src.Time(p.at),sign,[&](rv::Bytes b){
                if(b.size()>rv::WireSize&&savedStart.empty()&& &src==&patient){
                    savedStart.assign(b.begin(),b.end());
                    auto bad=savedStart;bad[rv::Payload]^=1;
                    Check(!p.Read(dst,bad),"unsigned clip accepted");
                }
                gr::peerScope=dst.room.generation;
                Check(p.Read(dst,b),"signed down heartbeat rejected");
            });
        };
        const auto run=[&](unsigned ms){
            while(ms){
                const auto part=(std::min)(ms,25u);ms-=part;p.at+=part;
                gr::peerScope=scope;patient.Frame(p.at);
                gr::peerScope=other.room.generation;other.Frame(p.at);
                send(patient,other);send(other,patient);
            }
        };
        gr::peerScope=scope;p.Knock(patient);
        const Id id=patient.See(p.at).localEpisode;
        Check(id&&decisions==1&&patient.See(p.at).localDown,"visual replaced the real injury");
        if(why==End::Failed)local.fail=2;
        const bool started=tick(first,local,patient);
        if(why==End::Failed){
            Check(!started&&local.stops==1&&patient.See(p.at).localDown,"partial failure retained a role");
            Check(gr::Status().find("\"role\":1,\"layer\":\"missing\"")!=std::string::npos,"missing role trace");
            Check(patient.See(p.at).patientOffer,"partial failure suppressed rescue");continue;
        }
        Check(started,"owner start");run(15);
        Check(!patient.channel.Down(patient.Time(p.at),patient.See(p.at).binding)&&decisions==1,"second zero duplicated down");
        Check(tick(second,remote,other)&&local.shown==choice.clips&&remote.shown==choice.clips,"peer roles differ");
        other.held=true;run(300);
        gr::peerScope=scope;
        Check(patient.See(p.at).bleedRemainingMs==rv::InitialBleedMs&&!patient.See(p.at).beingHelped&&
            !patient.See(p.at).patientOffer,"bleed or hold consumed during bite");
        if(why==End::Disconnect){
            patient.channel.Disconnect(patient.Time(p.at));other.channel.Disconnect(other.Time(p.at));
            Check(!tick(first,local,patient)&&!tick(second,remote,other)&&patient.See(p.at).detached,"detach kept playing");
            Check(patient.See(p.at).bleedRemainingMs==rv::InitialBleedMs,"disconnect removed the verified extension");
            patient.channel.SetCapable(true);other.channel.SetCapable(true);
        }else if(why==End::Kill||why==End::Stun||why==End::Replaced){
            remote.interrupt=why;
            Check(!tick(second,remote,other),"partner interrupt ignored");
            run(25);Check(!tick(first,local,patient),"partner interrupt not echoed");
        }else if(why==End::Travel){
            Check(!tick(first,local,patient,why),"travel continued");run(25);tick(second,remote,other);
        }else{
            // Rounded stock interval from melee-killed to the quiet request.
            run(2300);Check(tick(first,local,patient)&&tick(second,remote,other),"2.615 seconds became a timer");
            if(why==End::Complete){
                local.final=1;Check(tick(first,local,patient),"shorter role ended both");
                run(250);local.final=3;
            }else run(565);
            Check(!tick(first,local,patient),"presentation exceeded bound");
            run(50);Check(!tick(second,remote,other),"signed release ignored");
            gr::peerScope=other.room.generation;
            Check(p.Read(other,savedStart)&&!tick(second,remote,other),"stale START replayed");
        }
        Check(local.stops==3&&remote.stops==3,"missing paired cleanup");
        other.held=false;run(700);other.held=true;run(5500);
        gr::peerScope=scope;
        const auto down=patient.See(p.at);
        Check(down.restorePending&&down.localEpisode==id&&!down.terminal&&
            patient.channel.ConfirmRestore(patient.Time(p.at),id,down.binding),"same patient could not revive");
        run(300);Check(!patient.See(p.at).localDown&&!other.See(p.at).remoteDown,"revived episode left down");
    }
    #include "rescue_lifecycle.inl"
    gr::capture=&Sample;gr::enabled=true;
    for(bool host:{false,true})for(bool wall:{false,true})for(unsigned fault=0;fault<=13;++fault){
        Pair p(sign);p.Ready();
        auto& patient=host?p.host:p.guest;auto& other=host?p.guest:p.host;
        const Id scope=patient.room.generation;gr::peerScope=scope;
        const Id enemy=wall?8419388689906294947ULL:8419395286976064213ULL;
        const auto ordinal=static_cast<std::uint16_t>(wall?4:2);
        sample={{wall?8541143475342338523ULL:5996787383996192422ULL,8410816843716098218ULL,enemy,enemy,{},ordinal},
                0,83,0,wall?81281u:206089u,{wall?171798691840ULL:442381631488ULL,3,wall?32767u:0u},true};
        {
            standalone::injuries::Damage hit({"physical hit",wall?871u:2298u,enemy,enemy+(fault==1),sample.move.spawner,ordinal});
            p.Knock(patient);
        }
        const Id episode=patient.See(p.at).localEpisode;
        gr::Driver first{},second{};Api local{},remote{};
        auto tick=[&](End why=End::None){return first.Tick(local,patient.channel,patient.Time(p.at),0,why);};
        Check(episode&&patient.See(p.at).patientOffer&&!tick(),"struggle alone started a bite or took the offer");
        if(fault==9){
            Check(!patient.channel.CanStartRescueLine(true)&&patient.channel.CanStartRescueLine(false),
                  "bite wait blocks only the physical patient's new line");
            patient.channel.Send(patient.Time(p.at),sign,[&](rv::Bytes b){return p.Read(other,b);});
            Check(!patient.channel.StandingForRescue()&&!other.channel.StandingForRescue(),
                  "exact speech requires both the speaker and the listener standing");
            Check(!other.channel.CanStartRescueLine(false)&&other.channel.CanStartRescueLine(true),
                  "signed injury blocks only the observed patient's new line");
        }
        if(fault==0||fault==5||fault==9){
            const auto held=sample;
            sample.rosterBusy=true;sample.struggle=false;
            sample.move.spawner=sample.move.otherEnemy=0;
            ++p.at;
            Check(!tick()&&!local.plays&&patient.See(p.at).patientOffer,"busy roster took rescue");
            sample=held;
            if(!fault)Check(!tick()&&patient.See(p.at).patientOffer,"wait after busy read");
        }
        if(fault==10){other.held=true;p.Run(250);Check(patient.See(p.at).beingHelped,"setup lost rescue");}
        if(fault==11)Check(!tick(End::Paused),"paused setup");
        if(fault==12)patient.channel.Disconnect(patient.Time(p.at));
        p.at+=(fault==9?gr::AcquireMs:16)-(fault==0||fault==5||fault==9?1:0);
        sample.struggle=false;sample.move.action=moves[1].action;sample.move.clips=moves[1].clips;++sample.lineage.step;
        switch(fault){
            case 2:++sample.lineage.id;break;
            case 3:++sample.lineage.context;break;
            case 4:++sample.lineage.step;break;
            case 5:++sample.enemyGeneration;break;
            case 6:++sample.move.occurrence;break;
            case 7:++sample.move.otherEnemy;break;
            case 8:sample.move.clips[1]=0;break;
            case 13:verified=false;break;
        }
        if(fault){
            Check(!tick()&&!local.plays&&patient.See(p.at).localEpisode==episode,"unrelated or stale successor played");
            verified=true;
            if(fault!=10)Check(patient.See(p.at).bleedRemainingMs==rv::InitialBleedMs-(fault==9?gr::AcquireMs:16u),
                "refused successor extended deadline");
            continue;
        }
        Check(tick()&&first.play.deadline==patient.Time(p.at)+2984&&local.shown==moves[1].clips,"wrong successor or phase");
        patient.channel.Send(patient.Time(p.at),sign,[&](rv::Bytes b){return p.Read(other,b);});
        Check(second.Tick(remote,other.channel,other.Time(p.at),0)&&remote.shown==local.shown,"observer missed selected roles");
        Check(tick()&&!patient.See(p.at).patientOffer&&patient.See(p.at).localEpisode==episode,"successor restarted");
        Check(!tick(End::Kill),"interrupt retained bite");
        Check(!patient.channel.CanStartRescueLine(true)&&!other.channel.CanStartRescueLine(false),
              "no new help after bite while still down");
        p.at+=3100;
        Check(patient.See(p.at).bleedRemainingMs==rv::InitialBleedMs-116,"extension missing or repeated");
    }
    std::puts("PASS r623 S9 both seats block new rescue speech during bite wait and down, other speaker stays eligible");
    std::puts("PASS r587 wall and open grab successors on both seats, signed roles, one deadline and 52 refusal controls");
    std::puts("PASS r588 busy roster preserves the original grab deadline and rejects a foreign successor");
    namespace pose=standalone::coop_revive_play::performers;
    for(bool hold:{true,false}){
        rv::View v{};v.localDown=true;v.localEpisode=17;v.deferFall=hold;
        Check(pose::FirstDown(v,0)==!hold&&pose::PatientStandby(v,pose::Mode::Off,false)==!hold,
            "patient fall and prone disagreed");
        Check(!pose::FirstDown(v,17)&&!pose::PatientStandby(v,pose::Mode::Off,true),"fall repeated");
    }
    std::puts("PASS r616 physical fall and forced prone wait together without consuming first down");
    rv::canPresent=previousCheck;
    gr::capture=old;gr::enabled=saved;gr::peerScope=oldScope;
    std::puts("PASS r559d recorded clicker interval, shared struggle, runner stalker strikes and bloater clips on both seats");
    std::puts("PASS r559d signed start, tamper and stale rejection, independent ends, partial play and authored bound");
    std::puts("PASS r559d partner kill and stun, disconnect and rejoin, travel and same-episode revive");
}
}
