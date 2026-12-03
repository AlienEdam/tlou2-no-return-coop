#pragma once
#include "tests_r61_peer_death_credit.hpp"

namespace r47_shot_tests {
namespace h=standalone::hits;
namespace gc=standalone::guest_combat;
using Id=std::uint64_t;
constexpr h::Scope scope{47001,47002,1,1}; // Independent fixture sessions.
constexpr Id enemy=14514633795161380031ULL, spawn=5454861603677196160ULL;
constexpr Id weapon=0x226cdcf298320a8cULL;
constexpr h::Target target{spawn,2,enemy,enemy};
inline h::Event Shot(){
    h::Event e{scope,20,target,1020.f,h::Cause::Bullet};
    e.health={100.f,0.f};
    e.bullet={weapon,{}, {-.440415f,-.067876f,-.895225f},
              h::BulletWorld{{1067.880981f,-7.278103f,200.136337f,-7.253597f},-.015100f,1,0}};
    return e;
}

struct Scene:host_hit_fixture::Roster {
    bool dead{},waitingForResponse{};
    Id ordered{}, delay{};
    unsigned orders{};
    std::unique_ptr<r61_credit_tests::Fight> fight;
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(Id id,Id,const ej::DeathAction&,Gate gate){
        ej::DeathAttempt result{};
        if(!fight){if(gate(false)&&gate(true))result.issued=Die(id);return result;}
        Check(id==enemy,"the separate guest proof addresses the expected enemy");
        result=fight->Request(gate);
        if(result.issued){++orders;ordered=now;}
        return result;
    }
    ej::EnemyReading ReadEnemy(Id id)const{
        if(id==enemy&&fight){
            auto& a=fight->actor;
            if(a.Dead())return {false,true};
            return {true,false,true,1067.f,-7.f,200.f,static_cast<float>(r61_credit_tests::debit::ReadHp(a.base,a.Address(a.health)))};
        }
        if(id==enemy&&(dead||(ordered&&!waitingForResponse&&now>=ordered+delay)))return {false,true};
        return {true,false,true,1067.f,-7.f,200.f,100.f};
    }
    bool Die(Id id){
        Check(id==enemy&&!orders,"only the original enemy has a terminal order");
        ++orders;ordered=now;return true;
    }
};

struct Fixture {
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    Scene scene;
    h::Channel channel;
    h::HostResolver resolver;
    h::BulletApplication bulletApplication{};
    NavigationActor player{0,71}, victim{2,80};
    alignas(16) std::array<std::uint8_t,0x80> health{};
    bool guest{};
    std::string scenario;
    unsigned debits{},responses{};
    static inline thread_local Fixture* active{};
    std::uintptr_t Component()const{return reinterpret_cast<std::uintptr_t>(health.data());}
    ej::EnemyPage ordinaryDeath{},proof{};

    Fixture(bool join,std::string mode,const ej::Digest& key):guest(join),scenario(std::move(mode)){
        channel.Pair(key);scene.now=GetTickCount64();scene.delay=350;
        if(!guest&&r61_credit_tests::Scenario(scenario))scene.fight=std::make_unique<r61_credit_tests::Fight>(enemy,scenario);
        scene.waitingForResponse=!guest&&scenario=="death-first";
        auto initialize=[&](ej::EnemyBook& b,ej::Role role){
            b.Configure(role,true,ej::EnemyFollow::Off);b.HostAuthority(true);b.Link(scope.run,true);b.EnterStandaloneEncounter();
            for(auto id:std::array<Id,3>{11,12,enemy})b.Spawned(spawn,99,id,scene.now-1000);
            b.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        };
        // Establish the living host/guest bindings before the network fault under test.
        auto other=std::make_unique<ej::EnemyBook>();initialize(*book,guest?ej::Role::Join:ej::Role::Host);
        initialize(*other,guest?ej::Role::Host:ej::Role::Join);
        ej::EnemyPage ordinary;
        const auto localBoot=guest?scope.guestBoot:scope.hostBoot,peerBoot=guest?scope.hostBoot:scope.guestBoot;
        Check(book->Build(scene.now,true,localBoot,peerBoot,ordinary),"the live local roster publishes its first serial");
        Check(other->Build(scene.now,true,guest?scope.hostBoot:scope.guestBoot,guest?scope.guestBoot:scope.hostBoot,ordinary),"living peer page");
        book->Receive(ordinary,scene.now);
        scene.now+=ej::EnemyPollMs+1;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
        auto row=book->TrialView(spawn,2);Check(row.alive&&row.peerAlive&&row.peerId==enemy,"two independent live objects are paired");
        if(guest){
            Id serial=scenario=="other-shot"?19:20;
            book->NoteBullet(row.key,enemy,serial,scene.now,ej::BulletPhase::Begin);
            book->NoteBullet(row.key,enemy,serial,scene.now,ej::BulletPhase::Lethal);
            scene.dead=true;scene.now+=ej::EnemyPollMs+1;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
            Check(book->Build(scene.now,true,scope.guestBoot,scope.hostBoot,ordinaryDeath,&proof)&&ordinaryDeath.serial>ordinary.serial&&proof.count==1&&
                  proof.entries[0].bulletSerial==serial,"the guest's native killed readback supplies the numbered death");
        }
        native::Write(player.Address()+0xc0,Id{111});native::Write(victim.Address()+0xc0,enemy);
        native::Write(victim.Address()+0x610,Component());native::Write(Component(),r31_bullet_tests::Image+gc::HealthVtable);
        native::Write(Component()+0x40,100);native::Write(Component()+0x4c,100);
    }

    h::Observation Inspect(const h::Event& e,const h::Progress& p){
        const auto row=book->TrialView(spawn,2);
        if(e.target!=target||row.key.id!=enemy||row.peerId!=enemy)return {h::Health::Refused};
        auto mirrored=book->MirroredGuestShot(row,enemy);
        if(scene.fight&&!row.killed)return {h::Health::TerminalUnconfirmed,{},0,0,0,0,{},"original shot awaits the local death reading"};
        h::Stamp stamp{row.key.book,victim.handle.generation,victim.handle.slot,Component()};
        int hp{};native::Read(Component()+0x40,hp);
        if(row.killed||scene.dead){
            if(p.issued)return {h::Health::Killed,stamp,row.slot,0,0,debits,mirrored};
            return {mirrored?h::Health::MirroredGuestKill:h::Health::Refused,{},0,0,0,0,mirrored};
        }
        if(scenario=="late-proof"||scenario=="other-shot")
            return {h::Health::TerminalUnconfirmed,{},0,0,0,0,{},"original actor binding retired"};
        return {h::Health::Alive,stamp,row.slot,static_cast<float>(hp),0,debits,mirrored};
    }
    static void __fastcall Debit(void* object,float amount,std::uint8_t,std::uint8_t,std::uint8_t){
        auto& f=*active;
        Check(object==reinterpret_cast<void*>(f.victim.Address())&&amount==100.f&&!f.debits&&!f.scene.orders,"debit the original 100 HP once");
        ++f.debits;native::Write(f.Component()+0x40,0);f.scene.dead=true;
    }
    static void __fastcall Respond(void* object,void* data,void*,std::uintptr_t,std::uintptr_t){
        auto& f=*active;auto raw=reinterpret_cast<std::uintptr_t>(data);const auto hit=gc::ReadNpcBullet(raw);native::Handle who{};
        Check(object==reinterpret_cast<void*>(f.victim.Address())&&!f.responses&&hit.Valid()&&hit.impact==Shot().bullet&&
              hit.raw==1020.f&&native::Read(raw+8,who)&&who==f.player.handle,"original shooter, Beretta, 1020, four-component contact and ray");
        if(f.scene.orders){
            int hp{};native::Read(f.Component()+0x40,hp);
            Check(!f.debits&&hp==100&&gc::ReactionDebit::Block(f.Component(),55,1020.f)&&gc::ReactionDebit::BlockSet(f.Component(),0)&&
                  !gc::ReactionDebit::BlockSet(f.Component(),100)&&!gc::ReactionDebit::Block(f.Component()+16,55,10.f),"the late reaction cannot debit or lower this enemy's health again");
        }else Check(gc::ReactionDebit::Block(f.Component(),gc::FinisherReturn,100.f),"suppress a nested stock debit");
        ++f.responses;f.scene.waitingForResponse=false;
    }
    bool Issue(const h::Event& e,const h::Observation& o,unsigned){
        const bool reactionOnly=o.mirroredGuestShot==e.serial;
        Check(e==Shot()&&(scenario=="hit-first"||scenario=="death-first"),"the original measured shot is the only native submission");
        if(scenario=="death-first")Check(reactionOnly&&scene.orders==1,"proof's death order reached the host first");
        bulletApplication={};gc::ScopedDebit own(o.victim.component);
        using Calls=r43_bullet_tests::Fixture;
        return gc::ApplyWeaponAttack(r31_bullet_tests::Image,e,player.handle,reinterpret_cast<void*>(victim.Address()),
            {Calls::Init,Calls::Destroy,Debit,Respond},[]{return true;},[]{return true;},
            bulletApplication.nativeAttack,&bulletApplication,reactionOnly);
    }
    bool Confirm(const h::Event&,const h::Observation& o)const{return o.state==h::Health::Killed;}
};

// Only the offsets of the order and the confirmed death are known from the host log.
inline void RecordedDeathTiming(){
    using H=h::Health;
    const auto e=Shot();constexpr h::Time start=10000;
    ej::Digest secret{};
    const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
    auto ch=std::make_unique<h::Channel>();ch->Pair(secret);ch->Link(scope,true,start);
    const auto request=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,0);
    ch->Receive(request,start);
    h::HostResolver resolver;host_hit_fixture::Game game;
    const auto advance=[&](h::Time offset,H state,std::optional<Id> shot){
        game.observed.state=state;game.observed.mirroredGuestShot=shot;
        const auto now=start+offset;ch->Link(scope,true,now);
        ch->Drain(now,[&](const h::Event& event,h::Progress& p){return resolver.Step(event,p,game);});
    };
    advance(0,H::TerminalUnconfirmed,{});
    Check(!ch->applied&&!ch->refused&&!game.writes,"a pending terminal native reading stays open");
    advance(1625,H::Alive,20);
    Check(!ch->applied&&!ch->refused&&!game.writes,"the recorded order alone cannot settle a retired actor");
    advance(1828,H::MirroredGuestKill,20);
    unsigned replies{};
    const auto receipt=[&](h::Bytes bytes){
        h::Kind kind{};h::Event received{};unsigned age{};
        Check(h::Decode(key,bytes,kind,received,age)&&kind==h::Kind::Applied&&received==e,"the recorded terminal event receives only its own signed receipt");
        ++replies;
    };
    ch->Flush(start+1828,receipt);
    ch->Receive(request,start+1840);ch->Flush(start+1840,receipt);
    Check(ch->applied==1&&!ch->refused&&!game.writes&&replies==2,"a repeated delivery recovers the same settled hit");
    std::cout<<"PASS r47 recorded host order +1625 ms, confirmed death +1828 ms, single shot receipt\n";
}

inline void Units(){
    RecordedDeathTiming();r61_credit_tests::Units();
    using H=h::Health;using R=h::Result;
    const auto e=Shot();ej::Digest key{};h::Kind kind{};h::Event decoded{};unsigned age{};
    const auto wire=[&](const h::Event& event,unsigned ms){return h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,event,ms);};
    Check(h::Decode(key,wire(e,3650),kind,decoded,age)&&decoded==e&&age==3650,"a late numbered proof keeps full original contact");
    auto nonlethal=e;nonlethal.health.after=1;
    Check(!h::Decode(key,wire(nonlethal,3650),kind,decoded,age)&&!h::Decode(key,wire(e,6000),kind,decoded,age),"ordinary hit and extended receipt have bounded independent lifetimes");
    struct World:host_hit_fixture::Game { };
    World game;h::HostResolver resolver;h::Progress p{};p.bullet.damageWindowClosed=true;
    game.observed.state=H::Alive;game.observed.health=100;
    Check(resolver.Step(e,p,game)==R::Retry&&!game.writes,"an old receipt never starts fresh damage");
    game.observed.state=H::GuestReportedZero;game.observed.health=0;game.observed.mirroredGuestShot.reset();
    Check(resolver.Step(e,p,game)==R::Retry&&!game.writes,"zero HP alone cannot settle this shot");
    game.observed.state=H::Refused;
    Check(resolver.Step(e,p,game)==R::Refused&&!game.writes,"the host's own kill cannot be transferred");
    game.observed.state=H::MirroredGuestKill;game.observed.mirroredGuestShot=0;
    Check(resolver.Step(e,p,game)==R::Refused&&!game.writes,"an unnumbered guest kill cannot take credit");

    auto host=std::make_unique<Fixture>(false,"independent-kill",key);
    auto guest=std::make_unique<Fixture>(true,"independent-kill",key);
    host->scene.dead=true;host->scene.now+=ej::EnemyPollMs+1;
    host->book->AfterStandaloneFrame(host->scene,ej::VmCallSite,1);
    Check(host->book->TrialView(spawn,2).killed,"the host observed its own native kill first");
    for(unsigned repeat=0;repeat<2;++repeat){
        host->book->Receive(guest->ordinaryDeath,host->scene.now);
        host->book->Receive(guest->proof,host->scene.now);
        host->scene.now+=ej::GuestBulletWaitMs+1;
        host->book->AfterStandaloneFrame(host->scene,ej::VmCallSite,1);
        const auto row=host->book->TrialView(spawn,2);
        h::Progress retry{};
        Check(row.killed&&!row.guestDeathReported&&!host->book->MirroredGuestShot(row,enemy)&&
              host->resolver.Step(e,retry,*host)==R::Refused&&!host->scene.orders&&!host->debits&&!host->responses,
              "a guest reporting the same NPC and shot cannot claim an independently confirmed host kill");
    }
}

inline void Endpoint(bool guest,unsigned port,std::string scenario){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"r47 Windows sockets");
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    ej::Digest key{};key[0]=47;ej::Signer signer(key);
    auto f=std::make_unique<Fixture>(guest,scenario,key);Fixture::active=f.get();
    auto& ch=f->channel;const auto start=GetTickCount64();const auto initial=f->scene.now;
    bool queued=false,dropped=false;Id done{},nextProof{};
    while(GetTickCount64()-start<9500){
        const auto elapsed=GetTickCount64()-start;
        const auto now=initial+elapsed;f->scene.now=now;ch.Link(scope,!guest,now);
        if(guest&&!queued){
            for(unsigned i=1;i<20;++i)Check(ch.Queue(scope,{spawn,0,11,11},1.f,now),"prepare earlier event numbers");
            const auto e=Shot();
            Check(ch.QueueMeasuredImpact(scope,target,e.amount,e.bullet,e.health,now)==20,"the guest assigns the original shot number");
            queued=true;
        }
        std::array<std::uint8_t,1024> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf)){
            const auto bytes=h::Bytes(buf).first(static_cast<unsigned>(n));Check(peer.Same(from),"paired endpoint");
            if(h::IsWire(bytes)){ch.Receive(bytes,now);continue;}
            ej::EnemyPage p{};Check(!guest&&bytes.size()==ej::EnemyWireBytes&&signer.Authentic(bytes)&&
                ej::DecodeEnemies(bytes.first(ej::EnemyPayloadBytes),p)&&p.sender==scope.guestBoot&&p.receiver==scope.hostBoot,"signed death proof reaches its host");
            f->book->Receive(p,now);
        }
        if(guest&&elapsed>=nextProof&&(scenario!="hit-first"||elapsed>=250)){
            const auto ordinary=signer.SignEnemies(f->ordinaryDeath), proof=signer.SignEnemies(f->proof);
            Check(udp.Send(peer,ordinary)&&udp.Send(peer,proof),"send the ordinary dead roster and the separate numbered proof");
            nextProof=elapsed+95;
        }
        if(!guest){
            f->book->AfterStandaloneFrame(f->scene,ej::VmCallSite,1);
            if(auto* fight=f->scene.fight.get())fight->Advance(*f->book,f->book->TrialView(spawn,2),enemy);
            ch.Drain(now,[&](const h::Event& event,h::Progress& p){return event.serial==20?f->resolver.Step(event,p,*f):h::Result::Applied;});
        }
        ch.Flush(now,[&](h::Bytes packet){
            const bool shot=packet[3]=='9';
            if(guest&&shot&&scenario=="death-first"&&elapsed<3250)return;
            if(!guest&&shot&&!dropped){dropped=true;return;}
            Check(udp.Send(peer,packet),"send hit or receipt");
            if(guest&&shot)Check(udp.Send(peer,packet),"repeat guest shot");
        });
        if(guest?ch.acknowledged==20:ch.applied+ch.refused==20){
            if(!done)done=now;
            if(guest||now-done>=450){
                const bool creditCase=r61_credit_tests::Scenario(scenario);
                const bool refused=scenario=="other-shot"||(creditCase&&scenario!="nonlethal-retry");
                Check(!ch.expired&&ch.refused==unsigned(refused),"every signed request reaches its intended outcome");
                if(creditCase){
                    unsigned peerCalls{},localHits{};
                    if(!guest){
                        auto& fight=*f->scene.fight;peerCalls=fight.actor.calls;localHits=fight.localHits;
                        const auto row=f->book->TrialView(spawn,2);
                        Check(row.killed&&fight.actor.Dead()&&f->book->MirroredGuestKill(row,enemy)==!refused&&
                              (refused?!f->book->MirroredGuestShot(row,enemy):f->book->MirroredGuestShot(row,enemy)==20),
                              "only the terminal same-body debit can own the independent death and numbered shot");
                        Check(dropped&&peerCalls==(scenario=="nonlethal-retry"?2u:1u)&&localHits==unsigned(scenario=="nonlethal-host")&&
                              fight.checkedSurvivor==(scenario!="retired-readback")&&!f->debits&&!f->responses,
                              "the late guest shot cannot cause an extra debit, response or independent host kill");
                    }
                    std::cout<<"{\"peerDebits\":"<<peerCalls<<",\"hostFinishes\":"<<localHits<<",\"enemies\":"<<f->book->Json()
                             <<",\"hits\":"<<ch.HealthReceiptsJson(true)<<"}\n";Fixture::active=nullptr;return;
                }
                if(!guest)Check(dropped&&f->debits==unsigned(scenario=="hit-first")&&
                    f->responses==unsigned(scenario=="hit-first"||scenario=="death-first")&&
                    f->scene.orders==unsigned(scenario!="hit-first"),"distinct health, reaction and native death counts");
                std::cout<<ch.HealthReceiptsJson(true)<<"\n";Fixture::active=nullptr;return;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("shot 20 timed out in "+scenario+" "+ch.HealthReceiptsJson(true));
}
}
