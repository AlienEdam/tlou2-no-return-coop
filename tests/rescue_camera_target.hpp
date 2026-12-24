#pragma once
#include "../src/rescue_camera_target.hpp"
#include "../src/victim_roots_native.hpp"
#include "../src/bystander_native.hpp"

// Hold the production locks on a different thread, with a bounded escape
// so a blocking regression fails instead of hanging the test executable.
namespace encounter_join {
struct CameraReadFixture {
    static void Seed(EnemyBook& book,const nr_enemy::Link& link,const standalone::bystander::Target& target){
        book.following_=book.haveTheirs_=true;
        book.seq_=link.run;book.epoch_=book.theirEpoch_=link.encounter;
        book.generation_=book.mineCount_=book.theirCount_=1;
        auto& mine=book.mine_[0];auto& peer=book.theirs_[0];
        mine.id=target.guest;peer.id=target.host;
        mine.spawner=peer.spawner=target.spawner;
        mine.occurrence=peer.occurrence=target.occurrence;
        mine.seen=mine.alive=mine.factionRead=true;peer.flags=EnemyAlive;
    }
    static auto& Lock(EnemyBook& book){return book.lock_;}
    static auto ExchangePollTime(EnemyBook& book,std::uint64_t tick){
        std::lock_guard guard(book.lock_);
        return std::exchange(book.polledAt_,tick);
    }
};
}
namespace nr_enemy {
struct CameraReadFixture {
    static void Seed(Channel& transport,Link link){transport.LinkState(link);transport.peerAt_=link.at;}
    static auto& Lock(Channel& transport){return transport.lock_;}
};
}
namespace standalone::grapple_rescue {
struct CameraReadFixture {
    static auto& Lock(Channel& replies){return replies.lock_;}
    static Id Scope(Channel& replies){std::lock_guard guard(replies.lock_);return replies.scope_;}
};
}
namespace standalone::coop_revive {
struct CameraReadFixture {static auto& Lock(){return channel.mutex_;}};
}
namespace rescue_camera_target_tests {
template<class Lock,class Sample>
inline void DuringWrite(Lock& lock,Sample sample){
    std::promise<void> held,done;
    auto entered=held.get_future(),finished=done.get_future();
    auto writer=std::async(std::launch::async,[&]{
        const auto wait=[&]{
            held.set_value();
            return finished.wait_for(std::chrono::seconds(5))==std::future_status::ready;
        };
        if constexpr(std::is_invocable_v<Lock,decltype(wait)>)return lock(wait);
        else if constexpr(std::is_same_v<Lock,SRWLOCK>){
            AcquireSRWLockExclusive(&lock);
            const bool ok=wait();
            ReleaseSRWLockExclusive(&lock);
            return ok;
        }else{
            std::lock_guard guard(lock);
            return wait();
        }
    });
    entered.get();
    const bool skipped=sample();
    done.set_value();
    Check(writer.get()&&skipped,"camera returns without waiting while writer owns the lock");
}
namespace g=standalone::grapple_rescue;
namespace b=standalone::bystander;
namespace bn=b::native;
namespace f=r21_enemy_evaluation_fixture;
using g::Id;
inline void Scene(f::State& scene){
    constexpr Id scope=17,now=10000;
    g::Cast c;c.body={scene.host.address,scene.partner.address,scene.npc.address};
    for(unsigned i=0;i<3;++i)c.actor[i]=standalone::guest_combat::Identify(c.body[i]);
    Check(c.Bound(false),"guest cast bound");
    const g::Grab grab{{18,35,c.actor[2].id,2},6,g::Variant::Open,true};
    const g::Attempt id{grab,26};
    g::HelperChoice choice;
    Check(choice.Reserve(grab,id.press,now,true),"reserve guest rescue");
    const auto& move=grab.Stock();
    g::RescueDraws draws{};
    for(unsigned i=0;i<3;++i)draws[i]={move.clips[i],.2f,{}};
    nr_enemy::Link host{11,22,3,4,now,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    g::Channel sender,receiver;
    const auto send=[&](g::Step step,Id tick){
        sender.Publish(scope,tick,id,step,step==g::Step::Phase?draws:g::RescueDraws{});
        std::vector<std::uint8_t> packet;
        sender.SendFrames(host,scope,tick,[&](g::Bytes raw){return signer.Mac(raw);},
            [&](g::Bytes bytes){packet.assign(bytes.begin(),bytes.end());});
        Check(!packet.empty()&&receiver.Receive(packet,guest,scope,tick,[&](g::Bytes raw,g::Bytes tag){
            const auto mac=signer.Mac(raw);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        }),"authenticated camera fixture");
        return receiver.Reply(scope,id);
    };
    auto m=send(g::Step::Phase,now);
    Check(choice.Reply(id,m.step),"host phase accepts press");
    g::Presentation p{id,c,move.clips,move.clips,now,m.sequence};p.lease=true;
    const auto alias=g::mem::Seat(1);
    f::Store(g::mem::game+0x41227c0,c.actor[1].handle);
    const auto liveBefore=b::scopeLive;
    const auto aliveBefore=b::returnBodyAlive;
    const auto oldConflict=b::localConflict.exchange(0);
    const auto oldLease=b::drawing.load();
    const auto oldReference=bn::referenceDraw.load();
    auto& reference=standalone::playback_options::reference;
    const bool oldMode=reference.exchange(false);
    b::scopeLive=+[](Id room){return room==17;};
    b::returnBodyAlive=+[](const b::ReturnLocator& row){return g::mem::Resolve(row.handle)==row.body;};
    b::Lease l{};l.scope=scope;l.action=g::LeaseAction(id);l.stage.action=l.action;l.stage.target=grab.target;
    l.copy=c.body[1];l.infected=c.body[2];l.playerHandle=c.actor[1].handle;l.infectedHandle=c.actor[2].handle;
    l.copyId=c.actor[1].id;l.enemyId=c.actor[2].id;l.writer=b::Writer::Authored;
    const auto publish=[&]{l.wire=p.lastPacket=m.sequence;p.seen=m.received;b::PublishLease(l);};
    publish();
    bn::TerminalDraw ref{};
    ref.scope=scope;ref.wire=m.sequence;ref.through=now+100;ref.stage=l.stage;
    ref.rescue=ref.reference=true;
    ref.pair={{},0,c.actor[1],c.actor[2],c.body[1],c.body[2]};
    const auto publishView=[&]{
        if(reference.load())bn::PublishReference(std::make_shared<const bn::TerminalDraw>(ref));
        else b::PublishLease(l);
    };
    bool replace{};
    auto book=std::make_unique<ej::EnemyBook>();
    auto transport=std::make_unique<nr_enemy::Channel>();
    ej::CameraReadFixture::Seed(*book,guest,grab.target);
    nr_enemy::CameraReadFixture::Seed(*transport,guest);
    const auto previousRoom=standalone::enemies::scopeVersion.exchange(scope);
    const auto previousWorld=standalone::enemies::worldActive.exchange(true);
    const auto previousAllowed=native_join::shared.actorAllowed.exchange(true);
    bool standing=true,context=true,dispatch=true;
    Id serial{},late{};
    std::string_view reason;
    std::optional<g::Action> controller=g::Action{};
    std::optional<float> phase=.2f;
    Id target{},calls{},tickMs=now;
    const auto frame=[&](bool isHost=false){
        const auto count=calls;
        const auto* result=g::camera::Frame(p,m,isHost,tickMs,
            [&](Id who,Id clip){
                Check((who==c.actor[0].id&&clip==move.clips[0])||(who==c.actor[2].id&&clip==move.clips[2]),
                      "read exact playing tracks");
                return phase;
            },[&]()->const char*{
                bool busy{};
                if(!standalone::coop_revive::channel.StandingForRescue(&busy)||!standing)
                    return busy?"standing read busy":"players not standing";
                if(!controller)return "helper controller unreadable";
                if(controller->instance)return "helper controller occupied";
                unsigned reads{};
                return g::camera::SceneRefusal(m,scope,guest,*book,*transport,receiver,p,[&]{
                    if(++reads!=3)return tickMs;
                    if(replace)publishView();
                    return tickMs+late;
                },[&]{return context;});
            },
            [&](Id who){++calls;target=who;return dispatch;});
        Check(calls-count<=1,"at most one camera request per sample");
        reason=result;
        g::camera::Record(scope,tickMs,++serial,p,m,result);
        return calls!=count;
    };
    Check(frame()&&target==c.actor[2].id&&frame()&&calls==2,"renew the stock target on consecutive frames");
    const auto checkRow=[&](std::string_view expected){
        std::ostringstream trace,row;
        g::WriteCameraSamples(trace);
        row<<",\"scope\":"<<scope<<",\"grab\":"<<grab.token<<",\"press\":"<<id.press
           <<",\"sequence\":"<<m.sequence<<",\"firstFrame\":"<<serial<<",\"guestTarget\":"<<c.actor[2].id
           <<",\"signedHelperClip\":"<<move.clips[0]<<",\"helperGeneration\":"<<c.actor[0].handle.generation
           <<",\"targetGeneration\":"<<c.actor[2].handle.generation<<",\"result\":\""<<expected<<"\"}]}";
        Check(reason==expected&&trace.str().ends_with(row.str()),"exact last camera trace row");
    };
    checkRow("target submitted");
    const auto contend=[&](auto& lock,std::string_view expected){
        const auto sequence=m.sequence;
        DuringWrite(lock,[&]{return !frame()&&reason==expected;});
        checkRow(expected);
        Check(frame()&&m.sequence==sequence&&p.seen==now&&p.lease!=reference.load()&&p.id==id&&choice.state==g::Step::Started,
            "same signed phase renews on next free frame");
        checkRow("target submitted");
    };
    contend(ej::CameraReadFixture::Lock(*book),"roster read busy");
    contend(nr_enemy::CameraReadFixture::Lock(*transport),"link read busy");
    contend(g::CameraReadFixture::Lock(receiver),"phase read busy");
    contend(standalone::coop_revive::CameraReadFixture::Lock(),"standing read busy");
    late=g::OfferLife+1;Check(!frame(),"phase expires just before submission");late=0;
    checkRow("phase expired during check");
    p.lease=false;Check(!frame(),"lost placement");checkRow("placement missing");p.lease=true;
    std::puts("PASS r602 S1 busy roster, link, phase and standing skip once then renew the same phase");
    DuringWrite(standalone::coop_revive::CameraReadFixture::Lock(),[&]{
        bool busy{};
        return g::successors::PlayerRefusal(c,busy)&&busy;
    });
    std::puts("PASS r675 helper standing check reports revive lock contention separately from down");
    for(bool mode:{false,true}){
        reference.store(mode);p.lease=!mode;publishView();
        Check(frame(),"matching published placement");
        // Pause the real store as it releases its previous draw. The deleter
        // borrows the fixture object only until the writer thread joins.
        auto writer=[&](auto wait){
            bool resumed{};
            const auto pause=[&](const auto*){resumed=wait();};
            if(mode)bn::referenceDraw.store(std::shared_ptr<const bn::TerminalDraw>(&ref,pause));
            else b::drawing.store(std::shared_ptr<const b::Lease>(&l,pause));
            publishView();
            return resumed;
        };
        contend(writer,mode?"reference placement busy":"placement busy");
        replace=true;Check(!frame(),"identical republish during validation skips the request");replace=false;
        checkRow(mode?"reference placement replaced":"placement replaced");
        Check(frame()&&p.id==id&&p.lastPacket==m.sequence,"same press after replacement");
        b::localConflict.store(l.action);Check(!frame(),"competing action");b::localConflict.store(0);
        const auto refuse=[&](auto& field){
            ++field;publishView();Check(!frame(),"changed placement cannot authorize a view");--field;
        };
        refuse(mode?ref.scope:l.scope);refuse(mode?ref.wire:l.wire);
        refuse(mode?ref.stage.action:l.action);refuse(mode?ref.stage.target.occurrence:l.stage.target.occurrence);
        refuse(mode?ref.pair.attacker.handle.generation:l.playerHandle.generation);
        refuse(mode?ref.pair.defender.handle.generation:l.infectedHandle.generation);
        if(mode){
            ref.through=now;publishView();Check(frame(),"reference valid through deadline");
            late=1;Check(!frame(),"reference expires during check");late=0;checkRow("reference placement expired");
            ref.rescue=false;publishView();Check(!frame(),"unrelated reference");
            bn::PublishReference({});
        }else{
            l.roles=2;publishView();Check(!frame(),"enemy alone cannot supply both roles");l.roles=3;
            b::Unpublish();
        }
        Check(!frame(),"cleared placement");
        publish();
        Check(b::Enemy(c.body[2])&&b::Copy(c.body[1]),"ordinary playback remains independent");
    }
    reference.store(false);p.lease=true;
    std::puts("PASS r602 S1 ordinary and reference publication held, zero requests then same press renewal");
    std::puts("PASS r602 S1 replacement, expiry, identity, competing action and cleared placements");
    Check(!frame(true),"host never takes guest camera");
    context=false;Check(!frame(),"partner context");context=true;
    std::swap(p.cast.actor[0],p.cast.actor[1]);Check(!frame(),"seat switch");p.cast=c;
    m.id.grab.victimHost=false;Check(!frame(),"reverse save");m.id=id;
    m.draws[0].clip=move.intro;Check(!frame(),"intro alone");m.draws=draws;
    m.draws[2]={};Check(!frame(),"missing infected");m.draws=draws;
    auto wrong=c;wrong.actor[2].handle.generation=0;p.cast=wrong;Check(!frame(),"missing target identity");p.cast=c;
    std::puts("PASS r602 signed guest target, seats, exact tracks and submission evidence");
    auto disconnected=guest;disconnected.connected=false;transport->LinkState(disconnected);
    Check(!frame()&&!frame(),"disconnect before and after service");checkRow("route stale");
    transport->LinkState(guest);
    Check(receiver.PhaseRefusal(scope+1,m)!=nullptr,"room change rejects old sample");
    standing=false;Check(!frame(),"same body down or terminal");standing=true;
    controller.reset();Check(!frame(),"unreadable controller and missing birth identity");
    controller=g::Action{};Check(frame(),"empty controller with the original playing layers");
    controller=g::Action{1,move.sync,{},0};Check(!frame(),"partial action cannot own camera");
    controller=g::Action{1,move.entry,{},53};Check(!frame(),"generation recovery cannot authorize a stop");
    controller=g::Action{1,67,{},54};Check(!frame(),"direct slot reuse is an unrelated action");
    controller=g::Action{2,67,{},54};Check(!frame(),"moved action with unreadable back pointer");
    controller=g::Action{};Check(frame(),"no action filter remains after replacement");
    std::puts("PASS r602 B1 S1 S2 S5 disconnect, down, failed identity, recovery, unreadable and reused actions");
    dispatch=false;tickMs=10016;
    Check(frame()&&p.seen==10000&&p.lastPacket==m.sequence&&choice.state==g::Step::Started&&p.lease,
        "dispatch after clock advance cannot change the packet clock or press");
    dispatch=true;phase.reset();Check(!frame()&&p.ours==move.clips,"missing phase leaves ordinary layers intact");
    phase=1.f;Check(!frame(),"early local exit with empty controller");
    phase=.3f;tickMs=now-1;Check(!frame(),"reversed sample tickMs");
    tickMs=now+g::OfferLife+1;Check(!frame(),"silent phase expires without changing rescue");
    tickMs=now+32;m=send(g::Step::Phase,tickMs);
    Check(!frame(),"unapplied phase cannot borrow old placement");publish();
    Check(frame()&&p.seen==tickMs&&p.ours==move.clips&&choice.state==g::Step::Started,
          "fresh phase after transient loss resumes without restarting the press");
    std::puts("PASS r602 B3 S4 failed dispatch at 10016, phase loss, same press recovery and unchanged packet time");
    Check(b::Enemy(c.body[2])&&b::Copy(c.body[1])&&!b::localConflict.load(),"both placements after second phase");
    const auto original=c.body[2];const auto handle=c.actor[2].handle;
    std::array<Id,0x100/8> storage{};
    const auto moved=reinterpret_cast<Id>(storage.data());
    f::Store(moved+0x80,handle.slot);f::Store(moved+0x94,handle.generation);f::Store(moved+0xc0,c.actor[2].id);
    f::Store(handle.slot+8,moved);
    Check(!frame(),"moved target cannot reuse stale binding");
    const auto release=send(g::Step::Released,now+48);
    f::Store(handle.slot+8,original);
    Check(!frame()&&choice.Reply(release.id,release.step)&&choice.state==g::Step::Released,
        "release as next packet beats previously sampled phase even after recovery");
    checkRow("phase superseded");
    std::puts("PASS r602 N1 exact frame, press, sequence, target and refusal on the last trace row");
    m=release;Check(!frame(),"signed release requests no view");
    standalone::enemies::scopeVersion.store(previousRoom);
    standalone::enemies::worldActive.store(previousWorld);
    native_join::shared.actorAllowed.store(previousAllowed);
    std::puts("PASS r602 B2 movement before signed release and late phase after handoff");
    b::Unpublish();
    for(unsigned i:{1u,2u}){
        const auto destination=i==1?b::Destination::PlayerStream:b::Destination::RunnerAI;
        b::ReturnLocator row{scope,l.action,1,c.actor[i].id,c.body[i],c.actor[i].handle,destination};
        row.glide.from.position[0]=.35f;b::handbacks.Arm(row,10060);
        g::Pose displayed{};
        Check(b::handbacks.Draw(destination,c.body[i],10070,{},displayed)&&displayed.position[0]>.3f,
            "first ordinary write preserves the displayed rescue position");
        Check(!b::handbacks.Draw(destination,c.body[i],12000,{},displayed),"ordinary handback completes");
    }
    b::PublishLease(l);
    std::array<unsigned char,0x1160> fight{};const auto actionAt=reinterpret_cast<Id>(fight.data());
    f::Store(actionAt+0x1108,g::mem::Seat(0));f::Store(actionAt+0x1118,handle);
    standalone::victim_roots::CheckPhysicalCommit(actionAt);
    Check(b::localConflict.load()==l.action&&!b::Enemy(c.body[2])&&!b::Copy(c.body[1]),
        "real physical attack takes both placements through the production commit");
    b::Unpublish();b::localConflict.store(oldConflict);b::scopeLive=liveBefore;b::returnBodyAlive=aliveBefore;
    if(oldLease)b::PublishLease(*oldLease);
    bn::PublishReference(oldReference);reference.store(oldMode);
    f::Store(g::mem::game+0x41227c0,alias);
    std::puts("PASS r602 B4 published roles, next phase, both handbacks and genuine physical takeover");
    g::HeldObserver held{};held.grab=grab;held.grab.victimHost=false;
    held.cast=c;std::swap(held.cast.actor[0],held.cast.actor[1]);std::swap(held.cast.body[0],held.cast.body[1]);
    held.hold={actionAt,77,{},39};
    std::atomic<std::shared_ptr<const g::NativeSync>> receipt;
    auto resolved=held.cast;resolved.body[2]=moved;f::Store(handle.slot+8,moved);
    Check(g::FollowWitness(held,resolved,scope,receipt)&&held.hold.generation==39&&!receipt.load(),
        "same witnessed grabber moved before acceptance");
    Check(g::SameHeldGeneration(held.hold,{actionAt,77,{},39})&&!g::SameHeldGeneration(held.hold,{actionAt,77,{},40}),"new hold cannot inherit witness");
    held.active={held.grab,10};held.victimIssued=true;held.seen=now;
    receipt.store(std::make_shared<const g::NativeSync>(g::NativeSync{scope,11000,held.active,held.cast,g::Family::Blade,true}));
    resolved.body[2]=original;f::Store(handle.slot+8,original);
    Check(g::FollowWitness(held,resolved,scope,receipt)&&receipt.load()->cast==resolved&&receipt.load()->through==11000&&
          held.seen==now&&held.victimIssued&&held.active.press==10,"same movement after acceptance preserves issuance and deadline");
    auto changed=resolved;++changed.actor[2].handle.generation;
    Check(!g::FollowWitness(held,changed,scope,receipt),"reject a new generation");
    changed=resolved;++changed.actor[2].id;Check(!g::FollowWitness(held,changed,scope,receipt),"reject a new entity");
    changed=resolved;changed.body[1]=moved;Check(!g::FollowWitness(held,changed,scope,receipt),"players stay fixed");
    receipt.store({});resolved.body[2]=moved;f::Store(handle.slot+8,moved);
    Check(!g::FollowWitness(held,resolved,scope,receipt)&&!receipt.load(),"cannot revive a retired reservation");
    f::Store(handle.slot+8,original);
    std::puts("PASS r602 S3 physical victim follows only the same witnessed infected before and after acceptance");
    const auto finish=[&](bool timeout,bool occupied,bool replacement,bool reserved,bool liveRoute){
        auto victim=held;
        const auto clip=victim.grab.Stock(g::Family::Blade).clips[2];
        victim.ours[2]=victim.clips[2]=clip;
        const auto start=std::make_shared<const g::NativeSync>(
            g::NativeSync{scope,11000,victim.active,victim.cast,g::Family::Blade,true});
        if(reserved)receipt.store(start);
        g::Message end{};
        if(!timeout){end.id=victim.active;end.hostDecision=true;end.step=g::Step::Released;}
        const Id at=now+(timeout?351:16);
        f::Store(handle.slot+8,moved);
        auto current=resolved;
        if(replacement){
            ++current.actor[2].id;
            f::Store(moved+0xc0,current.actor[2].id);
        }
        Check(current.Bound(true)&&!victim.cast.Bound(true),"scene moved immediately before end");
        unsigned fades{},lookups{};
        const auto service=[&]{
            g::ServiceHeldObserver(victim,scope,at,end,receipt,liveRoute,[&]{++lookups;return current;},
                [&](const g::Actor& actor,Id body)->std::optional<g::Action>{
                    Check(actor==c.actor[2]&&body==moved,"check controller at the new address only");
                    return occupied?g::Action{actionAt,67,{},54}:g::Action{};
                },[&](Id who,Id layer,float seconds){
                    Check(who==c.actor[2].id&&layer==clip&&seconds==.12f&&receipt.load()==start&&
                        victim.seen==now&&victim.victimIssued,"fade original layer without renewing or reissuing");
                    ++fades;
                });
        };
        service();service();
        Check(lookups==unsigned(liveRoute)&&fades==unsigned(liveRoute&&reserved&&!replacement&&!occupied)&&
              victim.retired==10&&!victim.active.press&&!receipt.load()&&!victim.ours[2]&&victim.seen==now,
              "one final safe fade, retire even on refusal");
        f::Store(moved+0xc0,c.actor[2].id);f::Store(handle.slot+8,original);
    };
    for(bool timeout:{false,true}){
        finish(timeout,false,false,true,true);
        finish(timeout,true,false,true,true);
        finish(timeout,false,true,true,true);
        finish(timeout,false,false,false,true);
        finish(timeout,false,false,true,false);
    }
    std::puts("PASS r602 S2 reverse movement at release or timeout fades once, rejects occupied and replaced bodies");
}
inline void Run(){f::NativeBoundary(&Scene);}
}
