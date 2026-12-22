// SPDX-License-Identifier: GPL-3.0-only
// Exercise the signed production channel with two different process scopes.
for(bool host:{false,true}){
    Pair p(sign);p.Ready();choice=moves[0];gr::enabled=true;
    auto& patient=host?p.host:p.guest;auto& helper=host?p.guest:p.host;
    auto exchange=[&](rescue::Seat& from,rescue::Seat& to){
        // Only the helper's capability advertisement reached its destination.
        gr::peerScope=&from==&patient?patient.room.generation:0;
        from.channel.Send(from.Time(p.at),sign,[&](rv::Bytes b){
            gr::peerScope=&to==&patient?patient.room.generation:0;
            Check(p.Read(to,b),"asymmetric capability packet rejected");return true;
        });
    };
    const auto run=[&](unsigned ms){
        while(ms){
            const auto step=(std::min)(ms,25u);p.at+=step;ms-=step;
            gr::peerScope=patient.room.generation;patient.Frame(p.at);
            gr::peerScope=0;helper.Frame(p.at);
            exchange(patient,helper);exchange(helper,patient);
        }
        gr::peerScope=patient.room.generation;
    };
    for(unsigned tier=0;tier<3;++tier){
        gr::peerScope=patient.room.generation;
        p.Knock(patient);const auto start=p.at;
        const unsigned window=rv::BleedWindow(tier);
        gr::Driver driver{},observer{};Api own{},remote{};
        // Keep the first 22 s clip below the playback limit. Later clips cross their bleed deadlines.
        const unsigned checkpoint=tier?window:20000u;
        const unsigned length=checkpoint+2000;
        own.duration=float(length)/1000.f;remote.duration=own.duration;
        Check(driver.Tick(own,patient.channel,patient.Time(p.at),0),"protected start");
        run(50);gr::peerScope=0;
        Check(observer.Tick(remote,helper.channel,helper.Time(p.at),0)&&remote.plays==3,"cue did not establish peer support");
        run(checkpoint-50);
        const auto state=patient.See(p.at);
        Check(state.localDown&&!state.terminal&&state.bleedRemainingMs==(std::min)(window+length-checkpoint,rv::InitialBleedMs)&&!state.patientOffer,
            "old deadline exhausted patient during presentation");
        run(25);
        Check(driver.Tick(own,patient.channel,patient.Time(p.at),0),"long pair cut at old deadline");
        if(!tier){
            // Release normally before dropping the helper's local sample.
            // Its cached signed cue has not yet received the owner's end.
            own.final=3;
            Check(!driver.Tick(own,patient.channel,patient.Time(p.at),0),"completed pair retained");
            helper.matched=false;helper.Frame(p.at);remote.refuse=2;
            Check(!observer.Tick(remote,helper.channel,helper.Time(p.at),0)&&observer.Cleaning(),"missing seat lost cleanup");
            helper.matched=true;helper.Frame(p.at);
            Check(!observer.Tick(remote,helper.channel,helper.Time(p.at),0)&&remote.stops==3&&!observer.Cleaning(),
                "one missing body sample restarted pair");
            run(100);
        }else if(tier==1){
            own.refuse=2;
            Check(!driver.Tick(own,patient.channel,patient.Time(p.at),0,End::Stun)&&driver.Cleaning(),"failed fade forgotten");
            own.successor=true;driver.Tick(own,patient.channel,patient.Time(p.at),0);
            Check(!own.stops&&!driver.Cleaning(),"faded successor with same clip");
        }else{
            run(11975u-window);
            Check(p.at==start+12000,"third pair duration");
            Check(patient.See(p.at).bleedRemainingMs==window&&patient.See(p.at).patientOffer,"tier missing at clip end");
            p.at+=125;patient.Frame(p.at);
            Check(patient.See(p.at).bleedRemainingMs==window-125,"late tick extended bound");
        }
        const auto released=patient.See(p.at);
        Check(released.bleedRemainingMs>=window-125&&!released.terminal,"full tier missing on release");
        driver.Tick(own,patient.channel,patient.Time(p.at),0);
        helper.held=false;run(350);helper.held=true;run(5500);
        const auto restoring=patient.See(p.at);
        Check(restoring.restorePending&&patient.channel.ConfirmRestore(patient.Time(p.at),state.localEpisode,state.binding)&&
            !patient.channel.ConfirmRestore(patient.Time(p.at),state.localEpisode,state.binding),"single revive after preview");
        helper.held=false;run(500);
    }
}
std::puts("PASS r559d all bleed tiers keep their rescue time through long pairs and restore once");
std::puts("PASS r559d signed capability loss, body gap, failed fade retry and same clip successor");
{
    for(bool host:{false,true})for(unsigned loss=0;loss<6;++loss){
        Pair p(sign),plain(sign);p.Ready();plain.Ready();
        auto& actor=host?p.host:p.guest;auto& baseline=host?plain.host:plain.guest;
        const auto now=[&]{return actor.Time(p.at);};
        gr::enabled=false;plain.Knock(baseline);
        gr::enabled=true;gr::peerScope=actor.room.generation;choice=moves[0];decisions=0;
        verified=loss!=0;p.Knock(actor);
        gr::Driver d{};Api api{};
        if(loss==0){
            Check(!decisions&&!d.Tick(api,actor.channel,now(),0)&&!api.plays&&actor.See(p.at).localDown,
                "unverified binding captured a move");
        }else{
            if(loss==1)verified=false;
            const bool running=d.Tick(api,actor.channel,now(),0);
            if(loss==1)Check(!running&&!api.plays,"binding lost before play");
            else Check(running&&api.plays==3,"verified start missing");
        }
        p.at+=125;plain.at+=125;
        if(loss==2){
            actor.channel.Disconnect(now());baseline.channel.Disconnect(baseline.Time(plain.at));
        }else if(loss==3){
            actor.matched=baseline.matched=false;actor.Frame(p.at);baseline.Frame(plain.at);
        }else if(loss==4)verified=false;
        else if(loss==5)gr::peerScope=0;
        Check(!d.Tick(api,actor.channel,now(),0)&&api.stops==(loss>=2?3u:0u),"loss retained a layer");
        const auto a=actor.See(p.at),b=baseline.See(plain.at);
        Check(a.localDown&&a.localEpisode==b.localEpisode&&a.detached==b.detached&&
              b.bleedRemainingMs==rv::InitialBleedMs-125&&
              a.bleedRemainingMs==(loss>=2?rv::InitialBleedMs:b.bleedRemainingMs),
              "loss changed the fixed deadline");
        verified=true;
        if(loss==3){actor.matched=true;actor.Frame(p.at);}
        gr::peerScope=actor.room.generation;
        Check(!d.Tick(api,actor.channel,now(),0),"read recovery restarted a stopped preview");
    }
}
std::puts("PASS r559d unverified binding declines and partner loss preserves the one fixed extension on both seats");
{
    using gr::Cleanup;    using gr::Cleanup;
    gr::Instance cursor{1,2,3,4,5,6,7,8,.1f},token{};
    bool complete=false,published=false,delay=false;
    unsigned plays{},stops{};
    auto scan=[&](bool& ok)->std::optional<gr::Instance>{
        ok=complete;return published?std::optional{cursor}:std::nullopt;
    };
    auto start=[&]{
        token={};
        return gr::StartRole(token,scan,[&](bool& sent){sent=true;++plays;published=!delay;return true;},
            [&]{++stops;return true;});
    };
    auto stop=[&](Id now){return gr::StopRole(token,now,scan,[&]{++stops;return true;});};
    Check(!start()&&!plays,"issued without a complete scan");
    complete=true;delay=true;
    Check(!start()&&plays==1&&stops==1&&!token.instance,"missing sampler did not cancel");
    Check(token.unconfirmed&&stop(0)==Cleanup::Absent,"unconfirmed submission lost");
    published=true;
    Check(stop(1)==Cleanup::Unresolved&&stops==1&&!token.instance,"adopted late publication");
    Check(start()&&token.borrowed&&plays==1&&stop(1)==Cleanup::Borrowed&&stops==1,"stock sampler adopted");
    published=false;delay=false;
    Check(start()&&!token.borrowed&&token.instance==cursor.instance,"confirmed issue declined");
    Check(stop(10)==Cleanup::Requested&&stop(50)==Cleanup::Requested&&stops==2,"bad stop dispatch");
    complete=false;Check(stop(120)==Cleanup::Retry&&stops==2,"faded an unverified sampler");
    complete=true;Check(stop(130)==Cleanup::Requested&&stops==3,"ineffective stop never retried");
    ++cursor.sampler;Check(stop(240)==Cleanup::Replaced&&stops==3,"faded same clip successor");
    published=false;Check(stop(250)==Cleanup::Gone,"verified disappearance missed");
    for(bool accepted:{false,true}){
        gr::Playback pending{};pending.seconds={2.f,3.f};pending.request.local=true;
        unsigned cancelled{};
        const auto failed=pending.Begin(300,0,[&](unsigned role,float){
            return gr::StartRole(pending.issued[role],scan,[&](bool& sent){sent=true;return accepted;},
                [&]{++cancelled;return false;});
        });
        Check(failed==End::Failed&&cancelled==2&&pending.mask==1&&pending.issued[0].unconfirmed,
            "failed cancellation discarded its stop path");
        struct Probe {
            decltype(scan)& sample;
            unsigned& attempts;
            Cleanup Fade(unsigned,const gr::Request&,gr::Instance& issued){
                return gr::StopRole(issued,400,sample,[&]{++attempts;return true;});
            }
        } probe{scan,cancelled};
        gr::Driver cleanup{};cleanup.play=pending;
        cleanup.play.request.cue.episode=13;
        rv::Channel noPatient;
        cleanup.Stop(probe,noPatient,300,End::Failed);
        Check(cleanup.Cleaning()&&cleanup.pending[0].last==Cleanup::Absent,"missing cancellation watch");
        published=true;cleanup.Clean(probe,400);
        Check(cleanup.Cleaning()&&cleanup.pending[0].last==Cleanup::Unresolved&&cancelled==2,
            "failed cancel faded a successor");
        published=false;cleanup.Clean(probe,410);
        Check(cleanup.pending[0].last==Cleanup::Absent,"disappearance not observed");
        cleanup.Clean(probe,750);
        Check(!cleanup.Cleaning()&&cancelled==2,"cleanup outlived bound");
    }
}
std::puts("PASS r559d verified issue, failed cancellation, delayed sampler and ineffective stop retry");
{
    namespace trace=standalone::rescue_trace;
    const bool tracingBefore=trace::enabled;trace::enabled=true;
    trace::Life life{10,11,12,13,14,15};
    const std::array<std::uint32_t,10> program{0x20003,1,0x60007,0,93,0,0,0x3f000000,0x20004,0};
    auto clip=[](Id asset){return asset+1;};
    const auto visible=trace::Contributing(program,clip);
    Check(visible.clip==94&&visible.phase==.5f&&!visible.uncertain&&
        trace::Contributing(std::span(program).first(8),clip).uncertain,"unverified draw promoted");
    trace::watch[0].store(life);
    const auto attempt=trace::BeginProgram(0);
    trace::graph[0].store({life,56,71,81,visible,attempt});
    const auto draw=[&]{
        const auto graph=trace::graph[0].load();
        const bool completed=trace::Completed(graph,0,life,56,81,71,71);
        trace::Draw(0,life,56,true,completed,graph.layer);return completed;
    };
    Check(draw(),"complete graph not recognized");
    trace::BeginProgram(0); // same frame and serials, no new output
    Check(!draw(),"failed rebuild credited an older pose");
    ++life.generation;trace::Draw(0,life,58,true,true,visible);
    trace::hits.Add({12,14,17,18,2,9,1,false});
    const auto json=trace::Status();
    Check(json.find("\"clip\":94")!=std::string::npos&&json.find("\"clip\":0")!=std::string::npos&&
        json.find("\"frame\":58")==std::string::npos&&json.find("\"attacker\":17")!=std::string::npos&&
        json.find("lookup")==std::string::npos,"plain trace fields");
    trace::watch[0].store({});trace::enabled=tracingBefore;
}
std::puts("PASS r559d existing hit and draw fields reject stale poses and failed same-frame rebuilds");
