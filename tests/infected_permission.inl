// Runs inside the infected binding fixture with its simulated death predicate.
void CheckMovedPermission(cmd::Actor initial,cmd::Record packet){
    namespace ob=standalone::ordinary_binding;
    namespace oa=standalone::ordinary_animation;
    namespace trace=standalone::infected_binding;
    auto& p=nr_replay::permission[0];
    const auto saved=actor.actor;
    const auto savedStun=nr_replay::nativeThrownJob.load(),savedMelee=nr_replay::nativeInfectedJob.load();
    static Id protect{};
    const auto owns=+[](unsigned,Id body,Id){return body==protect;};
    nr_replay::nativeThrownJob=owns;
    unsigned scope=912000;
    for(const std::string_view test:{"move","readable","denied","rig gap","receipt","fresh floor","old list","dead","death unknown","removed","id","generation","back","look",
        "instance","unreadable","base","hierarchy","visible","joints","control","expired","lease","cycle","waiting",
        "local","terminal","no roster","phase","stun","melee","handback","busy","fallback readable"}){
        actor.actor=saved;SetRig(LocalSkin,LocalSkin,false);
        mapped=initial;mapped.key.scope=++scope;mapped.room={81,82,1,1,1};
        Id handle[]{0,mapped.actor};
        ob::Gate gate;gate.Open(5);mapped.admission={&gate,5};mapped.nativeHandle=Address(handle);
        Set(actor.actor,0x80,mapped.nativeHandle);Set(actor.actor,0x94,mapped.generation);
        Set(actor.actor,0xc0,mapped.id);Set(actor.actor,0x180,mapped.look);
        Set(actor.actor,0x1c0,Address(actor.instance));Set(actor.actor,0x1b8,Address(actor.control));
        oa::Slot member{mapped.key.spawner,mapped.key.occurrence,{oa::Life::Bound,"fixture"}};
        const auto post=[&]{
            cmd::SetActors(std::span(&mapped,1),false,scope,Count(),{},
                test=="no roster"?std::span<const oa::Slot>{}:std::span(&member,1));
        };
        const auto wall=nr_replay::NowUs(),now=Count();
        for(unsigned i=0;i<=6;++i){
            const auto ago=(6-i)*Step;
            Require(root::Push(mapped.key,i+1,FirstUs+i*Step,{},now-ago/1000,wall-ago),"move clock");
        }
        post();cmd::Refresh(scope,now);
        packet.sequence=100;packet.captureUs=FirstUs;
        const auto send=[&]{return cmd::ReceiveAuthenticated(scope,packet,{},Count())==cmd::Arrival::Stored;};
        Require(send()&&JobDrewHost(),"permission starts on the enrolled body");
        const auto binding=p.binding.load(),stream=nr_replay::streamRevision[0].load();
        if(test=="old list"){
            for(auto& entry:nr_replay::rx[0].e)if(entry.sequence==100)entry.arrivalUs=nr_replay::NowUs()-251000;
        }
        const auto queue=History();
        auto moved=actor.actor;auto control=actor.control;auto instance=actor.instance;auto hierarchy=actor.hier;
        handle[1]=Address(moved);Set(moved,0x1b8,Address(control));
        if(test!="readable"&&test!="fallback readable")Set(actor.actor,0x1c0,Id{});
        if(test=="dead")dead=true;
        if(test=="death unknown")Set(moved,0x610,Id{});
        if(test=="removed")Set(moved,0xc,1u);
        if(test=="id"||test=="fallback readable")Set(moved,0xc0,mapped.id+1);
        if(test=="generation")Set(moved,0x94,mapped.generation+1);
        if(test=="back")Set(moved,0x80,Id{});
        if(test=="look")Set(moved,0x180,mapped.look+1);
        if(test=="instance")Set(moved,0x1c0,Address(instance));
        if(test=="unreadable")Set(moved,0x1c0,Id{1});
        if(test=="base")Set(actor.instance,0x28,Id{});
        if(test=="hierarchy")Set(actor.skel,0x50,Address(hierarchy));
        if(test=="visible")SetRig(LocalSkin,OtherSkin,true);
        if(test=="joints")Set(actor.skel,0x48,73u);
        if(test=="control")Set(moved,0x1b8,Id{});
        if(test=="expired")p.until=now-1;
        if(test=="lease")gate.Open(6);
        if(test=="cycle"){gate.Publish(true);gate.Publish(false);Require(gate.Fresh(gate.word,99),"fresh new cycle");}
        if(test=="waiting")nr_replay::twinReceivers[0].Wait();
        if(test=="local"||test=="terminal"){member.state.life=test=="local"?oa::Life::Local:oa::Life::Terminal;post();}
        cmd::Phase phaseNow{};
        if(test=="phase"){phaseNow.key=mapped.key;phaseNow.key.episode=2;phaseNow.actor=handle[1];}
        if(test=="stun")protect=handle[1];
        if(test=="melee"){protect=mapped.actor;nr_replay::nativeInfectedJob=owns;nr_replay::nativeThrownJob=nullptr;}
        if(test=="handback")nr_replay::meleeHandoffs[0].nativeBinding=binding;
        if(test=="busy")AcquireSRWLockExclusive(&nr_replay::humanRxLocks[0]);
        if(test=="move"||test=="readable")p.until=now+nr_replay::PermitMs-10;
        const auto priorDraw=p.display;
        if(test=="receipt"){
            const auto deadline=p.until.load();
            ++packet.sequence;
            Require(send()&&p.actor==mapped.actor&&p.until==deadline&&p.binding==binding&&
                nr_replay::streamRevision[0]==stream,"verified receipt precedes refresh without renewing permission");
        }
        const auto refreshedAt=Count();
        cmd::Refresh(scope,refreshedAt,phaseNow);
        if(test=="busy")ReleaseSRWLockExclusive(&nr_replay::humanRxLocks[0]);
        const bool followed=test=="move"||test=="readable";
        if(test=="old list"){
            Require(p.actor==handle[1]&&p.binding==binding&&nr_replay::streamRevision[0]==stream&&
                !JobDrewHost(false,false,0,Address(control)),"renewal cannot prolong an old pre-move list");
        }else if(test=="denied"||test=="rig gap"){
            Require(JobDrewHost(false,false,0,Address(control)),"draw before denial");
            if(test=="denied")nr_replay::Deny(0,6);else Set(moved,0x1c0,Id{});
            cmd::Refresh(scope,Count());
            Require(!p.binding&&nr_replay::captureBindings[0]==binding&&History()==queue,"keep the queue closed before the post");
        }else if(test=="receipt"){
            auto& release=nr_replay::meleeHandoffs[0];
            const auto job=[&]{return JobDrewHost(false,false,0,Address(control));};
            Require(p.display.actor==handle[1]&&p.display.time==priorDraw.time&&p.display.at==priorDraw.at&&
                p.rootClock.timeline==priorDraw.timeline&&job()&&p.display.sequence==101,"the moved slot keeps both clock and command");
            protect=handle[1];Require(!job()&&release.nativeBinding==binding,"native control before the roster catches up");
            cmd::Refresh(scope,Count());protect=0;
            Require(!job()&&release.releasedBinding==binding&&nr_replay::streamRevision[0]==stream+1,"one handback before the post");
            const auto ended=release.releasedAt.load();
            ++packet.sequence;Require(send()&&job()&&p.display.sequence==102,"new stream starts without waiting for the roster");
            auto second=moved;handle[1]=mapped.actor=Address(second);post();cmd::Refresh(scope,Count());
            AcquireSRWLockExclusive(&nr_replay::humanRxLocks[0]);
            const bool held=job();
            ReleaseSRWLockExclusive(&nr_replay::humanRxLocks[0]);
            Require(held&&p.display.heldPose&&p.display.sequence==102&&p.display.actor==handle[1]&&p.binding==binding&&
                p.rootClock.timeline==priorDraw.timeline&&release.releasedAt==ended&&nr_replay::streamRevision[0]==stream+1,
                "second move keeps the post-handback cache and release");
        }else if(test=="fresh floor"){
            Require(p.actor==handle[1]&&JobDrewHost(false,false,0,Address(control)),"fresh command follows its verified body");
            mapped.actor=handle[1];gate.Publish(true);gate.Publish(false);
            post();cmd::Refresh(scope,Count());
            Require(!JobDrewHost(false,false,0,Address(control)),"wait for the new admission");
            ++packet.sequence;packet.captureUs=FirstUs+500000;
            Require(send()&&gate.Floor(5)==packet.sequence&&!JobDrewHost(false,false,0,Address(control)),
                "an early packet cannot bring back a pose from before the fresh floor");
        }else if(followed){
            Require(binding&&p.actor==handle[1]&&p.binding==binding&&p.until==refreshedAt+nr_replay::PermitMs&&
                nr_replay::streamRevision[0]==stream&&History()==queue&&nr_replay::ordinaryTwinActors[0]==handle[1]&&
                nr_census::slots[0].ac==Address(control)&&trace::registrations[0].actor==handle[1],"current body owns the original stream");
            cmd::Refresh(scope,Count());
            const auto job=[&]{return JobDrewHost(false,false,0,Address(control));};
            auto& participant=standalone::host_timing::nativeInfected;
            const auto prior=participant.exchange(+[](Id,Id,unsigned){return true;});
            Require(!job(),"a native participant preempts the command received before the move");
            participant=prior;
            auto& cache=nr_replay::enemyLastGood[0];
            Require(job()&&cache.actor==handle[1]&&cache.pick[0]==100&&cache.receivedUs==nr_replay::rx[0].e[0].arrivalUs,
                "the same command follows the verified life without renewing its receipt");
            ++packet.sequence;
            Require(send()&&JobDrewHost(false,false,0,Address(control))&&p.display.actor==handle[1]&&!p.display.heldPose,
                "another refresh before the script post accepts input and draws only on the new body");
            mapped.actor=handle[1];post();cmd::Refresh(scope,Count());
            Require(p.binding==binding&&nr_replay::streamRevision[0]==stream,"script catch-up keeps the binding");
            participant=+[](Id,Id,unsigned){return true;};
            Require(!job(),"a participant without a registered stage owns submission");
            participant=prior;
            Require(job()&&cache.receivedUs==nr_replay::rx[0].e[1].arrivalUs,"redraw keeps original receipt");
            cache.receivedUs=nr_replay::NowUs()-251000;
            AcquireSRWLockExclusive(&nr_replay::humanRxLocks[0]);
            const bool stale=job();
            ReleaseSRWLockExclusive(&nr_replay::humanRxLocks[0]);
            Require(!stale,"busy receive queue cannot extend an expired redraw");
            Require(!JobDrewHost(false,true,0,Address(control)),"wound retains the native job");
            protect=handle[1];Require(!JobDrewHost(false,false,0,Address(control)),"stun retains the native job");
            protect=0;Require(!JobDrewHost(false,false,0,Address(control))&&nr_replay::streamRevision[0]==stream+1,
                "native handback starts a fresh stream");
            Require(!JobDrewHost(false,false,0,Address(control)),"no pre-hit pose after handback");
        }else if(test=="fallback readable"){
            Require(p.actor==mapped.actor&&p.binding==binding&&nr_replay::streamRevision[0]==stream,"old readable permission remains unchanged");
        }else if(p.binding||p.until||nr_replay::streamRevision[0]!=stream+1||nr_replay::ordinaryTwinActors[0]!=mapped.actor){
            throw std::runtime_error("expected original permission refusal for "+std::string(test));
        }
        protect=0;dead=false;nr_replay::nativeThrownJob=owns;nr_replay::nativeInfectedJob=savedMelee;
        nr_replay::meleeHandoffs[0].nativeBinding=0;
        Set(actor.instance,0x28,Address(actor.skel));Set(actor.skel,0x50,Address(actor.hier));
        cmd::SetActors({},false,scope,now);cmd::Refresh(scope,Count());
    }
    actor.actor=saved;SetRig(LocalSkin,LocalSkin,false);
    nr_replay::nativeThrownJob=savedStun;nr_replay::nativeInfectedJob=savedMelee;
    std::puts("PASS r690 denial and rig loss keep the moved binding and history without permission");
    std::puts("PASS r690 verified moves keep queued receipts, the clock, native handback and the cached draw across a second move");
    std::puts("PASS r690 verified infected relocation refreshes the current body and preserves permission refusals, wounds and handback");
}
