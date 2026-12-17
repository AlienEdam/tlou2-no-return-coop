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
        own.duration=tier==2?12.f:float(window)*.001f+2.f;remote.duration=own.duration;
        Check(driver.Tick(own,patient.channel,patient.Time(p.at),0),"protected start");
        run(50);gr::peerScope=0;
        Check(observer.Tick(remote,helper.channel,helper.Time(p.at),0)&&remote.plays==3,"cue did not establish peer support");
        run(window-50);
        const auto state=patient.See(p.at);
        Check(state.localDown&&!state.terminal&&state.bleedRemainingMs==window&&!state.patientOffer,
            "old deadline exhausted patient during presentation");
        run(25);
        Check(driver.Tick(own,patient.channel,patient.Time(p.at),0),"long pair cut at old deadline");
        if(!tier){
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
            run(150);
            p.at+=125;patient.Frame(p.at);
            Check(patient.See(p.at).bleedRemainingMs==window-95,"late tick extended bound");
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
std::puts("PASS r559 all bleed tiers cross the old deadline with a 12 second third pair and one restore");
std::puts("PASS r559 signed capability loss, body gap, failed fade retry and same clip successor");
{
    namespace hp=standalone::coop_revive_health;
    for(bool host:{false,true}){
        Pair p(sign);p.Ready();auto& patient=host?p.host:p.guest;
        gr::peerScope=patient.room.generation;choice=moves[0];
        const auto restoreSeal=rv::sealPatient;rv::sealPatient=&adapter::SealPatient;
        adapter::Bind(patient,p.at);
        p.Knock(patient);const auto injury=patient.See(p.at);
        const auto guard=[&](Id pool,hp::PatientWrite op){return adapter::PatientGuard(pool,patient.Time(p.at),op);};
        Check(guard(13,hp::PatientWrite::ActorDeath),"live seal not established");
        patient.channel.Disconnect(patient.Time(p.at));p.at+=16;adapter::missing=true;
        Check(patient.See(p.at).detached,"disconnect did not retain patient");
        for(auto op:{hp::PatientWrite::ActorDeath,hp::PatientWrite::Set,hp::PatientWrite::Debit,hp::PatientWrite::Prediction}){
            for(int i=0;i<2;++i)Check(guard(13,op),"detached zero escaped");
            ++adapter::live.generation;Check(!guard(13,op),"reused slot inherited patient");--adapter::live.generation;
        }
        Check(guard(14,hp::PatientWrite::Debit)&&guard(14,hp::PatientWrite::Set),"secondary zero escaped");
        adapter::livePrimary=15;Check(!guard(13,hp::PatientWrite::Set),"replaced HP inherited patient");adapter::livePrimary=13;
        adapter::missing=false;patient.room.generation++;p.Run(450);
        Check(patient.See(p.at).localEpisode==injury.localEpisode&&guard(13,hp::PatientWrite::Set),"lost patient on rebind");
        ++adapter::pair.place.node;Check(!guard(13,hp::PatientWrite::Set),"different card protected");--adapter::pair.place.node;
        adapter::closing=true;Check(!guard(13,hp::PatientWrite::Set),"closing patient protected");adapter::closing=false;
        patient.channel.CloseEncounter(7,3,patient.Time(p.at));p.at+=25;
        Check(!guard(13,hp::PatientWrite::Set),"closed encounter protected");
        Pair q(sign);q.Ready();auto& owner=host?q.host:q.guest;
        adapter::Bind(owner,q.at);adapter::missing=true;gr::peerScope=owner.room.generation;q.Knock(owner);
        End why{};Check(!owner.channel.Visual(owner.Time(q.at),why).cue.Active()&&owner.See(q.at).localDown,
            "preview started without proof");adapter::missing=false;rv::sealPatient=restoreSeal;adapter::coop_revive::channel.target=nullptr;
    }
}
std::puts("PASS r559 protected write guard survives disconnect and missing card and rejects replacement and close");
{
    namespace dc=standalone::death_choice;
    dc::Life life{10,11,12,13,14,15,16,0,0,17,0,true};
    const auto tracingBefore=dc::enabled;dc::enabled=true;
    dc::Scope hit(life,"hit");const auto root=dc::active.root;
    {dc::Scope nested(life,"debit");Check(dc::active.parent==root,"lost hit parent");life=dc::Arm(life,{32});}
    Check(root&&life.root==root&&dc::active.seq==root,"sequence chain lost");
    const auto queued=dc::active;
    dc::active={};
    {
        dc::Continuation resume(queued,life);
        Check(dc::Record(life,"worker").parent==queued.seq,"lost worker parent");
    }
    ++life.generation;
    {
        dc::Continuation stale(queued,life);
        Check(!dc::active.seq,"worker reused old generation");
    }
    --life.generation;dc::active=queued;
    dc::echo.store({0,0,life.run,life.encounter,45,57,true});
    const auto mapped=dc::Record(life,"clock");
    Check(mapped.sent==45&&mapped.arrival==57,"clock receipt lost");
    dc::echo.store({0,0,life.run,life.encounter+1,52,68,true});
    Check(!dc::Record(life,"wrong-room").sent,"clock crossed room");
    dc::echo.store({});
    const std::array<std::uint32_t,10> program{0x20003,1,0x60007,0,93,0,0,0x3f000000,0x20004,0};
    auto clip=[](Id asset){return asset+1;};
    const auto visible=dc::Contributing(program,clip);
    Check(visible.clip==94&&visible.phase==.5f&&!visible.uncertain&&
        dc::Contributing(std::span(program).first(8),clip).uncertain,"unverified draw promoted");
    dc::watch[0].store({});dc::enabled=tracingBefore;
}
std::puts("PASS r559 nested death decision sequence and resolved draw graph reject incomplete output");
