// The socket, permit, receiver and builder run unchanged. Only the body,
// stock builder, alive predicate, clock source and native owner are simulated.
namespace human_follow_tests {
using namespace r58_twin_native;
namespace ar=nr_replay;
namespace oa=standalone::ordinary_animation;
namespace ht=standalone::host_timing;
namespace retail=standalone::enemy_death::retail;
using Id=std::uint64_t;
static bool local{};
static Id target{},clockUs{};
static Id Clock(){return clockUs?clockUs:ar::NowUs();}
struct World {
    Id scope;
    Id handle[2]{};
    decltype(actor.actor) other{};
    decltype(actor.control) second{};
    oa::Slot member{};
    std::array<unsigned,128> words{};
    standalone::human_layers::Result last{};
    unsigned roots{};
    bool takeover{};
    World(Id room,Id spawner=915,unsigned ordinal=7,Id entity=701,unsigned generation=0xa001001):
        scope(room){
        local=false;clockUs=0;target=FirstUs;
        infected_binding_tests::dead=false;
        const auto base=reinterpret_cast<Id>(&infected_binding_tests::Dead)-retail::Predicate;
        cmd::EnableDeathPresentation(base,true);
        ht::humanAllStates=true;ht::humanEnabled=true;
        ht::readClock=+[](Id,Id,unsigned,bool& projected){projected=false;return target;};
        ar::nativeInfectedJob=+[](unsigned,Id,Id){return local;};
        ar::nativeThrownJob=&cmd::OwnsThrownStunJob;
        Set(actor.actor,0x1b8,Address(actor.control));Set(actor.actor,0x1c0,Address(actor.instance));
        Begin(false,70001);
        mapped.key={scope,spawner,static_cast<std::uint16_t>(ordinal)};
        mapped.room={71,72,11,12,13};mapped.generation=generation;mapped.id=entity;
        handle[1]=mapped.actor;mapped.nativeHandle=Address(handle);
        Set(actor.actor,0,base+retail::Classes[0]);Set(actor.actor,0x610,Address(infected_binding_tests::dead));
        Set(actor.actor,0x80,mapped.nativeHandle);Set(actor.actor,0x94,generation);
        Set(actor.actor,0xc0,entity);Set(actor.actor,0x180,mapped.look);
        second=actor.control;other=actor.actor;Set(other,0x1b8,Address(second));
        member={spawner,mapped.key.occurrence,{oa::Life::Bound,"human fixture"}};
        const Id wall=ar::NowUs(),now=Count();
        for(unsigned i=0;i<=6;++i){
            const auto ago=(6-i)*Step;
            Require(root::Push(mapped.key,++roots,FirstUs+i*Step,{},now-ago/1000,wall-ago),"human root clock");
        }
        Post();
    }
    ~World(){
        cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
        cmd::EnableDeathPresentation(0,false);
    }
    void Post(){
        mapped.actor=handle[1];
        cmd::SetActors(std::span(&mapped,1),false,scope,Count(),{},std::span(&member,1));
        cmd::Refresh(scope,Count());
    }
    void Move(){
        const bool first=handle[1]==Address(actor.actor);
        auto& from=first?actor.actor:other;
        auto& to=first?other:actor.actor;
        to=from;Set(to,0x1b8,first?Address(second):Address(actor.control));
        handle[1]=Address(to);
        Set(from,0xc0,Id{});Set(from,0x1c0,Id{});
    }
    bool Send(unsigned sequence,unsigned capture=FirstUs,bool table=true){
        cmd::Record packet{};
        packet.spawner=mapped.key.spawner;packet.ordinal=mapped.key.occurrence;
        packet.sequence=sequence;packet.captureUs=capture;
        const unsigned program[]{0x20003,1,0x60007,LocalSkin,99,0,0,ar::U(float(sequence%30+1)),0x20004,0};
        ar::Table catalog{};
        Require(ar::BuildTable(program,10,catalog)&&ar::Encode(program,10,catalog,table,packet.payload,true),"encode human job");
        ar::human::Wrap(packet.payload,{LocalSkin,7,72});
        return cmd::ReceiveAuthenticated(scope,packet,{},Count())==cmd::Arrival::Stored;
    }
    bool Draw(bool busy=false){
        words.fill(0);
        Job job{Address(words),static_cast<unsigned>(words.size())};
        auto skeleton=Address(actor.skel);
        const auto control=handle[1]==Address(other)?Address(second):Address(actor.control);
        const auto lookup=[&](unsigned src,Id sid){
            if(takeover)local=true;
            return src==LocalSkin&&sid==99?Address(actor.clip):Id{};
        };
        standalone::human_layers::Trace trace{};trace.actor=handle[1];
        auto* prior=standalone::human_layers::tracing.Set(&trace);
        const auto before=stockCalls;
        if(busy)AcquireSRWLockExclusive(&ar::humanRxLocks[0]);
        bool peer=false;
        const auto result=nr_census::BuildJob<decltype(lookup),Clock>(control,Address(skeleton),Address(job),lookup,false,&peer);
        if(busy)ReleaseSRWLockExclusive(&ar::humanRxLocks[0]);
        standalone::human_layers::tracing.Set(prior);
        last=trace.result;
        Require(result&&job.cursor==10&&stockCalls==before+unsigned(!peer),"one builder per human job");
        Id asset{};std::memcpy(&asset,words.data()+4,sizeof(asset));
        Require(asset==Address(actor.clip)&&peer==(ar::F(words[7])!=41.f),"human command buffer and selected asset");
        words[4]=words[5]=0; // verified pointer is process-local
        return peer;
    }
};
void Run(){
    const auto saved=actor.actor;
    const auto original=nr_census::original;
    const auto all=ht::humanAllStates.load(),enabled=ht::humanEnabled.load();
    const auto read=ht::readClock.load();
    const auto melee=ar::nativeInfectedJob.load(),stun=ar::nativeThrownJob.load();
    unsigned scope=983500;
    for(bool refreshFirst:{false,true}){
        actor.actor=saved;
        World w(++scope);
        auto& p=ar::permission[0];auto& q=ar::humanRx[0];
        const Id epoch=p.binding;
        w.Move();
        if(refreshFirst)cmd::Refresh(scope,Count());
        const Id binding=p.binding,until=p.until;
        Require(!q.lastSeq&&binding==(refreshFirst?0:epoch),"empty human receiver before the first packet");
        Set(w.other,0x94,mapped.generation^0x10000u);
        Require(!w.Send(100),"first packet rejects a recycled human");
        Set(w.other,0x94,mapped.generation);
        infected_binding_tests::dead=true;
        Require(!w.Send(100),"first packet rejects a dead human");
        infected_binding_tests::dead=false;
        Require(w.Send(100)&&!w.Send(100)&&w.Send(101,FirstUs+Step,false)&&p.binding==binding&&p.until==until,
                "first table and next packet survive the move without renewing permission");
        const Id first=q.e[0].arrivalUs,secondReceipt=q.e[1].arrivalUs;
        if(refreshFirst){
            cmd::Refresh(scope,Count());
            Require(!p.binding&&!w.Draw(),"another stale post cannot open a newly filled queue");
        }
        w.Post();
        Require(p.binding==epoch&&w.Draw()&&w.last.sequence==100&&ar::enemyLastGood[0].receivedUs==first,
                "first confirmed human draw keeps the original receipt");
        target+=Step;
        Require(w.Draw()&&w.last.sequence==101&&ar::enemyLastGood[0].receivedUs==secondReceipt,
                "next draw uses the second original receipt");
    }
    std::puts("PASS r727 first human packets before and after a stale post keep their receipts and cannot grant playback");
    for(std::string_view test:{"ordinary","job first","packet first","second","denial","rig gap","handoff","refill",
            "takeover","old","expired","upper generation","entity","back","appearance","visible","controller",
            "instance","dead","unknown","released","terminal","epoch","wrong queue","local","busy","room","protected post"}){
        actor.actor=saved;
        World w(++scope);
        Require(w.Send(100),"human receiver stores initial command");
        Require(w.Draw()&&w.last.sequence==100,"human starts on the host");
        auto& p=ar::permission[0];auto& q=ar::humanRx[0];
        const Id epoch=p.binding,stream=ar::streamRevision[0],until=p.until,arrival=ar::enemyLastGood[0].receivedUs;
        w.Move();
        if(test=="protected post"){
            local=true;w.Post();
            Require(p.binding==epoch&&q.lastSeq==100&&ar::streamRevision[0]==stream&&!w.Draw(),
                    "protected post keeps enrollment without moving the cached draw");
            local=false;
            Require(!w.Draw()&&w.Send(101,FirstUs,false)&&w.Draw(),"posted handback keeps the clip table");
            continue;
        }
        if(test=="job first")Require(w.Draw()&&w.last.sequence==100,"first moved job uses original receipt");
        if(test=="packet first")Require(w.Send(101,FirstUs+Step,false)&&p.until==until&&p.actor==mapped.actor,"packet does not renew");
        if(test=="upper generation")Set(w.other,0x94,mapped.generation^0x10000u);
        if(test=="entity")Set(w.other,0xc0,mapped.id+1);
        if(test=="back")Set(w.other,0x80,Id{});
        if(test=="appearance")Set(w.other,0x180,mapped.look+1);
        if(test=="visible")SetRig(LocalSkin,OtherSkin,true);
        if(test=="controller")Set(w.other,0x1b8,Id{});
        auto instance=actor.instance;
        if(test=="instance")Set(w.other,0x1c0,Address(instance));
        if(test=="dead")infected_binding_tests::dead=true;
        if(test=="unknown")Set(w.other,0x610,Id{});
        if(test=="expired")p.until=Count()-1;
        if(test=="epoch")ar::humanEpochs[0]=epoch+1;
        if(test=="wrong queue")++q.epoch;
        if(test=="released")ar::meleeHandoffs[0].nativeBinding=epoch;
        if(test=="local")local=true;
        if(test=="terminal"||test=="room"){
            if(test=="terminal")w.member.state.life=oa::Life::Terminal;else ++mapped.room.book;
            cmd::SetActors(std::span(&mapped,1),false,scope,Count(),{},std::span(&w.member,1));
        }
        if(test=="busy")AcquireSRWLockExclusive(&ar::humanRxLocks[0]);
        cmd::Refresh(scope,Count());
        if(test=="busy")ReleaseSRWLockExclusive(&ar::humanRxLocks[0]);
        if(test=="ordinary"||test=="packet first"||test=="job first"||test=="second"){
            Require(p.binding==epoch&&p.actor==w.handle[1]&&ar::streamRevision[0]==stream&&w.Draw()&&
                w.last.sequence==100,"stale post retains verified human job");
            if(test=="second"){
                w.Move();Require(w.Draw(true),"second moved job with busy queue");
                cmd::Refresh(scope,Count());
            }
            w.Post();
            Require(p.binding==epoch&&p.actor==w.handle[1]&&w.Draw(true)&&ar::enemyLastGood[0].receivedUs==arrival,
                    "post catches up without replacing cache or receipt");
        }else if(test=="refill"){
            ar::Deny(0);
            Require(w.Send(101,FirstUs,false)&&!p.binding&&!w.Draw(),"verified human can refill a closed moved receiver");
            w.Post();
            Require(w.Draw()&&w.last.sequence==101,"posted human resumes with the fresh packet");
        }else if(test=="denial"||test=="rig gap"){
            if(test=="denial")ar::Deny(0);else Set(w.other,0x1c0,Id{});
            cmd::Refresh(scope,Count());
            Require(!p.binding&&ar::captureBindings[0]==epoch&&q.lastSeq==100&&!w.Draw(),"denied stale post preserves closed queue");
            Set(w.other,0x1c0,Address(actor.instance));w.Post();
            Require(!w.Draw()&&w.Send(102,FirstUs,false)&&w.Draw()&&w.last.sequence==102,"fresh post decodes omitted clip table");
        }else if(test=="handoff"||test=="takeover"){
            local=test=="handoff";w.takeover=!local;
            Require(!w.Draw(),"native owner before or during lookup");
            local=w.takeover=false;
            Require(!w.Draw()&&ar::streamRevision[0]==stream+1&&!w.Draw(),"handback fences stale input once");
            Require(w.Send(102)&&w.Draw(),"fresh host command after release");
        }else if(test=="old"){
            w.Post();
            for(auto age:{249999u,250000u,250001u}){
                clockUs=arrival+age;
                Require(w.Draw(true)==(age<=250000),"cached command age is original receipt age");
                Require(w.Draw()==(age<=250000),"live queue uses original receipt age");
            }
            clockUs=0;target+=Step;
            Require(w.Send(101,FirstUs+Step,false)&&w.Draw()&&w.last.sequence==101,"ordinary packet on the confirmed body");
            clockUs=ar::enemyLastGood[0].receivedUs+250001;
            Require(w.Draw(true),"a later ordinary hold does not inherit the move deadline");
            w.Move();
            Require(!w.Draw(true),"a second move checks the original receipt again");
        }else Require(!p.binding&&!w.Draw(),"invalid human destination stays on stock");
    }
    actor.actor=saved;nr_census::original=original;clockUs=0;
    ht::humanAllStates=all;ht::humanEnabled=enabled;ht::readClock=read;
    ar::nativeInfectedJob=melee;ar::nativeThrownJob=stun;
    std::puts("PASS r727 human life, job and packet order, second move, ownership, denial, receipt and reuse");
}
}
