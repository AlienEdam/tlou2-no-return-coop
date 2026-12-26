#pragma once
namespace finisher_selection_tests {
using namespace paired_melee_hit_tests;
namespace en=standalone::enemies;
namespace m=standalone::r97_melee;
constexpr Id kick=nr_runner::Sid("fist-inf-leg-kick-punch-sync"),parry=nr_runner::Sid("fist-right-parry-stalker-sync");
inline void Signed(){
    m::OffensivePair pair{};
    m::Move stage{};stage.episode=16;stage.spawner=33;stage.hostId=51;stage.guestId=52;stage.name=parry;
    stage.witnessedPair=true;stage.performers=m::NativePair{{parry,1,2,0},{parry,3,4,1}};
    const h::Target target{33,0,52,51};
    for(unsigned i=0;i<200;++i){
        stage.npcAttacks=true;pair.Observe(stage,1000+i);
        stage.npcAttacks=false;stage.performers->player.role=1;pair.Observe(stage,1000+i);
        stage.performers->player.role=0;stage.witnessedPair=false;pair.Observe(stage,1000+i);
        stage.witnessedPair=true;Require(!pair.Holds(target,1000+i),"enemy lead and targeting are not ownership");
    }
    pair.Observe(stage,2000);
    Require(pair.Holds(target,2499)&&!pair.Holds(target,2500)&&!pair.Holds({33,1,52,51},2016),"exact occurrence and strict age");
    stage.ended=true;--stage.episode;pair.Observe(stage,2100);
    Require(pair.Holds(target,2100),"old END");++stage.episode;pair.Observe(stage,2100);
    Require(!pair.Holds(target,2100),"matching END");
    stage.ended=false;stage.performers.reset();pair.Observe(stage,41702921);
    Require(pair.Holds(target,41702937),"signed parry without optional inputs");
    std::puts("PASS r638 targeting, enemy lead, signed pair age 499/500, stale and matching END");
}
inline void Physical(bool host){
    impact_release_tests::Contact c(host,0);c.s.NpcAction({});
    gc::activeHost=host;gc::activeGuest=!host;
    const Id body=c.pair.defenderBody,id=c.pair.defender.id,spawn=c.row.key.spawner;
    const auto handle=c.pair.defender.handle;
    alignas(16) std::array<std::byte,0x58> storage{};
    const Id pool=Address(storage);
    Put(body+0x610,pool);Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);StartHealth(pool,1);
    auto& book=en::book;
    book.Configure(host?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);book.HostAuthority(true);
    book.Link(host?711:712,true);book.EnterStandaloneEncounter();book.Spawned(spawn,88,id,1000);
    auto& registry=standalone::infected_archetype::registry;
    registry.Begin(c.scope);registry.Observe(c.scope,spawn,nr_runner::Sid("infected-stalker"));
    const h::Target t{spawn,0,id,id};
    gate::state.Route(c.scope,host);
    const auto window=[&](unsigned i,bool other){
        const auto now=GetTickCount64();
        if(host){
            gate::state.Death(c.scope,t);
            gate::state.Edge(c.scope,t,!other,0,i,gate::Stage::Attack,now,now);
        }else{
            gate::Windows rows{};rows[0]={t,now+250,other};gate::state.Receive(c.scope,i,rows);
        }
    };
    for(unsigned i=1;i<=200;++i){
        window(i,i%2!=0);
        Require(!SelectPair(handle,parry)&&!SelectPair(handle,m::BackHeadStabFinisher),"attack hint keeps terminal counter and stealth pass");
    }
    window(201,true);
    Require(SelectPair(handle,m::BackHeadStabFinisher,false),"nonterminal still yields to an opposing attack");
    StartHealth(pool,0);
    Require(SelectPair(handle,m::FreeSwingNeckSlice)&&SelectPair(handle,kick),"dead sync and kick");
    if(host)gate::state.Death(c.scope,t);else gate::state.Receive(c.scope,202,{});
    Require(SelectPair(handle,kick)&&SelectPair(handle,parry,false)&&!SelectPair(handle,kick,true,1),"same tick clear and physical seat only");
    Require(!SelectPair(handle,standalone::grapple_rescue::Moves[0].sync)&&
        !SelectPair(handle,nr_runner::Sid("meatshield-ellie-neck-slit-finisher")),"save and shield unchanged");
    alignas(16) std::array<std::byte,0x620> moved{};
    const Id next=Address(moved);
    Put(next,mem::game+standalone::r20_off_guard::InfectedTable);Put(next+0x80,handle.slot);
    Put(next+0x94,handle.generation);Put(next+0xc0,id);Put(next+0x610,pool);Put(handle.slot+8,next);
    Require(SelectPair(handle,kick),"zero follows the same relocated handle");
    StartHealth(pool,1);Require(!SelectPair(handle,kick),"living again without any peer page");
    Put(handle.slot+8,body);
    c.s.Performer(1);c.Play(0,1);
    Require(SelectPair(handle,kick)==host,"only the host uses live partner registration");
    c.s.Performer(0);c.Play(0,0);Require(!SelectPair(handle,kick),"own living follow-up");
    c.s.NpcAction({});
    // The global book keeps its poll clock across Link. Run the seats
    // consecutively, with three polls each, even on a single clock tick.
    Roster poller;poller.now=GetTickCount64()-(host?2800:1300);
    book.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    ej::EnemyPage page{};
    Require(book.Build(poller.now,true,101,202,page),"local roster");
    std::swap(page.sender,page.receiver);page.role=host?ej::Role::Join:ej::Role::Host;
    book.Receive(page,poller.now);poller.now+=300;book.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    Require(book.SelectionView(id).paired&&book.SelectionView(id).alive,"signed pair bound after living poll");
    auto to=c.s.session.link,from=to;from.host=!host;
    m::Messages tx(m::Stream::PlayerDodges);auto& rx=m::playerDodges;
    auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    auto verify=[&](auto bytes,auto tag){const auto hash=sign(bytes);return std::equal(tag.begin(),tag.end(),hash.begin());};
    const auto now=GetTickCount64();to.at=from.at=now;
    auto ack=[&](auto packet){return tx.Receive(packet,from,c.scope,now,verify);};
    auto forward=[&](auto packet){return rx.Receive(packet,to,c.scope,now,verify);};
    rx.Send<m::PlayerCatalogue::IncludeContactFrames>(to,c.scope,now,sign,ack,true);
    m::Move move{};move.spawner=spawn;move.hostId=move.guestId=id;move.name=parry;move.witnessedPair=true;
    for(bool end:{false,true}){
        move.ended=end;
        standalone::fight_owner::localHost=!host; // tx is the partner's PC.
        move.episode=tx.Publish(c.scope,now-16,move);
        standalone::fight_owner::localHost=host;
        Require(move.episode!=0,"publish signed parry or END");
        tx.Send(from,c.scope,now,sign,forward);rx.Send(to,c.scope,now,sign,ack);
        m::Move received{};
        Require(rx.Take(c.scope,now,received)&&received.ended==end,"authenticated delivery");
        rx.FinishPlayerStage(c.scope,received.serial);
        Require(SelectPair(handle,m::FreeSwingNeckSlice)!=end,"terminal checks consumed stage until END");
        if(!end){
            namespace fo=standalone::fight_owner;
            c.Play(0,0);Require(SelectPair(handle,kick),"the partner opened first and keeps the finisher");
            // The game records our own swing too. Ours began before the partner's.
            fo::book.Stage(c.scope,t,host,1,false,false,now-200,now);
            if(!host){
                Require(SelectPair(handle,kick),"the guest waits for the host's decision");
                fo::Decisions rows{};rows[0]={t,false,now+fo::DecisionMs};fo::book.Receive(c.scope,1,rows);
            }
            Require(!SelectPair(handle,kick),"live own pair survives crossed stage");
            c.s.NpcAction({});
        }
    }
    standalone::fight_owner::book.Stage(~Id{},t,host,1,false,false,now,now);
    const auto humanTable=mem::game+0x2b9c020;
    const auto getter=humanTable+standalone::melee_getter::Slot;
    Require(VirtualAlloc(reinterpret_cast<void*>(getter&~Id{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"human melee getter");
    Put(getter,mem::game+standalone::melee_getter::NpcGetter);
    const auto view=book.SelectionView(id);
    const h::Stamp stamp{view.key.book,handle.generation,handle.slot,pool};
    for(bool human:{false,true}){
        Put(body,human?humanTable:mem::game+standalone::r20_off_guard::InfectedTable);
        c.s.NpcAction({});Put(body+0x610,Id{});
        Require(!SelectPair(handle,kick),"unreadable alone is unknown");
        Put(body+0x610,pool);StartHealth(pool,-2);
        Id observedPool{};float hp{};
        Require(SelectPair(handle,kick)&&!gc::ReadHealth(mem::game,c.pair.defender,body,0,observedPool,hp),
            "negative HP counts only for selection");
        StartHealth(pool,1);Require(!SelectPair(handle,kick),"corrected living target");
        c.Play(0,0);c.s.f.definition[0]=nr_runner::Sid("fist-inf-leg-kick-punch");
        Require(!SelectPair(handle,kick),"own living opening");
        StartHealth(pool,0);
        Require(!SelectPair(handle,kick)&&SelectPair(handle,m::FreeSwingNeckSlice),"only the running opening continues at zero");
        c.s.NpcAction({});Require(SelectPair(handle,kick),"released pair cannot continue");
    }
    StartHealth(pool,1);c.s.NpcAction({});
    Put(body+0x610,Id{});
    poller.reading.alive=false;poller.reading.killed=true;poller.now+=300;
    book.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    Require(book.SelectionView(id).killed,host?"native host death":"native guest death");
    for(bool human:{false,true}){
        Put(body,human?humanTable:mem::game+standalone::r20_off_guard::InfectedTable);
        Require(SelectPair(handle,kick),"confirmed native corpse without health");
        c.Play(0,0);c.s.f.definition[0]=nr_runner::Sid("fist-inf-leg-kick-punch");
        auto other=stamp;++other.generation;gc::NotePartnerFinish(view,other);
        Require(!SelectPair(handle,kick),"unrelated receipt keeps stock successor");
        gc::NotePartnerFinish(view,stamp);
        Require(SelectPair(handle,kick),"partner killed between opening and successor");
        c.s.NpcAction({});
    }
    Put(body,mem::game+standalone::r20_off_guard::InfectedTable);Put(body+0x610,pool);
    book.Spawned(spawn,89,id,1200);
    Require(!book.SelectionView(id).key&&!SelectPair(handle,kick),"same-room reused number cannot inherit a peer decision");
    book.Link(0,false);gate::state.Route(0,false);
    finished_target_tests::Physical(c,host,pool,poller.now);
}
inline void Run(){
    const bool world=en::worldActive.exchange(true),practice=native_join::practiceProfile.exchange(false);
    const bool host=gc::activeHost,guest=gc::activeGuest;
    Signed();Physical(true);Physical(false);
    gc::activeHost=host;gc::activeGuest=guest;en::worldActive=world;native_join::practiceProfile=practice;
    std::puts("PASS r638 human and infected on both seats, negative HP, unreadable native death, own successor, release and partner kill");
    std::puts("PASS r638 both seats, 400 alternating windows, parry, stealth, same tick death, relocation, reused ID, older peer, live and own pair");
}
}
