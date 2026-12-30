#pragma once
#include "../src/knee_playback.hpp"
#include <fstream>

namespace knee_tests {
using namespace standalone;
namespace kr=knee_reaction;
namespace cr=clicker_reaction;
using U=std::uint64_t;
struct Hit {
    cr::Key key{{111,222,1,1},{77,0,987,111},1,false};
    float before=100,after=73;
    unsigned shooter=9,receiver=10,stun=2;
    U clip=41,local=42,first=100000,end{};
    float phase=.01f;
    unsigned flags=512,window=4400,requested{};
    bool human=true,occupied{};
};
struct Health {
    hits::Stamp stamp;
    float hp;
    unsigned writes{};
    hits::Observation Inspect(const hits::Event&,const hits::Progress&)const{
        return {hits::Health::Alive,stamp,2,hp,0,writes};
    }
    bool Issue(const hits::Event& e,const hits::Observation&,unsigned amount){
        Check(amount==e.amount,"single measured HP difference");
        ++writes;hp-=e.amount;return true;
    }
    bool Confirm(const hits::Event&,const hits::Observation&){return false;}
    host_wounds::Reading Read(const hits::Event&,hits::Stamp,bool=false)const{
        return {host_wounds::State::Alive,stamp,hp};
    }
    bool Lower(const hits::Event& e,const host_wounds::Reading&){
        ++writes;hp=e.health.after;return true;
    }
};
inline void Settle(const Hit& h,Health& health){
    hits::Event e{h.key.scope,h.key.serial,h.key.target,h.before-h.after,hits::Cause::MeasuredBullet};
    e.health={h.before,h.after};
    if(h.key.hostOrigin)e.hostContact={r41_wound_tests::pistol,e.amount};
    hits::Progress p{};hits::HostResolver resolver;
    for(unsigned i=0;i<2;++i){
        const auto result=h.key.hostOrigin?host_wounds::Settle(e,p,health):resolver.Step(e,p,health);
        Check(result==hits::Result::Applied&&p.victim==health.stamp&&health.writes==1&&health.hp==h.after,
              "applied receipt and repeat share one debit");
    }
}
struct Game {
    U now=1000,controller=7;
    bool unreadable{},free=true,live=true,held{},busy{},fail{},interrupt{},stopAtCall{},link=true;
    kr::Proof proof{0,0},reply{1,1};
    float phase{},played{};
    unsigned layers{},requests{},ends{},fades{},duration{};
    cr::Ledger* ledger{};
    const cr::Row* row{};
    U Now()const{return now;}
    U Frame()const{return now+1;}
    U Controller()const{return controller;}
    bool Free()const{return !unreadable&&live&&link&&free&&!held;}
    bool Current(kr::Step s,cr::NativeWindow* request=nullptr,U tick=0)const{
        return !busy&&ledger->KneeCurrent(*row,s,nullptr,request,tick);
    }
    kr::Proof Read()const{return proof;}
    std::optional<float> Phase()const{return phase;}
    float Seconds()const{return 5.f;}
    template<class Guard> bool Play(float at,Guard check){
        if(interrupt)held=true;
        if(!check())return false;
        ++layers;played=at;return true;
    }
    template<class Guard> std::int64_t Start(U ctl,const char*& answer,Guard check){
        if(stopAtCall)held=true;
        const auto window=check();
        if(!window.Valid())return 0;
        Check(ctl==controller&&window.flags==row->peer.window.flags&&Free(),"exact free controller and signed flags");
        ++requests;duration=window.milliseconds;
        if(fail)return 0;
        answer="fixture accepted";proof=reply;
        return 5300;
    }
    void End(const cr::Playback& p){if(live&&link&&controller==p.nativeController&&p.nativeDeadline==5300)++ends;}
    void Fade(){++fades;}
};
struct Replay {
    Hit h;
    Health health;
    std::unique_ptr<cr::Ledger> ledger=std::make_unique<cr::Ledger>();
    cr::Witness w{};
    Game game{};
    cr::Playback result{};
    double transit;
    unsigned ordinaryLayers{},ordinaryTimer{},ordinaryCalls{},layersAtTimer{};
    explicit Replay(Hit hit={},bool positive=true,double delay=70,bool rejoin=false):h(hit),health{{7,h.receiver,32,64},h.before},transit(delay){
        Settle(h,health);
        game.ledger=ledger.get();
        w.symbol=h.clip;w.onset=h.first?h.first-15:90000;w.firstTick=h.first;
        w.firstFrame=h.first?11:0;w.firstPhase=h.phase;w.generation=h.shooter;w.candidates=1;w.index=0;
        w.nativeStun=h.stun;w.firearmWitness=true;w.knee=positive&&h.stun==2;
        if(h.stun==2)w.window={h.flags,h.window};
        const auto host=!h.key.hostOrigin;
        cr::Sample selected{};selected.body=8;selected.symbol=h.local;selected.committed=h.local!=0;
        selected.candidates=1;selected.index=0;selected.onset=990;
        ledger->Wound(h.key,host,32,h.receiver,8,selected,0,990,true,true);
        ledger->Settled(h.key,true,0,host,health.stamp);
        Send(rejoin);
    }
    void Send(bool rejoin=false){
        const auto key=r41_wound_tests::PairKey();
        ++w.copyNumber;
        const auto packet=cr::Encode(key,h.key,w,true,w.firstTick+10,true,false);
        cr::Witness got;cr::Key k;
        Check(cr::Decode(key,packet,k,got,!rejoin,!rejoin)&&k==h.key&&got.knee==(w.knee&&!rejoin),"knee witness round trip");
        if(w.knee&&!rejoin){
            cr::Witness plain;
            Check(cr::Decode(key,packet,k,plain,true,false)&&!plain.knee&&plain.window.milliseconds==got.window.milliseconds,"in-flight knee remains an ordinary wound");
            auto damaged=packet;damaged[120]^=1;
            Check(!cr::Decode(key,damaged,k,got,true,true),"corrupt witness refused");
        }
        ledger->Peer(k,got,game.now,transit);
    }
    void Step(U tick,float phase=0.f){
        game.now=tick;game.phase=phase;
        ledger->Present(h.key.scope,tick,[&](const cr::Row& r){
            game.row=&r;
            const auto control=[&]{return cr::ControlRead{game.unreadable?cr::Control::Unreadable:game.free?cr::Control::Free:cr::Control::PhysicalPair};};
            auto lease=r.playback;
            cr::ApplyNativeStun(r,lease,tick,float(transit),control,[&](auto window){
                if(game.proof.general!=0||!game.live||!game.link)return;
                Check(ledger->ReserveNative(r)&&!ordinaryTimer,"one ordinary request");
                ordinaryTimer=window.milliseconds;layersAtTimer=game.layers;lease.nativeRequested=true;lease.nativeController=game.controller;
                lease.stunReceipt.tick=tick;lease.stunReceipt.requested=window;
                if(!game.fail){lease.nativeDeadline=5300;game.proof=game.reply;}
            });
            if(lease.nativeDeadline&&(r.peer.endTick||r.superseded||!game.live||!game.link)){game.End(lease);lease.nativeDeadline=0;}
            result=kr::Present(r,game,[&]{
                ++ordinaryCalls;
                if(r.KeepHostProjectileLayer()||lease.state>=cr::Presentation::Ended)return lease;
                r238_tests::Game old{r.key.target.guestId,r.peer.symbol};old.phase=phase;
                auto p=cr::PresentLayer(r,old.entity,tick,float(transit),old,[&]{return game.live&&game.link;},control,
                    [&]{return ledger->CanStart(r.key,r.peer.symbol,h.receiver);},[&]{return game.Frame();});
                p.nativeRequested=lease.nativeRequested;p.nativeDeadline=lease.nativeDeadline;
                ordinaryLayers+=old.starts;return p;
            },lease);
            game.row=nullptr;
            return result;
        });
        Check(health.hp==h.after&&health.writes==1,"replay never touches health");
    }
};
inline void Controls(bool shooterHost,bool human){
    Hit h;h.key.hostOrigin=shooterHost;h.human=human;
    h.key.target.spawner=human?77:88;h.before=human?100.f:70.f;h.after=human?73.f:46.f;
    // Exercise the extra request by placing the first check beyond ordinary admission.
    struct Extra:Replay {
        explicit Extra(Hit hit,double delay=70):Replay(hit,true,delay){}
        void Step(U tick,float phase=0.f){Replay::Step(tick+128,phase);}
    };
    for(unsigned test=0;test<17;++test){
        Extra r(h,test==5?0.:test==15?4400.:70.);auto& g=r.game;
        switch(test){
        case 0:g.busy=true;break;
        case 1:g.free=false;break;
        case 2:g.live=false;break;
        case 3:g.link=false;break;
        case 4:g.held=true;break;
        case 5:case 15:break;
        case 6:g.interrupt=true;break;
        case 7:g.stopAtCall=true;break;
        case 8:g.fail=true;break;
        case 9:g.reply={1,0};break;
        case 10:g.reply={0,1};break;
        case 11:g.reply={1,-1};break;
        case 12:g.proof={1,1};break;
        case 13:g.proof={0,-1};break;
        case 14:g.reply={0,0};break;
        case 16:g.proof={1,0};break;
        }
        r.Step(1000,test==12?.005f:0.f);r.Send();r.Step(1016,.1f);r.Step(1142,.15f);
        Check(g.layers<=1&&g.requests<=1,"single attempt");
        if(test==12)Check(!g.layers&&!g.requests&&r.result.knee.confirmed,"adopt local knee without restarting");
        else if(test==8)Check(g.requests==1&&!r.result.knee.confirmed&&!g.ends,"stock decline does not retry");
        else if((test>=9&&test<=11)||test==14)
            Check(!r.result.knee.confirmed&&g.ends==unsigned(test!=11)&&g.requests==1,"unreadable knee waits, acceptance alone never establishes knee");
        else Check(!g.requests&&!r.result.knee.confirmed,"late, busy, dead, changed, held or unclear refusal");
    }
    for(unsigned test=0;test<9;++test){
        Extra r(h);auto& g=r.game;
        r.Step(1000);r.Send();r.Step(1016,.1f);r.Step(1048,.13f);
        Check(g.layers==1&&g.requests==1&&g.duration==4176&&r.result.knee.confirmed==1144&&
              r.result.knee.through==5320&&std::abs(g.played-.0516f)<.0001f,"one age-adjusted layer and remaining time");
        switch(test){
        case 0:g.held=true;break;
        case 1:g.live=false;break;
        case 2:g.free=false;break;
        case 3:g.controller++;break;
        case 4:r.w.endTick=r.w.firstTick+120;r.Send();break;
        case 5:g.proof={0,0};break;
        case 6:{auto later=h.key;++later.serial;r.ledger->Wound(later,!shooterHost,32,h.receiver,8,{},0,1050,true,true);break;}
        case 7:g.link=false;break;
        case 8:break;
        }
        r.Step(test==8?5320:1060,.14f);
        Check(r.result.state==cr::Presentation::Ended&&!r.result.nativeDeadline&&g.layers==1&&g.requests==1&&
              g.ends==unsigned(test!=1&&test!=3&&test!=7),"stop on hold, death, move, replacement, END, lost proof or expiry");
        if(test==0||test==2||test==6)Check(!g.fades,"do not fade over a competing action");
    }
    Extra delayed(h);delayed.game.reply={0,0};delayed.Step(1000);delayed.Step(1016,.1f);
    delayed.game.proof={1,1};delayed.Step(1048,.12f);
    Check(delayed.result.knee.confirmed==1176&&delayed.game.requests==1,"allow delayed local confirmation without another call");
    Extra missing(h);
    for(U tick=1000;tick<=1160;tick+=16){
        missing.Step(tick);
        Check(!missing.result.WatchDraw()&&!missing.game.requests,"phase zero never owns a draw or requests stun");
    }
    missing.game.proof={1,0};missing.Step(1200);missing.game.proof={0,0};missing.Step(1220,.12f);
    Check(missing.game.layers==1&&!missing.game.requests&&!missing.ordinaryCalls,"no restart after a local stun clears");
    Replay slow(h,true,150);slow.Step(1600);slow.Step(1616,.2f);
    Check(slow.game.duration==h.window-776&&slow.result.WatchDraw(),"delayed service pays queue, transit and wait once");
    Extra paused(h);paused.game.reply={0,0};paused.Step(1000);paused.Step(1016,.1f);paused.game.proof={1,1};paused.Step(1142,.14f);
    Check(!paused.result.knee.confirmed&&paused.game.ends==1,"late first confirmation cannot revive the request");
    Check(kr::HoldAllows(false,false,!human)==!human&&!kr::HoldAllows(true,true,!human),"only infected allow unknown holds");
    if(!shooterHost){
        // A guest's knee shot that this PC answered with another flinch: the stun is asked for
        // before our layer, because the stock game refuses it once the layer plays.
        Replay first(h);first.Step(1016);first.Step(1032,.1f);
        Check(h.local!=h.clip&&first.ordinaryTimer&&!first.layersAtTimer&&first.game.layers==1&&!first.game.requests&&
              first.result.nativeDeadline==5300&&first.result.knee.confirmed==1032,"stun before the layer");
        first.w.endTick=first.w.firstTick+400;first.Send();first.Step(1048,.12f);
        Check(first.game.ends==1&&!first.result.nativeDeadline,"the shooter's end still ends it");
        Replay refused(h);refused.game.fail=true;refused.Step(1016);refused.Step(1032,.1f);
        Check(refused.ordinaryTimer&&!refused.game.requests&&!refused.result.nativeDeadline,"one refusal, no second request");
        Replay prior(h);
        prior.ledger->Evaluate(h.key.scope,995,4,[](const cr::Row&,bool& end,unsigned& stun){
            end=true;stun=2;return std::optional<float>(.01f);
        });
        prior.Step(1016);prior.Step(1032,.1f);
        Check(prior.ordinaryCalls&&!prior.game.requests&&!prior.ordinaryTimer&&!prior.game.layers,"cleared host stun cannot restart");
        auto match=h;match.local=h.clip;match.window=4496;Replay late(match,true,17);late.Step(1016);
        late.ledger->Evaluate(h.key.scope,1032,5,[](const cr::Row&,bool&,unsigned& stun){stun=1;return std::optional<float>(.005f);});
        late.Step(1032,.005f);late.game.proof={1,-1};late.Step(1048,.01f);
        Check(late.ordinaryTimer==4437&&!late.game.requests&&!late.game.layers&&!late.game.ends&&late.result.knee.confirmed==1032,
              "matching host clip keeps ordinary request and waits through unreadable knee");
    }else for(int failure=0;failure<5;++failure){
        auto shot=h;shot.window=failure==4?4496:4506;Replay fallback(shot,true,failure==4?17:150);
        if(failure==4){
            fallback.game.now=1040;fallback.w.knee=false;fallback.w.withdrawn=true;fallback.Send();fallback.Step(1124);
            Check(fallback.ordinaryLayers==1&&!fallback.ordinaryTimer&&!fallback.game.layers,"withdrawal before first request leaves only ordinary animation");continue;
        }
        auto& g=fallback.game;g.busy=failure==0;g.held=failure==1;g.interrupt=failure==2;
        if(failure==3)g.reply={1,-1};
        fallback.Step(1016);g.busy=g.held=false;g.proof={0,0};fallback.Step(1032,.1f);
        Check(fallback.ordinaryLayers==unsigned(failure!=3)&&fallback.ordinaryTimer==4330&&!g.layers&&!g.requests,"refusal keeps ordinary wound and timer");
    }
    if(shooterHost){
        h.window=4496;Replay shot(h,true,17);shot.Step(1112);
        shot.game.now=1120;shot.w.knee=false;shot.w.withdrawn=true;shot.Send();shot.Step(1128,.1f);
        Check(shot.game.layers==1&&!shot.ordinaryLayers&&shot.ordinaryTimer==4357,"withdrawal keeps the first deadline");
        Replay active(h,true,17);active.Step(1016);active.Step(1032,.1f);
        active.game.unreadable=true;active.Step(1048,.12f);
        Check(active.ordinaryTimer==4453&&active.result.nativeDeadline==5300&&!active.game.ends&&
              !active.game.requests&&active.game.layers==1,"missing action leaves the first timer intact");
        Replay race(h,true,17,true);
        race.ledger->Present(h.key.scope,1085,[&](const cr::Row& r){
            auto p=r.playback;p.state=cr::Presentation::Yielded;p.lastControl.kind=cr::Control::PhysicalPair;
            race.game.now=1085;race.Send();return p;
        });
        race.Step(1101);Check(race.ordinaryTimer==4368&&race.ordinaryLayers==1,"older pair refusal cannot erase a signed retry");
        Replay retry(h,true,17,true);retry.game.unreadable=true;retry.Step(1080);
        Check(!retry.ordinaryLayers&&!retry.ordinaryTimer,"unreadable action blocks issue");
        retry.game.now=1085;retry.Send();retry.game.unreadable=false;retry.Step(1096);retry.Step(1112,.1f);
        Check(retry.ordinaryLayers==1&&!retry.game.layers&&retry.ordinaryTimer==4373,"signed retry rechecks the unplayed wound");
        Replay played(h,true,17,true);played.Step(1072);played.game.free=false;played.Step(1080,.01f);
        played.game.now=1085;played.Send();played.game.free=true;played.Step(1096,.02f);played.Step(1112,.03f);
        Check(played.ordinaryLayers==1&&played.ordinaryTimer==4373&&!played.game.requests,"recheck timer after pair without replay");
        Replay ended(h,true,17,true);ended.Step(1080);ended.Step(1096,.1f);ended.Step(1144);
        Check(ended.result.state==cr::Presentation::Ended&&!ended.ordinaryTimer,"local phase lost before signed retry");
        ended.game.now=1170;ended.Send();ended.Step(1176);ended.game.now=1255;ended.Send();ended.Step(1272);
        Check(ended.ordinaryTimer==4293&&ended.result.stunReceipt.tick==1176&&ended.result.exit==1144&&
              ended.ordinaryLayers==1&&!ended.game.layers&&!ended.game.requests,"one late timer without replay");
        Replay gap(h,true,17,true);gap.Step(1016);gap.game.now=1085;gap.Send();gap.Step(1112,.1f);gap.Step(1128,.2f);
        Check(gap.ordinaryLayers==1&&!gap.game.layers&&gap.ordinaryTimer==4357,"a retry keeps the original deadline");
    }
    for(bool distant:{false,true}){
        grab_choice::Offer stock{};stock.pass.range.reached=true;stock.pass.range.limit=2.5f;
        stock.pass.range.observed=distant?4.f:1.f;stock.pass.facing.reached=!distant;
        stock.pass.facing.limit=.5f;stock.pass.facing.observed=1.f;
        auto before=stock;
        Replay r(h);r.Step(1000);r.Step(1020,.11f);
        Check(r.result.knee.confirmed&&stock.Same(before)&&!stock.labels&&!stock.hadHandle&&
              grab_choice::Offer::Rejected(distant?stock.pass.range:stock.pass.facing)==1,
              "out of reach and facing away remain stock decisions");
    }
}
inline void QueueAndSwitch(bool host){
    namespace m=standalone::r97_melee;
    using Bytes=standalone::bystander::Bytes;
    using Packet=std::vector<std::uint8_t>;
    nr_enemy::Link a{11,22,3,4,1000,true,host,true},b=a;b.host=!host;
    nr_enemy::Signer signer{r41_wound_tests::PairKey()};
    auto sign=[&](Bytes x){return signer.Mac(x);};
    auto verify=[&](Bytes x,Bytes tag){const auto mac=sign(x);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    m::Messages tx(true),rx(true);
    U tick=1000,remote=31;bool drop=true;Packet stale;
    auto send=[&](Bytes x){return (drop&&x[6]==0xfc)||rx.Receive(x,b,remote,tick,verify);};
    auto back=[&](Bytes x){if(remote==31&&x[6]==0xfc)stale.assign(x.begin(),x.end());return tx.Receive(x,a,31,tick,verify);};
    auto offer=[&](bool forward,U now){
        tick=a.at=b.at=now;
        if(forward)tx.Send(a,31,tick,sign,send,true,true,true,true,true,true,true,true,true,true);
        else rx.Send(b,remote,tick,sign,back,true,true,true,true,true,true,true,true,true,true);
    };
    Hit shot;shot.key.hostOrigin=host;Replay sample(shot);
    const auto key=r41_wound_tests::PairKey();
    auto readable=[&]{
        Check(!tx.SupportsKnee(31)&&!rx.SupportsKnee(remote)&&tx.SupportsSignedStun(31)&&rx.SupportsSignedStun(remote),"no stale agreement");
        for(U t=600;t<=1195;t+=85){
            cr::Key k;cr::Witness w;
            auto packet=cr::Encode(key,shot.key,sample.w,true,sample.w.firstTick+t-600,tx.SupportsKnee(31));
            Check(packet[3]=='3'&&cr::Decode(key,packet,k,w,true,rx.SupportsKnee(remote,false))&&!w.knee,"lost offer remains readable");
        }
    };
    offer(true,1000);offer(false,1000);readable();
    nr_enemy::View v{};v.key={3,4,1,runner_swing::Spawner,7001,0};v.peerId=7002;
    auto move=m::ActionOf(v,a,runner_strike_frame_tests::windup,true,false);
    const hits::Target target{move.spawner,move.ordinal,move.guestId,move.hostId};
    Check(tx.Publish(31,1000,move)!=0&&tx.WoundConflict(31,1000,target),"queued sender stage veto");
    tx.Send(a,31,1000,sign,send);
    m::Move read{};
    Check(rx.WoundConflict(31,1515,target)&&rx.Take(31,1500,read)&&read.name==move.name&&
          !rx.WoundConflict(31,1515,target),"515 ms guard cannot retire the 500 ms consumer's stage");
    drop=false;offer(true,3000);offer(false,3000);
    Check(tx.SupportsKnee(31)&&rx.SupportsKnee(31)&&!rx.SupportsKnee(32),"both echoes required");
    Check(tx.SupportsLeg(31)&&rx.SupportsLeg(31)&&!rx.SupportsLeg(32),"leg marker needs its own scoped offer");
    remote=33;drop=true;offer(false,9920);offer(true,10000);
    Check(!stale.empty()&&tx.Receive(stale,a,31,tick,verify),"deliver old acknowledgement after rejoin");
    readable();drop=false;offer(true,12000);offer(false,12000);
    Check(tx.SupportsKnee(31)&&rx.SupportsKnee(33),"fresh agreement restores knee");
    kr::enabled=false;
    m::Messages off(true);
    std::vector<Packet> packets;
    auto capture=[&](Bytes data){packets.emplace_back(data.begin(),data.end());return true;};
    off.Send(a,31,tick,sign,capture,true,true,true,true,true,true,true,true,true,true);
    Check(!packets.empty()&&!off.SupportsKnee(31)&&!tx.SupportsKnee(31),"INI off disables both directions");
    for(const auto& p:packets)Check(p.size()==72&&p[6]<=20,"no extra capability with the switch off");
    kr::enabled=true;
    m::Messages mixed(true);
    mixed.Send(b,31,tick,sign,back,true,true,true,true,true,true,true,true,true,true);
    for(const auto& p:packets)mixed.Receive(p,b,31,tick,verify);
    Check(!mixed.SupportsKnee(31)&&!mixed.SupportsLeg(31)&&mixed.SupportsSignedStun(31),"legacy peer keeps signed stun only");
}
inline void Source(bool host){
    Hit h;h.key.hostOrigin=host;
    auto ledger=std::make_unique<cr::Ledger>();
    cr::Sample s{8,7,6,5,990,1,0,true};
    ledger->Wound(h.key,host,32,h.shooter,8,s,0,995,true,true);
    ledger->Evaluate(h.key.scope,1000,12,[](const cr::Row&,bool&,unsigned& stun,cr::NativeWindow& w,bool& knee){
        stun=2;w={512,4500};knee=true;return std::optional<float>(.1f);
    });
    cr::Witness w;
    ledger->Pending(h.key.scope,1015,[&](const auto&,auto value){w=value;return true;},host);
    Check(w.knee&&w.firstTick==1000&&w.firstFrame==12,"only evaluated owner knee can be sent");
    auto key=r41_wound_tests::PairKey();
    const auto old=cr::Encode(key,h.key,w,true,1040,false);
    const auto upgraded=cr::Encode(key,h.key,w,true,1040,true);
    w.knee=false;
    Check(old==cr::Encode(key,h.key,w,true,1040,true)&&old[3]=='3'&&upgraded[3]=='5',"off keeps legacy witness bytes");
    cr::Key decoded{};cr::Witness got{};
    Check(cr::Decode(key,upgraded,decoded,got,true,true)&&got.window.milliseconds==4460&&got.sendAgeMs==40,
          "retransmit does not extend window");
    ledger->Evaluate(h.key.scope,1050,13,[](const cr::Row&,bool&){return std::optional<float>(.2f);});
    w={};ledger->Pending(h.key.scope,1050,[&](const auto&,auto value){w=value;return true;},host);
    Check(w.withdrawn&&w.copyNumber==2&&!w.knee&&!w.endTick&&w.firstTick==1000&&w.window.milliseconds==4500,"losing knee proof keeps the ordinary wound");
    auto next=h.key;++next.serial;
    ledger->Wound(next,host,32,h.shooter,8,{},0,1075,true,true);
    ledger->Pending(h.key.scope,1075,[&](const auto& k,const auto& value){if(k==h.key)got=value;return true;},host);
    Check(got.endTick==1075,"replacement publishes END for the previous gunshot");
    unsigned orders{};
    for(auto [out,back]:std::array<std::pair<int,int>,9>{{{15,15},{120,150},{130,150},{140,150},{149,150},{150,150},{150,180},{160,160},{200,200}}})
    for(int phase=0;phase<900;++phase)for(U wait:{0,16,32,64,109,110,124,125,126})for(unsigned send:{0,85,170,255,340,425}){
        const U receipt=30000+send+back;
        const kr::Budget budget{receipt,(out+back)*.5,{512,4496-send}};
        const auto left=budget.Remaining(receipt+wait+16);
        Check(left.Valid()&&left.milliseconds+send+wait+16+(out+back+1)/2==4496,"measured age paid once");++orders;
    }
    Check(orders==437400,"complete timing grid");
}

inline void GuestPresentation(){
    // The shooter has already started the stock wound. The returning host
    // stream is ordinary until a grab, so both workers need the same decision.
    const thrown_stun::Life life{10,8,987,9,32};
    enum Exit { Withdraw, SupportLost, End, Expire, Reenter, HostHit, MovedHit, Reuse };
    for(bool host:{false,true})for(bool first:{false,true})
    for(auto reason:{Withdraw,SupportLost,End,Expire,Reenter,HostHit,MovedHit,Reuse}){
        Hit h;h.key.hostOrigin=host;
        thrown_stun::GuestReactions frames;
        auto ledger=std::make_unique<cr::Ledger>(&frames.knees);
        const cr::Sample wound{8,7,6,5,990,1,0,true};
        ledger->Wound(h.key,host,32,9,8,wound,0,995,true,true);
        auto tick=[&](U frame,bool knee,bool support){
            const U now=frame==12&&reason==Expire?1096:1000+16*(frame-10);
            kr::GuestKnee guest{10};
            ledger->Evaluate(h.key.scope,now,frame,[&](const cr::Row& r,bool& ended,unsigned& stun,cr::NativeWindow& w,bool& sign){
                if(!r.local.firstTick){stun=2;w={512,96};}
                sign=knee&&support&&(!r.local.firstTick||r.local.knee);
                guest.Read(r,now,.1f,sign,[&]{return support;},[&](unsigned flags){return flags==512&&knee;});
                ended=frame==12&&reason==End;
                if(frame==12&&reason==Reenter){
                    auto next=h.key;++next.serial;
                    ledger->Wound(next,host,32,9,8,{8,7,66,55,now,1,0,true},0,now,true,true);
                }
                return std::optional<float>(.1f);
            },nullptr,guest);
            return frames.Holds(life,frame);
        };
        Check(tick(10,first,true)==(!host&&first),"guest knee only on a positive evaluated shot");
        Check(tick(11,true,true)==!host,"a later local knee can protect the same stock stun");
        Check(!frames.Holds({10,8,987,10,32},11)&&!frames.Holds({11,8,987,9,32},11)&&
              !frames.Holds({10,88,987,9,33},11),"no protection for a different life or scope");
        cr::Witness sent{};
        ledger->Pending(h.key.scope,1020,[&](const auto&,const auto& w){sent=w;return true;},host);
        Check(sent.knee==first&&sent.firstTick==1000&&sent.window.milliseconds==96,"late observation leaves the packet and timer alone");
        Check(frames.Holds(life,12)==!host&&!frames.Holds(life,13),"only an adjacent worker can borrow a current reaction");
        if(reason==HostHit||reason==MovedHit){
            auto next=h.key;next.hostOrigin=true;
            ledger->Wound(next,false,32,9,reason==MovedHit?88:8,{},0,1016,true,true);
            if(!host)Check(!frames.Holds(life,11)&&!frames.Holds({10,88,987,9,32},12),"a host hit cancels before the next job");
            if(reason==MovedHit)tick(12,true,true);
        }else if(reason==Reuse){
            frames.Observe(2,life,11);
            auto next=h.key;
            for(unsigned i=0;i<128;++i){++next.serial;++next.target.guestId;ledger->Settled(next);}
        }else Check(!tick(12,reason!=Withdraw,reason!=SupportLost),"negative read, exit or replacement clears grace");
        Check(!frames.knees.Holds(life,11)&&!frames.knees.Holds(life,12),"neither saved frame outlives its wound");
        if(reason==Reuse)Check(frames.Holds(life,12),"a physical throw still owns its adjacent frame");
    }
    cr::Row r{};r.shooterBullet=true;r.local.firstTick=1000;r.local.nativeStun=2;r.local.window={512,96};
    auto grant=[](const cr::Row& row,U now,std::optional<float> phase){
        kr::GuestKnee guest;
        guest.Read(row,now,phase,false,[]{return true;},[](unsigned){return true;});
        return guest.active;
    };
    Check(grant(r,1095,.4f)&&!grant(r,1096,.4f)&&!grant(r,999,.4f)&&!grant(r,1040,0.f)&&
          !grant(r,1040,1.f)&&!grant(r,1040,{}),"only a live advancing layer within its original window");
    for(unsigned i=0;i<9;++i){
        auto other=r;
        switch(i){
        case 0:other.shooterBullet=false;break;
        case 1:other.key.hostOrigin=true;break;
        case 2:other.local.thrownImpact=true;break;
        case 3:other.local.fromLayer=true;break;
        case 4:other.superseded=true;break;
        case 5:other.kneeWithdrawn=true;break;
        case 6:other.local.endTick=1030;break;
        case 7:other.local.nativeStun=1;break;
        case 8:other.local.window={};break;
        }
        Check(!grant(other,1040,.3f),"unrelated or ended reaction stays ordinary");
    }
    // The knee check says no throughout: only the headshot rule can grant these.
    constexpr U clicker=777;infected_archetype::registry.Begin(5);
    infected_archetype::registry.Observe(5,clicker,infected_archetype::Sid("infected-clicker"));
    auto bridge=[&](const cr::Row& row,U now,bool wound=true,std::optional<float> phase=.3f){
        kr::GuestKnee guest{10};
        guest.Read(row,now,phase,false,[]{return false;},[](unsigned){return false;},[&](unsigned flags){return flags==512&&wound;});
        return guest.active;
    };
    auto head=r;head.key.target.spawner=clicker;head.local.zone=0;head.local.window={512,6000};
    Check(bridge(head,1000)&&bridge(head,1749)&&!bridge(head,1750)&&!bridge(head,999),"a clicker headshot is held until the host can answer, never longer");
    Check(!bridge(head,1100,false)&&!bridge(head,1100,true,1.f)&&!bridge(head,1100,true,{}),"a stagger that stopped locally returns at once");
    for(unsigned i=0;i<8;++i){
        auto other=head;
        switch(i){
        case 0:other.key.target.spawner=1;break;
        case 1:other.local.zone=1;break;
        case 2:other.key.hostOrigin=true;break;
        case 3:other.superseded=true;break;
        case 4:other.local.endTick=1030;break;
        case 5:other.local.nativeStun=1;break;
        case 6:other.host=true;break;
        case 7:other.shooterBullet=false;break;
        }
        Check(!bridge(other,1040),"other enemies, body shots, host shots and ended stuns stay ordinary");
    }
    std::cout<<"PASS r815 guest clicker headshot staggers at once and waits at most 750 ms for the host\n";
    std::cout<<"PASS r708 guest knee owns ordinary movement and animation only during the verified local wound\n";
    std::cout<<"PASS r708 guest knee ends before same-tick host playback on fixed and moved bodies\n";
}
inline void Run(){
    GuestPresentation();
    for(bool host:{false,true}){
        QueueAndSwitch(host);Source(host);
        for(bool human:{false,true})Controls(host,human);
        hostage::Channel a,b;
        nr_enemy::Link l{11,22,1,1,1000,true,host,true},peer=l;peer.host=!host;
        hostage_tests::Connect(a,b,l,9,1000);
        const hostage::Life life{77,0,111,987};
        Check(b.WoundFree(9,1060,life)&&!b.WoundFree(10,1060,life)&&b.WoundFree(9,1350,life),"scope and stale echo");
        a.Sample(9,1060,life,7,1);peer.at=1061;
        Check(b.Receive(hostage_tests::Send(a,l,9,1060),peer,9,1061,hostage_tests::Verify)&&!b.WoundFree(9,1061,life),
              "shooter's signed hold vetoes before local binding");
    }
    std::cout<<"PASS r683 ordinary stun on first frame, missing action and late pair refusal\n";
    std::cout<<"PASS r677 unreadable action at 80 ms, one layer and original deadline after signed retry\n";
    std::cout<<"PASS r683 delayed host clip, unreadable knee and signed timer after a played layer yielded\n";
    std::cout<<"PASS r683 local phase loss at +144, one 4293 ms stun at +176 without replay\n";
    std::cout<<"PASS r677 ordinary deadline across late withdrawal and signed retry\n";
    std::cout<<"PASS r677 knee withdrawal, one-sided rejoin, lost reply and stale acknowledgement both ways\n";
    std::cout<<"PASS r677 ordinary fallback, lost offer, phase zero, prior stun and 437400 measured timing orders per direction\n";
    std::cout<<"PASS r677 human and runner both ways, one HP change, exact layer, late and busy cases, hold, death, replacement, facing and reach, local knee readback and expiry\n";
}
inline void Archive(const char* file){
    std::ifstream in(file);
    unsigned count{},measured{},simulated{},human{},stunned{};
    Hit h;
    auto& k=h.key;auto& t=k.target;auto& s=k.scope;
    while(in>>s.hostBoot>>s.guestBoot>>s.run>>s.encounter>>t.spawner>>t.occurrence>>t.hostId>>t.guestId>>k.hostOrigin>>k.serial>>
          h.human>>h.before>>h.after>>h.shooter>>h.receiver>>h.clip>>h.local>>h.stun>>h.first>>h.phase>>h.flags>>h.window>>h.requested>>h.end>>h.occupied){
        const auto saved=h;
        human+=unsigned(h.human);stunned+=unsigned(h.stun==2);
        for(bool reverse:{false,true}){
            h=saved;
            if(reverse){k.hostOrigin=!k.hostOrigin;std::swap(h.receiver,h.shooter);}
            Replay recorded(h,false);recorded.Step(1000);recorded.Step(1016,.1f);
            Check(!recorded.game.layers&&!recorded.game.requests,"archive lacks direct knee proof");
            ++count;
            if(h.stun!=2)continue;
            if(h.window)++measured;
            else{h.window=h.requested?h.requested:4000;h.flags=512;}
            Replay positive(h);positive.game.free=!h.occupied;
            positive.Step(1000);positive.Send();positive.Step(1016,.1f);positive.Step(1032,.15f);
            const auto requests=positive.game.requests+unsigned(positive.ordinaryTimer!=0);
            Check(requests==unsigned(!h.occupied)&&positive.game.layers==unsigned(!h.occupied)&&
                (h.occupied||(positive.ordinaryTimer?positive.ordinaryTimer==h.window-80:positive.game.duration==h.window-96)),"modeled knee follows the original action veto and budget");
            simulated+=requests;
        }
        h=saved;
    }
    Check(in.eof()&&count==24&&human==8&&stunned==8&&measured==6&&simulated==14,"complete two-way archive coverage");
    std::cout<<"PASS r677 all 12 archived nonlethal hits both ways, 24 single debits, 0 assumed knee answers, 14 matched simulated requests and 2 occupied refusals\n";
}
}
