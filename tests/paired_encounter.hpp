#pragma once
#include "../src/guest_combat.hpp"
#include "melee_hits.hpp"

namespace peer_hit=standalone::hits;
namespace peer_combat=standalone::guest_combat;

// Four native NPCs share a spawner. Occurrences two and three reproduce
// the Jackson health-only finisher and a guest firearm death independently.
struct EncounterEnemyFixture {
    const bool guest,finishingMove;
    static constexpr std::uint64_t JacksonMove=0xC8A90AA45C0DFCFCULL;
    ej::EnemyBook& book=standalone::enemies::book;
    peer_hit::Channel& hits=peer_combat::channel;
    peer_hit::HostResolver resolver;
    bool spawned{},firstHit{},lastHit{},seenReduced{},sawDeath{},otherDead{},droppedReceipt{};
    bool duplicatedRequest{},pendingChange{};
    float health{100.f},nextHealth{};
    unsigned applies{},guestDeaths{};
    bool proofDead{},peerConfirmedProof{},dropProof{},duplicateProof{};
    unsigned mirroredGuestDeaths{},heldPolls{};
    std::uint64_t proofPairedAt{},localPairAt{};
    r30_health_fixture::Source strike;
    float proofHealth{100.f};
    unsigned rawWrites{};
    std::uint64_t hitReceived{};
    r31_bullet_tests::Trigger firearm;
    bool bulletFired{},bulletReceipt{},bulletDuplicated{},bulletDropped{},bulletProofAtWrite{},bulletSettled{};
    unsigned bulletWrites{};float bulletHealth{100.f};
    peer_hit::BulletApplication bulletApplication{};
    std::uint64_t bulletProofAt{},bulletDeathAt{};
    bool rawReceipt{},rawRequestDuplicated{},rawReceiptDropped{},proofAtWrite{},rawDuringPair{},receiptDuringPair{};
    std::uint64_t now{},visibleAt{},deathAt{},hostMarkedAt{};
    NavigationActor player{0,7},victim{2,17};
    alignas(16) std::array<std::uint8_t,0x88> component{};
    peer_hit::Scope dispatchScope{};
    unsigned stockDebits{};
    bool replicaChecked{},secondContact{},seenSecondDebit{};
    unsigned firstReadback{},secondReadback{};
    static inline thread_local EncounterEnemyFixture* dispatching{};

    EncounterEnemyFixture(bool joining,bool finisher):guest(joining),finishingMove(finisher) {
        native::Write(player.Address()+0xc0,std::uint64_t{555});
        native::Write(victim.Address()+0xc0,Id());
        native::Write(victim.Address()+0x610,reinterpret_cast<std::uintptr_t>(component.data()));
    }
    std::uint64_t Id() const {return guest?987:111;}
    std::uint64_t OtherId() const {return guest?654:222;}
    std::uint64_t NativeKillId() const {return guest?1987:31442;}
    std::uint64_t BulletId()const{return guest?3347:r31_bullet_tests::Jackson(finishingMove).hostId;}
    float FirstDamage() const {return finishingMove?12.f:40.f;}
    unsigned ExpectedHits() const {return finishingMove?3u:2u;}
    std::uint64_t Tick() const {return now;}
    bool Paused() const {return false;}
    bool Faulted() const {return false;}
    std::uint64_t Faction(std::uint64_t id) const {return id==ej::PlayerSymbol?3:5;}
    ej::EnemyReading ReadEnemy(std::uint64_t id) const {
        if(id==BulletId()){
            const bool dead=guest?bulletFired:bulletDeathAt&&now>=bulletDeathAt;
            return {!dead,dead,!dead,1,2,3,guest?(bulletFired?0.f:100.f):bulletHealth};
        }
        if(id==NativeKillId())return {!proofDead,proofDead,!proofDead,1,2,3,proofHealth};
        Check(id==Id()||id==OtherId(),"each endpoint reads only its own NPCs");
        const float hp=id==Id()?health:(otherDead?0.f:100.f);
        const bool settling=!guest&&id==Id()&&deathAt&&now<deathAt;
        return {hp>0||settling,hp==0&&!settling,hp>0,1,2,3,hp};
    }
    ej::PeerDeath PeerDeathState(std::uint64_t id){
        if(id!=(guest?OtherId():NativeKillId()))return ej::PeerDeath::Ready;
        if(!localPairAt)localPairAt=now;
        if(now-localPairAt>=600&&(guest||!finishingMove||receiptDuringPair))return ej::PeerDeath::Ready;
        ++heldPolls;return ej::PeerDeath::Paired;
    }
    bool Die(std::uint64_t id) {
        Check(id!=BulletId(),"the exact registered shot owns this native death even when the kill proof arrives first");
        if(id==NativeKillId()){
            Check(!guest&&!proofDead&&heldPolls>=2,"only the host mirrors the guest's independently confirmed kill after its pair ends");
            ++mirroredGuestDeaths;proofDead=true;proofHealth=0;return true;
        }
        Check(guest,"only the guest mirrors these two host roster deaths");
        if(id==OtherId()){
            Check(!otherDead,"host player's kill mirrored exactly once");otherDead=true;
        }else{
            Check(id==Id()&&health>0,"host-confirmed guest kill mirrored once");health=0;
        }
        ++guestDeaths;return true;
    }
    void SetHealth(std::uint64_t id,float to) {
        Check(guest&&id==Id()&&(to==100.f-FirstDamage()||(finishingMove&&seenReduced&&to==76.f)),
              "nonlethal host debit reaches the correct guest copy");
        health=to;
    }
    bool MoveTo(std::uint64_t,std::uint64_t){return false;}
    bool LeashTo(std::uint64_t,float,float,float){return false;}
    bool WalkTo(std::uint64_t,float,float,float){return false;}
    bool OnScreen(float,float,float){return true;}

    peer_hit::Observation Inspect(const peer_hit::Event& e,const peer_hit::Progress& progress) {
        hitReceived=progress.service.received;
        const auto v=book.TrialView(e.target.spawner,e.target.occurrence);
        if(e.cause==peer_hit::Cause::Bullet){
            Check(!guest&&v.key.id==BulletId()&&v.key.run==e.scope.run&&v.key.encounter==e.scope.encounter&&v.paired&&
                  v.peerId==3347&&e.target==peer_hit::Target{921,3,3347,BulletId()},"the bullet reaches only the fourth paired enemy");
            const auto reading=ReadEnemy(BulletId());
            return {reading.killed?peer_hit::Health::Killed:peer_hit::Health::Alive,{v.key.book,88,0x9000,0xa000},v.slot,reading.health,0,bulletWrites};
        }
        if(e.cause==peer_hit::Cause::HealthOnly){
            Check(!guest&&v.paired&&v.key.run==e.scope.run&&v.key.encounter==e.scope.encounter&&v.key.id==NativeKillId()&&
                  e.target==peer_hit::Target{921,2,1987,31442}&&v.peerId==1987&&!v.friendly,"health-only hit resolves the third signed enemy pair");
            if(proofDead)return {book.MirroredGuestKill(v,e.target.guestId)?peer_hit::Health::MirroredGuestKill:peer_hit::Health::Refused};
            const auto state=v.guestDeathReported&&!proofHealth?peer_hit::Health::GuestReportedZero:peer_hit::Health::Alive;
            return {state,{v.key.book,57,0x7000,0x8000},v.slot,proofHealth,0,rawWrites};
        }
        Check(!guest&&v.paired&&v.key.id==Id()&&v.peerId==987&&e.target.hostId==Id()&&
              e.target.guestId==v.peerId,"host resolves both IDs on the intended occurrence");
        const auto reading=ReadEnemy(Id());
        if(health==0&&!reading.killed)return {};
        return {reading.killed?peer_hit::Health::Killed:peer_hit::Health::Alive,
                {v.key.book,victim.handle.generation,victim.handle.slot,reinterpret_cast<std::uintptr_t>(component.data())},
                v.slot,health,0,applies};
    }
    bool Issue(const peer_hit::Event& event,const peer_hit::Observation& observation,unsigned amount) {
        if(event.cause==peer_hit::Cause::Bullet){
            const auto row=book.TrialView(921,3);
            const auto shot=r31_bullet_tests::Jackson(finishingMove);
            Check(!bulletWrites&&row.alive&&amount==static_cast<unsigned>(shot.amount),"each signed firearm collision issues once on a living counterpart");
            bulletProofAtWrite=row.guestDeathReported;
            Check(bulletProofAtWrite==finishingMove,"the two Jackson guns are exercised in their respective original message orders");
            Check(book.ReserveHostHitDeath(row,row.peerId,now,event.serial),"the pending death admits this exact signed shot");
            r32_bullet_tests::Replay replay{event,bulletApplication,bulletHealth,bulletWrites};
            JacksonReplicaDispatch(event.scope,row,&replay);
            book.NoteBullet(row.key,row.peerId,event.serial,now,ej::BulletPhase::HostApplied);
            if(bulletHealth==0.f){
                Check(peer_combat::ConfirmAppliedPlayerDebit(event,row,observation.victim.generation,hitReceived,now,observation.health,bulletHealth),
                      "the signed bullet and its matching host health readback prove the physical kill");
                bulletDeathAt=now+160;
            }
            return true;
        }
        if(event.cause==peer_hit::Cause::HealthOnly){
            Check(amount==50000&&!event.move&&!rawWrites&&!proofDead,"one health-only write reaches a still-existing host enemy");
            const auto row=book.TrialView(event.target.spawner,event.target.occurrence);
            proofAtWrite=row.guestDeathReported;rawDuringPair=heldPolls>0&&localPairAt>0;
            Check(proofAtWrite==finishingMove&&rawDuringPair==finishingMove,"both delivery orders must preserve distinct health and death results");
            Check(row.peerKilled,"both delivery orders published the guest's dead roster row before its replayed strike");
            JacksonReplicaDispatch(event.scope,row);
            Check(!peer_combat::ConfirmAppliedPlayerDebit(event,row,observation.victim.generation,hitReceived,now,observation.health,proofHealth),
                  "the signed amount alone cannot credit the still-living host target");
            proofHealth=(std::max)(0.f,proofHealth-static_cast<float>(amount));++rawWrites;
            Check(peer_combat::ConfirmAppliedPlayerDebit(event,row,observation.victim.generation,hitReceived,now,observation.health,proofHealth),
                  "the exact player-owned host debit supplies the missing HP evidence on the legacy wire");
            return true;
        }
        Check(!pendingChange&&applies<ExpectedHits()&&!otherDead,"a delayed health read cannot issue the native action twice");
        if(event.cause==peer_hit::Cause::Finisher){
            Check(finishingMove&&applies==2&&seenSecondDebit,"melee finish struck the intended enemy");
            nextHealth=0;
        }else{
            Check(amount==static_cast<unsigned>(finishingMove||!applies?FirstDamage():100.f-FirstDamage()),"owner hit carries the measured amount");
            if(finishingMove){
                Check(applies==0?(event.cause==peer_hit::Cause::StockMelee&&!event.move):
                                 (event.cause==peer_hit::Cause::Melee&&event.move==JacksonMove),
                      "host credits two 12-point hits even when only the second has a move name");
            }
            nextHealth=(std::max)(0.f,health-static_cast<float>(amount));
        }
        ++applies;pendingChange=true;visibleAt=now+130;
        return true;
    }
    bool Confirm(const peer_hit::Event& event,const peer_hit::Observation&) {
        if(event.cause==peer_hit::Cause::Bullet)return ReadEnemy(BulletId()).killed&&book.ConfirmHostDeath(book.TrialView(921,3).key,now);
        Check(ReadEnemy(Id()).killed&&event.target.hostId==Id(),"only a confirmed host death is published");
        return book.ConfirmHostDeath(book.TrialView(event.target.spawner,event.target.occurrence).key,now);
    }
    static std::uint8_t __fastcall StockContact(void* event,void* actor) {
        auto* f=dispatching;
        Check(f&&event&&reinterpret_cast<std::uintptr_t>(actor)==f->victim.Address(),"stock event keeps its target");
        const auto componentAddress=reinterpret_cast<std::uintptr_t>(f->component.data());
        Check(peer_combat::CaptureDebit(f->dispatchScope,f->player.handle,componentAddress,f->FirstDamage(),f->now),
              "game-reported debit belongs to the specific guest contact");
        ++f->stockDebits;
        return 73;
    }
    bool Contact(const nr_enemy::View& view,const peer_hit::Scope& scope,float amount,bool finishing) {
        // Feed precisely the native actor, handle and health-component shapes
        // accepted by the production capture callbacks. No direct Queue call.
        constexpr std::uintptr_t image=0x140000000ULL;
        const auto hp=reinterpret_cast<std::uintptr_t>(component.data());
        native::Write(hp,image+peer_combat::HealthVtable);native::Write(hp+0x40,static_cast<int>(health));
        native::Write(hp+0x4c,100);
        auto& copies=peer_combat::copies;
        copies.Select(scope);copies.Remember(scope,view,peer_combat::Identify(victim.Address()));
        const auto count=hits.queued.load();
        if(finishing){
            constexpr auto move=peer_combat::Sid("fist-kick-face-kill-sync");
            peer_combat::ObserveAction(copies,scope,player.handle,view,move,555,view.key.id,now);
            peer_combat::CaptureFinisher(copies,hits,scope,player.handle,image,hp,amount,0x1d4fbdb,0x10000,now);
        }else{
            alignas(16) std::array<std::uint8_t,0x140> bytes{};
            const auto ev=reinterpret_cast<std::uintptr_t>(bytes.data());
            native::Write(ev+8,player.handle);
            if(!firstHit||finishingMove){
                if(finishingMove){
                    if(firstHit)Check(peer_combat::ObserveAction(copies,scope,player.handle,view,JacksonMove,555,view.key.id,now),
                        "the guest recorded its own attack and the matching enemy");
                    native::Write(ev,image+peer_combat::HitEvent2);native::Write(ev+0x18,std::uint32_t{1});
                    native::Write(ev+0x40,amount);
                }else native::Write(ev,image+0x1234); // a form without a decoded amount
                dispatchScope=scope;dispatching=this;
                const auto result=peer_combat::RunContact(copies,hits,scope,player.handle,image,ev,victim.Address(),now,StockContact);
                dispatching=nullptr;
                Check(result==73&&stockDebits==(firstHit?2u:1u),"the stock dispatcher supplied one debit per real contact");
            }else{
                native::Write(ev,image+peer_combat::HitEvent);native::Write(ev+0x40,amount);
                peer_combat::CaptureEvent(copies,hits,scope,player.handle,image,ev,victim.Address(),now);
            }
        }
        Check(hits.queued==count+1,"verified guest callback produced exactly one request");
        return true;
    }
    static bool HealthOnly(peer_hit::Bytes bytes){
        return bytes.size()==peer_hit::Datagram{}.size()&&peer_hit::IsWire(bytes)&&bytes[6]==static_cast<unsigned>(peer_hit::Cause::HealthOnly);
    }
    bool ReceiveHits(peer_hit::Bytes bytes,std::uint64_t at){
        const bool raw=HealthOnly(bytes);
        const bool gun=peer_hit::IsWire(bytes)&&bytes.size()==peer_hit::BulletDatagram{}.size()&&bytes[3]=='5';
        if(gun&&!guest&&finishingMove&&(!bulletProofAt||at-bulletProofAt<ej::EnemyPollMs+30))return true;
        if(raw&&!guest&&(finishingMove?!heldPolls:!book.TrialView(921,2).peerKilled))return true;
        const auto before=hits.acknowledged.load();
        const bool handled=hits.Receive(bytes,at);
        if(raw&&guest&&bytes[4]==static_cast<unsigned>(peer_hit::Kind::Applied)&&hits.acknowledged>before)rawReceipt=true;
        if(gun&&guest&&bytes[4]==static_cast<unsigned>(peer_hit::Kind::Applied)&&hits.acknowledged>before)bulletReceipt=true;
        return handled;
    }
    template<class Send> void TransmitHits(std::uint64_t at,Send&& send) {
        hits.Flush(at,[&](auto bytes){
            if(bytes[3]=='5'){
                if(guest&&!bulletDuplicated){bulletDuplicated=true;send(bytes);}
                if(!guest){
                    Check(bytes[4]==static_cast<unsigned>(peer_hit::Kind::Applied),"the host measured the real shot result");
                    if(!bulletDropped){bulletDropped=true;return;}
                    bulletReceipt=true;
                }
                send(bytes);return;
            }
            if(HealthOnly(bytes)){
                if(guest&&!rawRequestDuplicated){rawRequestDuplicated=true;send(bytes);}
                if(!guest){
                    Check(bytes[4]==static_cast<unsigned>(peer_hit::Kind::Applied),"the signed host acknowledged the health result");
                    if(!rawReceiptDropped){rawReceiptDropped=true;return;}
                    rawReceipt=true;
                    if(localPairAt&&!proofDead)receiptDuringPair=true;
                }
                send(bytes);return;
            }
            if(!guest&&!droppedReceipt){droppedReceipt=true;return;}
            if(guest&&!duplicatedRequest){duplicatedRequest=true;send(bytes);}
            send(bytes);
        });
    }
    void Step(ej::Session& session,bool encounter,std::uint64_t tick,bool canAttack) {
        now=tick;
        const auto seq=session.CurrentSeq();book.Link(seq,session.Following());
        if(encounter&&seq)book.EnterStandaloneEncounter();
        const auto epoch=book.TrialEpoch();
        const peer_hit::Scope scope{guest?session.PeerBoot():session.Boot(),guest?session.Boot():session.PeerBoot(),seq,epoch};
        hits.Link(scope,!guest,now,encounter&&session.PeerPresent(now)&&session.Following());
        if(!encounter||!epoch||!session.Following())return;
        if(!spawned){book.Spawned(921,71,Id(),now);book.Spawned(921,72,OtherId(),now);book.Spawned(921,73,NativeKillId(),now);book.Spawned(921,74,BulletId(),now);spawned=true;}
        if(!guest){
            book.ObserveHostGeneration(book.TrialView(921,2),57,now);
            book.ObserveHostGeneration(book.TrialView(921,3),88,now);
        }
        if(pendingChange&&now>=visibleAt){
            health=nextHealth;pendingChange=false;
            if(health==0)deathAt=now+120;
        }
        book.AfterStandaloneFrame(*this,ej::VmCallSite,1);
        const auto independent=book.TrialView(921,2);
        // This physical pair exists before the hit service can read back the lethal debit.
        // Observing it must never require granting roster credit to a bare guest notice.
        if(!guest&&finishingMove&&independent.guestDeathReported&&!rawWrites){
            Check(!proofDead&&proofHealth==100.f&&!mirroredGuestDeaths,"the unlinked notice preserves the original living host NPC");
            PeerDeathState(NativeKillId());
        }
        if(independent.paired&&independent.peerAlive&&independent.alive&&!independent.friendly&&!proofPairedAt)proofPairedAt=now;
        if(guest&&proofPairedAt&&now-proofPairedAt>=600&&!proofDead&&independent.alive&&independent.peerAlive){
            Check(book.HostReportsLivingCopy(independent.key,scope.hostBoot,scope.guestBoot,independent.peerId,now)&&
                  !book.HostReportsLivingCopy(independent.key,scope.hostBoot,scope.guestBoot+1,independent.peerId,now),
                  "an untouched bound infected has fresh host-alive protection only in its own two-seat room");
            strike.Run(peer_combat::copies,hits,scope,player,independent,now,r30_health_fixture::StockResult::Full);
            int after{};Check(native::Read(strike.Hp()+0x40,after)&&after==0,"the stock guest contact depleted its own enemy");
            proofHealth=static_cast<float>(after);proofDead=true;
        }
        if(proofPairedAt&&independent.paired&&independent.killed&&!independent.peerAlive)peerConfirmedProof=true;
        const auto bulletTarget=book.TrialView(921,3);
        if(guest&&guestDeaths==2&&peerConfirmedProof&&rawReceipt&&!bulletFired&&bulletTarget.alive&&bulletTarget.peerAlive){
            firearm.Fire(r31_bullet_tests::Jackson(finishingMove),peer_combat::copies,hits,scope,player,bulletTarget,now);
            bulletFired=true;
        }
        if(!guest&&bulletTarget.guestDeathReported&&!bulletProofAt)bulletProofAt=now;
        if(bulletTarget.killed&&bulletTarget.peerKilled)bulletSettled=true;
        const auto target=book.TrialView(921,0),other=book.TrialView(921,1);
        if(!target.paired||!other.paired)return;
        Check(target.key.id==Id()&&target.peerId==(guest?111u:987u)&&
              other.key.id==OtherId()&&other.peerId==(guest?222u:654u),"both peer spawns map to distinct local NPCs");
        if(health==100.f-FirstDamage()){seenReduced=true;firstReadback=static_cast<unsigned>(health);}
        if(finishingMove&&health==76.f){seenSecondDebit=true;secondReadback=static_cast<unsigned>(health);}
        if(!guest&&finishingMove&&canAttack&&!replicaChecked&&target.alive&&target.peerAlive&&standalone::enemies::CurrentLink().Fresh(now)){
            JacksonReplicaDispatch(scope,target);
            replicaChecked=true;
        }
        if(ReadEnemy(Id()).killed&&seenReduced)sawDeath=true;
        if(guest&&target.alive&&canAttack){
            if(!firstHit)firstHit=Contact(target,scope,FirstDamage(),false);
            else if(finishingMove&&seenReduced&&!secondContact)secondContact=Contact(target,scope,12.f,false);
            else if((finishingMove?seenSecondDebit:seenReduced)&&!lastHit)lastHit=Contact(target,scope,health,finishingMove);
        }
        hits.Drain(now,[&](const peer_hit::Event& e,peer_hit::Progress& p){return resolver.Step(e,p,*this);});
        // Player one's own native kill takes place only *after* P2's kill has
        // landed on P1. The two deaths must travel by their respective paths.
        if(!guest&&sawDeath&&applies==ExpectedHits()&&!otherDead){
            if(!hostMarkedAt)hostMarkedAt=now;
            if(now-hostMarkedAt>=150)otherDead=true;
        }
    }
    bool Complete()const {
        if(!sawDeath||!otherDead||!peerConfirmedProof||heldPolls<2||mirroredGuestDeaths!=(guest?0u:1u)||!rawReceipt||!bulletReceipt||!bulletSettled)return false;
        if(guest)return bulletDuplicated&&rawRequestDuplicated&&dropProof&&duplicateProof&&lastHit&&guestDeaths==2&&hits.acknowledged==ExpectedHits()+2&&hits.refused==0&&duplicatedRequest&&
            stockDebits==(finishingMove?2u:1u);
        return bulletWrites==1&&bulletDropped&&rawWrites==1&&rawReceiptDropped&&(!finishingMove||receiptDuringPair)&&applies==ExpectedHits()&&hits.applied==ExpectedHits()+2&&
            hits.retried>0&&hits.duplicates>0&&droppedReceipt&&(!finishingMove||replicaChecked);
    }
    std::string HitEvidence()const {
        const auto proof=" guestNativeKillSeen="+std::to_string(peerConfirmedProof)+" nativeKillMirrored="+std::to_string(mirroredGuestDeaths)+
            " localPairPolls="+std::to_string(heldPolls)+" proofDropped="+std::to_string(dropProof)+" proofDuplicated="+std::to_string(duplicateProof)+
            " healthOnlyWrites="+std::to_string(rawWrites)+" rawReceipt="+std::to_string(rawReceipt)+" proofAtWrite="+std::to_string(proofAtWrite)+
            " rawDuringPair="+std::to_string(rawDuringPair)+" receiptDuringPair="+std::to_string(receiptDuringPair)+
            " requestDuplicated="+std::to_string(rawRequestDuplicated)+" firstReceiptDropped="+std::to_string(rawReceiptDropped)+
            " rawReplicaBlocked="+std::to_string(peer_combat::hostReplicaHealthOnlyBlocked.load())+" healthReceipts="+hits.HealthReceiptsJson()+
            " bulletWrites="+std::to_string(bulletWrites)+" bulletConfirmed="+std::to_string(bulletSettled)+" bulletProofFirst="+std::to_string(bulletProofAtWrite)+
            " duplicateBulletRequest="+std::to_string(bulletDuplicated)+" lostBulletReceipt="+std::to_string(bulletDropped)+
            " physicalBulletBlocked="+std::to_string(peer_combat::hostReplicaBulletBlocked.load())+" bulletReceipts="+hits.HealthReceiptsJson(true);
        if(!finishingMove)return proof;
        return proof+" jacksonHp="+std::to_string(firstReadback)+","+std::to_string(secondReadback)+
            " jacksonTotal="+std::to_string((guest?hits.acknowledged.load():hits.applied.load())-2)+
            " jacksonBlocked="+std::to_string(peer_combat::hostReplicaMeleeBlocked.load());
    }
};
