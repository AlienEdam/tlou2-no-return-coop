#pragma once
#include "shared_death.hpp"
#include "enemy_wound_observer.hpp"

namespace death_settlement_tests {
using namespace shared_death_tests;
inline void Run(){
    using namespace encounter_join;
    // Host-confirmed stalker 1. The guest's first four controller samples were
    // 0, 63, 125 and 188 ms after its first offer; its native death took 26141 ms.
    constexpr Id notice=514611546;
    for(unsigned seat:{1u,2u}){
        Delays delays;
        auto action=move;
        unsigned starts{},ends{},changes{};
        for(unsigned offset:{0u,63u,125u,188u,437u,875u,1313u,1750u,3999u,4000u,10000u,26141u}){
            if(offset>0&&offset<=188)++action.generation;
            Observation sample{action,seat};
            sample.signedPlayback=true;
            auto d=delays.Observe(subject,sample,notice+offset,notice);
            starts+=d.startedOn!=0;ends+=d.endedMove!=0;changes+=d.continued;
            auto read=ClassifyNativeDeath(80,subject.generation,sample,[&](auto){return std::optional{d};},[]{return true;});
            Check((read.state==MeleeAtDeath::LocalPair)==(offset<4000),"only the original notice owns the four-second window");
            if(offset>=4000)Check(read.action.instance==action.instance&&d.expired,"release revalidates the actual stock action");
        }
        Check(starts==1&&ends==1&&changes==3,"four recorded allocations form one hold and one exit on either seat");
        Delays late;
        auto admitted=late.Observe(subject,{move,seat},notice+3900,notice);
        Check(admitted.wait&&!late.Observe(subject,{move,seat},notice+4000,notice).wait,"late first poll keeps the original deadline");
        Delays terminal;
        Observation victim{move,seat};victim.terminalVictim=true;victim.terminalSeat=seat;
        auto released=terminal.Observe(subject,victim,notice+4100,notice);
        Check(released.expired&&released.victimReleased&&!released.wait,"late terminal role never cancels the surviving attacker");
        Delays rescue;
        Observation held{move,seat};held.rescueStruggle=true;held.signedPlayback=true;
        auto freed=rescue.Observe(subject,held,notice+10,notice);
        Check(!freed.wait&&!freed.signedWait,"signed playback does not turn a rescuer's release into a finisher hold");
    }
    std::cout<<"PASS r323 a signed death has one four-second window across controller changes on both seats\n";

    namespace pages=r59_host_death_tests;
    auto recordedHost=std::make_unique<EnemyBook>(),waitingGuest=std::make_unique<EnemyBook>();
    pages::Scene scene;
    pages::Start(*recordedHost,scene);
    scene.dead[0]=true;pages::Frame(*recordedHost,scene,pages::Origin+500);
    const auto terminalPage=pages::Page(*recordedHost,scene,pages::Origin+500);
    const auto sender=recordedHost->Json();
    Check(sender.find("\"built\":1,\"received\":0")!=std::string::npos,"host built a terminal page from a native dead reading");
    waitingGuest->Configure(ej::Role::Join,true,EnemyFollow::Off);waitingGuest->HostAuthority(true);
    waitingGuest->Link(59,true);waitingGuest->EnterStandaloneEncounter();
    const auto receivedAt=pages::Origin+530;
    ej::Digest secret{};secret[0]=71;ej::Signer sign(secret);
    const auto signedPage=sign.SignEnemies(terminalPage);ej::EnemyPage checked{};
    Check(sign.Authentic(signedPage)&&ej::DecodeEnemies(std::span<const std::uint8_t>(signedPage).first(ej::EnemyPayloadBytes),checked),
          "guest verifies the other seat's terminal page before recording arrival");
    pages::Receive(*waitingGuest,checked,receivedAt);
    const auto receiver=waitingGuest->Json();
    Check(receiver.find("\"hostId\":"+std::to_string(pages::Hosts[0])+",\"guestId\":0")!=std::string::npos&&
          receiver.find("\"built\":0,\"received\":2,\"admitted\":1,\"missingLocal\":1")!=std::string::npos,
          "a duplicate authenticated host page and an absent guest occurrence remain distinguishable");
    std::cout<<"PASS r323 host death page delivery remains observable before a guest actor exists\n";

    namespace lc=standalone::lethal_contacts;
    namespace hits=standalone::hits;
    using B=lc::BindingStatus;
    using Actor=r60_death_tests::Enemy;
    namespace gc=standalone::guest_combat;
    constexpr unsigned slot=111;
    constexpr Id image=0x10000000;
    Actor oldBody{},movedBody{};
    oldBody.Init(image,17,70,100);movedBody.Init(image,17,70,100);
    Actor::Put(oldBody.health,0,image+gc::HealthVtable);Actor::Put(movedBody.health,0,image+gc::HealthVtable);
    const lc::Key original{{332,333,2,1},{901,1,17,87},{4,6,Actor::Address(oldBody.entry),Actor::Address(oldBody.health)}};
    const Id oldAddress=gc::VerifiedDeathBody(image,17,original.victim);
    Check(oldAddress==Actor::Address(oldBody.body),"first positive HP belongs to the original retail identity");
    Actor::Put(movedBody.body,0x80,Actor::Address(oldBody.entry));
    oldBody.entry[1]=Actor::Address(movedBody.body);
    auto relocated=original;relocated.victim.component=Actor::Address(movedBody.health);
    const Id movedAddress=gc::VerifiedDeathBody(image,17,relocated.victim);
    Check(movedAddress==Actor::Address(movedBody.body)&&!gc::VerifiedDeathBody(image,17,original.victim),
          "the original handle resolves a new body and only the new stock health component");
    hits::Blow selected{};
    Check(lc::CheckDeathBinding(slot,original,oldAddress)==B::Current,"original component and actor enrolled");
    Check(!lc::Ready(slot,original,0,100,selected),"first notice waits for contact");
    Check(!lc::Ready(slot,relocated,0,26141,selected),"the original exact-stamp lookup never recovers a moved health component");
    Check(lc::CheckDeathBinding(slot,relocated,oldAddress)==B::ComponentChanged&&
          lc::CheckDeathBinding(slot,relocated,0)==B::ComponentChanged,"an in-place swap and unverified body stay refused");
    auto recycled=relocated;++recycled.victim.generation;
    Check(lc::CheckDeathBinding(slot,recycled,movedAddress)==B::IdentityChanged,"recycled actors cannot inherit the death");
    Check(lc::CheckDeathBinding(slot,relocated,movedAddress)==B::Moved&&lc::Ready(slot,relocated,0,4000,selected),
          "one live identity at its verified new body keeps the original contact wait");
    Check(lc::Claim(slot,relocated)&&!lc::Claim(slot,relocated)&&
          lc::CheckDeathBinding(slot,original,oldAddress)==B::Issued,"an issued stock blow never transfers or repeats");
    std::cout<<"PASS r323 verified actor relocation preserves a pending death and rejects reused identities and duplicate blows\n";

    namespace w=standalone::enemy_wounds;
    namespace wire=r262_enemy_wound_delivery_tests;
    for(bool host:{false,true}){
        constexpr Id now=2000;
        auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
        const auto owner=wire::Room(host,now),peer=wire::Room(!host,now);
        tx->Set(owner,now);rx->Set(peer,now);wire::Pair(*tx,*rx,now);
        const auto scope=w::Scope(owner.link);
        const w::Outcome stock[]{wire::Spray(),wire::Injury()};
        for(const auto& observed:stock)
            Check(tx->QueueEffect(scope,wire::A,observed,now,45,now).serial!=0,"stock output queued");
        auto packets=wire::Take(*tx,now);
        wire::Deliver(*rx,packets,now);wire::Deliver(*rx,packets,now);
        Actor fixture{};
        fixture.Init(image,host?wire::A.guestId:wire::A.hostId,70,100);
        Actor::Put(fixture.health,0,image+gc::HealthVtable);
        w::Body body{};body.key.id=fixture.id;body.handle=Actor::Address(fixture.entry);body.generation=6;
        w::WoundFrame frame;
        unsigned presented{};
        rx->Drain(now,[&](const w::Header& h,const w::Outcome& f,Id epoch,unsigned& generation){
            Check(epoch==peer.generation&&h.target==wire::A&&f==stock[h.type==1?0:1],"receiver got the physical stock payload");
            generation=body.generation;
            Check(w::PresentationLife(body,image)==1,"observer's original native component is still living at presentation");
            frame.Remember(h,body,epoch);++presented;
            return w::Verdict{w::Decision::Presented,"stock presentation on living body","fixture stock return"};
        });
        unsigned reads{},zeros{};
        fixture.HP(0);
        auto read=[&](const w::WoundFrame::Applied& a){++reads;return w::PresentationLife(a.body,image);};
        auto note=[&](const w::WoundFrame::Applied& a){++zeros;rx->AfterFrameDeath(a.h,a.epoch,now,a.body.generation);};
        frame.Finish(read,note);frame.Finish(read,note);
        const auto dump=rx->Json();
        Check(presented==2&&reads==2&&zeros==2&&dump.find("\"presentedBeforeSameFrameDeath\":1")!=std::string::npos,
              "two witnessed outputs preceded the native zero on the same body");
        auto stale=body;++stale.generation;frame.Remember({},stale,peer.generation);frame.Finish(read,note);
        Check(zeros==2,"an unavailable or recycled observer cannot supply the zero-HP readback");
    }
    std::cout<<"PASS r323 signed lethal blood and injury precede the measured zero HP on either receiver\n";
}
}
