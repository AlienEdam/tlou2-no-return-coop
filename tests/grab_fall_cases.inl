// SPDX-License-Identifier: GPL-3.0-only
int main(int argc,char** argv){
    Check(argc==4,"seat hit outcome");
    const bool host=std::string_view(argv[1])=="host";
    owner::room.link.host=host;helper::room.link.host=!host;
    const U hit=std::stoull(argv[2]);
    const unsigned first=hit==605?15:0;
    const std::string_view mode=argv[3];
    namespace pose=owner::coop_revive_play;
    gr::enabled=true;gr::peerScope=1;
    helper::Frame();Run(850);
    fixtureStruggle=5996787383996192422ULL;
    pose::resident=mode=="fall";
    owner::Frame();owner::health=2;
    const U injury=clockMs;
    {
        injuries::Damage damage({"physical hit",hit,host?31u:45u,host?45u:31u,7,3,0,hit==605?2.5f:3.5f});
        Check(Write(0),"unprotected hit");
    }
    Step(first);
    const auto down=patient.Inspect(clockMs);
    Check(down.localDown&&down.patientOffer&&pose::offer&&pose::controls&&Write(0)&&
        down.bleedRemainingMs==rv::InitialBleedMs-first,"ordinary rescue changed");
    Check(!helper::coop_revive_play::prone&&!helper::coop_revive_play::p.fallEpisode,"observer assumed patient");
    Check(bool(pose::p.fallEpisode)==bool(CONTROL)&&pose::prone==unsigned(CONTROL&&!pose::resident)&&
        pose::qualifiedFalls==unsigned(CONTROL&&pose::resident),"early pose");
#if !CONTROL
    if(mode=="zero"||mode=="dead"||mode=="vitals"||mode=="death-read"||mode=="replacement"||
       mode=="local-stun"||mode=="guest-stun"||mode=="stun-read"||mode=="fact-read"||
       mode=="partner"||mode=="shared"||mode=="first-scan"||mode=="prepare"){
        const bool successor=mode=="first-scan"||mode=="prepare";
        Check(owner::health==1&&owner::lastVitals==110,"first living check missing");
        owner::lastVitals=0;
        owner::holdFault=mode;
        stockDeadNow=mode=="dead";
        if(mode=="zero")owner::health=0;
        if(mode=="replacement")owner::patientPool=120;
        if(mode=="partner")owner::missingPartner=true;
        if(mode=="shared")gr::peerScope=0;
        if(mode=="prepare")noAlignment=true;
        if(successor)fixtureStruggle=0;
        Step(16);
        const auto after=patient.Inspect(clockMs);
        Check(after.localDown&&after.localEpisode==down.localEpisode&&pose::prone==1&&
            pose::p.fallEpisode==down.localEpisode&&!pose::p.fallClip&&pose::controls>=2&&
            after.bleedRemainingMs==down.bleedRemainingMs-16&&!owner::plays&&!helper::plays,"ordinary down delayed");
        if(mode=="replacement")Check(owner::hp::Snapshot().physical.component==120&&
            owner::lastVitals==120&&owner::health==1,"replacement was not sampled");
        if(mode=="zero")Check(owner::lastVitals==110&&!owner::health,"zero health was changed");
        if(mode=="first-scan")Check(owner::firstScans==1,"missing failed first role scan");
        if(mode=="prepare")Check(owner::grab_replay::alignments==1,"preparation not attempted");
        if(!successor){
            Check(!patient.Waiting(clockMs).local,"wait still active");
            // Return every reader to a valid state and offer the original successor.
            owner::holdFault={};owner::missingPartner=false;gr::peerScope=1;
            stockDeadNow=false;owner::health=2;owner::patientPool=110;fixtureStruggle=0;
            Run(125);
            Check(!owner::plays&&!helper::plays&&!owner::grab_replay::lookups,"cancelled wait restarted");
        }else{
            owner::holdFault={};noAlignment=false;Step(16);
            Check(owner::plays==3&&helper::plays==3,"ordinary retry lost");
        }
        Check(!kills&&!votes,"unexpected terminal action");
        gr::stockChecks.Json(std::cout);
        return 0;
    }
#endif
    // The archive shows loss 16 ms after prone. Separate a possible
    // prone-dependent exit from an unconditional stock exit and selection.
    owner::released=mode=="independent"||mode=="fall"||(mode=="loss"&&pose::prone);
    if(mode=="stock"||mode=="loss")fixtureStruggle=0;
    if(mode=="context")owner::lostContext=true;
    if(mode=="interrupt")owner::holdFault="attack-read";
    if(mode=="help")helper::interact=true;
    Step(16);
    Check(clockMs-injury==(hit==605?31u:16u),"archive timing");
    if(mode=="context"){owner::lostContext=false;Step(0);}
    if(mode=="timeout"){
        Run(gr::AcquireMs-first-17);
        Check(bool(pose::p.fallEpisode)==bool(CONTROL),"early timeout");
        Step(1);
    }
    if(mode=="help"){
        while(!patient.Inspect(clockMs).beingHelped&&clockMs-injury<350)Step(10);
        Check(patient.Inspect(clockMs).beingHelped,"help missed");
    }
    const bool bite=mode=="stock"||(mode=="loss"&&!CONTROL);
    constexpr std::array<unsigned,2> once{1,1};
    if(bite){
        Check(owner::starts==once&&helper::starts==once&&owner::firstPhase==helper::firstPhase,"signed roles");
        Check(pose::prone==unsigned(CONTROL),"prone before bite");
        Run(3000-static_cast<unsigned>(clockMs-injury));
        Check(owner::fades==3&&helper::fades==3&&owner::starts==once&&helper::starts==once,"handback");
    }else Check(!owner::plays&&!helper::plays,"fabricated bite");
    const auto v=patient.Inspect(clockMs);
    Check(pose::p.fallEpisode==down.localEpisode&&v.localDown&&owner::health==1&&!v.terminal,"down not resumed");
    if(mode=="fall")Check(pose::qualifiedFalls==1&&!pose::prone,"resident fall");
    if(mode!="help")Check(v.patientOffer&&v.bleedRemainingMs==rv::InitialBleedMs-(clockMs-injury)+(bite?3000:0),"wrong clock");
    owner::holdFault={};fixtureStruggle=0;owner::released=false;
    Rescue(1);
    Check(!stockDeadNow&&!kills&&!owner::hp::terminalCalls&&!votes&&owner::health>1,"death or failed revive");
#if CONTROL
    std::cout<<gr::Status();
#else
    gr::stockChecks.Json(std::cout);
#endif
}
