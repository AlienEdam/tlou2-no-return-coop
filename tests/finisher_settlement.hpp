#pragma once
#include "finisher_contacts.hpp"

namespace finisher_tests {
using namespace standalone;
namespace h=hits;
namespace tf=terminal_finisher;
namespace melee=r97_melee;
using Wire=std::vector<std::uint8_t>;
inline const ej::Digest testKey{19,27,8};
inline h::Event Contact(const RecordedContact& c){
    h::Event e{{c.hostBoot,c.guestBoot,c.run,c.encounter},c.serial,{c.spawner,c.occurrence,c.guestId,c.hostId},
               c.loss,h::Cause::MeasuredMelee};
    e.health={c.loss,0};e.blow={c.weapon,0,{},{},h::BlowCause::Finisher,h::BlowDetail::MissingPart};
    e.finisher={c.episode,c.wire,c.move,c.phase,c.guestGeneration,static_cast<std::uint8_t>(c.role)};
    return e;
}
inline Wire HitWire(const h::Event& e){
    constexpr std::string_view label="Standalone-r23-guest-enemy-hit";
    const auto key=ej::Hmac(testKey,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    const auto bytes=h::Encode<h::HealthDatagram>(key,h::Kind::Request,e,0);
    return h::EncodeBlow(key,bytes,e.blow,e.finisher);
}
// Serialize the archived guest's ordered stage independently of the production decoder.
// Offer and END are distinct signed packets. A client that omits the new capability still sees NRD1.
inline Wire StageWire(const RecordedContact& value,const RecordedStage* following=nullptr){
    auto c=value;const bool end=following&&following->ended;
    if(following){
        const auto& s=*following;
        c.wire=s.wire;c.episode=s.episode;c.move=s.move;c.root=s.root;c.previous=s.previous;c.phase=s.phase;
        c.playerClip=s.playerClip;c.victimClip=s.victimClip;c.victimMove=s.victimMove;
        c.playerAllocation=s.playerAllocation;c.victimAllocation=s.victimAllocation;c.role=s.role;
    }
    nr_enemy::pose::Out w;w.Put(0x3144524e,4);w.Put(6,1);w.Put(0,1);w.Put(0,1);w.Put(0,1);
    w.Put(c.hostBoot,8);w.Put(c.guestBoot,8);w.Put(c.run,4);w.Put(c.encounter,4);w.Put(c.wire,8);
    w.Put(c.spawner,8);w.Put(c.occurrence,2);w.Put(0,1);w.Put(4u+(end?2u:0u)+(c.phase?8u:0u),1);
    w.Put(c.hostId,8);w.Put(c.guestId,8);w.Put(c.move,8);w.Put(0,8);w.Put(c.episode,8);
    w.Put(c.move,8);w.Put(c.playerClip,8);w.Put(c.playerAllocation,4);w.Put(c.role,1);
    w.Put(c.victimMove,8);w.Put(c.victimClip,8);w.Put(c.victimAllocation,4);w.Put(1-c.role,1);
    if(c.phase){w.Put(c.root,8);w.Put(c.previous,8);w.Put(c.phase,4);}
    const auto mac=nr_enemy::Signer{testKey}.Mac(w.bytes);w.bytes.insert(w.bytes.end(),mac.begin(),mac.end());return w.bytes;
}
inline const RecordedStage& OriginalEnd(const RecordedContact& c){
    for(const auto& s:followingStages)if(s.contactWire==c.wire&&s.episode==c.episode&&s.ended)return s;
    throw std::runtime_error("missing recorded END");
}
struct Controller {
    guest_combat::Actor actor{};victim_roots::Action action{};std::array<native::Handle,4> roles{};
    bool operator==(const Controller&)const=default;
};
struct Host : host_hit_fixture::Roster {
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    h::Channel channel;h::HostResolver resolver;
    melee::Messages stages{melee::Stream::PlayerDodges};
    nr_enemy::Link link{};
    h::Event e;tf::Binding bound{};std::array<Controller,3> actors{};
    float hp,entryHp{};unsigned originalGeneration,writes{},deaths{},advances{},ordinary{};
    bool terminal{},unconfirmed{},stable{true},injectedRefusal{};
    static inline Host* active{};
    explicit Host(const RecordedContact& c):e(Contact(c)),hp(c.hp),originalGeneration(c.generation){
        now=c.at-1500;active=this;link={c.hostBoot,c.guestBoot,c.run,c.encounter,now,true,true,true};
        book->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);
        book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);book->Link(c.run,true);book->EnterStandaloneEncounter();
        for(unsigned i=0;i<=c.occurrence;++i)book->Spawned(c.spawner,99,c.hostId-c.occurrence+i,now);
        book->AfterStandaloneFrame(*this,ej::VmCallSite,1);
        ej::EnemyPage live{};live.role=ej::Role::Join;live.sender=c.guestBoot;live.receiver=c.hostBoot;
        live.seq=c.run;live.epoch=c.encounter;live.serial=1;live.total=live.count=1;
        auto& target=live.entries[0];target.id=c.guestId;target.flags=ej::EnemyAlive;target.occurrence=c.occurrence;
        target.spawner=c.spawner;target.health=c.loss;
        book->Receive(live,now);now+=ej::EnemyPollMs+1;book->AfterStandaloneFrame(*this,ej::VmCallSite,1);
        auto row=Row();book->ObserveHostGeneration(row,c.generation,now);row=Row();
        Check(row.alive&&row.paired&&row.observedHostGeneration==c.generation,"replay roster bound original life");
        bound={{row.key.book,c.generation,0x11000,0x22000},0x33000};
        actors[0].actor={{bound.stamp.entry,c.generation},c.hostId};actors[1].actor={{0x44000,12},221};
        actors[2].actor={{0x55000,14},223};SetRole(c.occupied);SetRecordedRoles(c.wire);
        channel.Pair(testKey);now=c.at;Link(true);
        tf::lookup=[](std::uint64_t spawn,std::uint16_t ordinal){return active->book->TrialView(spawn,ordinal);};
        auto sign=[](h::Bytes b){return nr_enemy::Signer{testKey}.Mac(b);};
        auto send=[&](h::Bytes bytes){Wire peer(bytes.begin(),bytes.end());
            peer[5]=0;const auto mac=sign(h::Bytes(peer).first(peer.size()-32));std::copy(mac.begin(),mac.end(),peer.end()-32);
            if(bytes[6]!=0xb9)ReceiveStage(peer);return true;};
        stages.Send<melee::PlayerCatalogue::IncludeTerminalRoles>(link,1,now,sign,send,true);
        Check(!stages.SupportsTerminalFinisher(1),"prior peer capabilities leave terminal extension off");
        nr_enemy::pose::Out receipt;receipt.Put(0x3144524e,4);receipt.Put(5,1);receipt.Put(0,1);receipt.Put(0xb9,1);receipt.Put(0,1);
        receipt.Put(c.hostBoot,8);receipt.Put(c.guestBoot,8);receipt.Put(c.run,4);receipt.Put(c.encounter,4);receipt.Put(1,8);
        const auto tag=sign(receipt.bytes);receipt.bytes.insert(receipt.bytes.end(),tag.begin(),tag.end());ReceiveStage(receipt.bytes);
        Check(stages.SupportsTerminalFinisher(1),"scope-bound terminal capability negotiated");
    }
    nr_enemy::View Row()const{return book->TrialView(e.target.spawner,e.target.occurrence);}
    void Link(bool enabled){link.at=now;channel.Link(e.scope,true,now,true,false,true,enabled);}
    void ReceiveStage(h::Bytes bytes){
        auto verify=[](h::Bytes wire,h::Bytes tag){const auto mac=nr_enemy::Signer{testKey}.Mac(wire);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
        link.at=now;stages.Receive(bytes,link,1,now,verify);
    }
    void ExpectAppliedAck(){
        unsigned count{};
        channel.Flush(now,[&](h::Bytes bytes){
            constexpr std::string_view label="Standalone-r23-guest-enemy-hit";
            const auto key=ej::Hmac(testKey,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
            h::Kind kind{};h::Event receipt{};unsigned age{};
            Check(h::Decode(key,bytes,kind,receipt,age)&&kind==h::Kind::Applied&&receipt==e,"authenticated terminal receipt");
            ++count;
        });
        Check(count==1,"one signed hit acknowledgement");
    }
    void SetRole(Physical role){
        for(auto& a:actors){a.action={};a.roles={};}
        if(role==Physical::Target||role==Physical::Role){
            auto& victim=actors[0];auto& local=actors[1];victim.action.instance=local.action.instance=0x66000;
            const unsigned player=role==Physical::Target?1:0;
            victim.roles[player]=local.actor.handle;victim.roles[1-player]=victim.actor.handle;local.roles=victim.roles;
        }
    }
    void SetRecordedRoles(std::uint64_t wire){
        for(const auto& capture:occupancies)if(capture.wire==wire){
            for(unsigned i=0;i<actors.size();++i){
                auto& a=actors[i];a.action={};a.roles={};const auto& r=capture.actors[i];
                if(r.move){a.action.instance=0x66000u+256u*i;a.action.name=r.move;}
                if(r.attacker>=0)a.roles[0]=actors[static_cast<unsigned>(r.attacker)].actor.handle;
                if(r.defender>=0)a.roles[1]=actors[static_cast<unsigned>(r.defender)].actor.handle;
            }
        }
    }
    std::optional<h::Result> AdmitFinisher(const h::Event& hit,h::Progress& p){
        return tf::Admit(*book,hit,p,Row(),now,[&](tf::Binding& b,float& value){b=bound;value=hp;});
    }
    h::Observation Inspect(const h::Event&,const h::Progress&){return {h::Health::Alive,bound.stamp,Row().slot,hp};}
    bool Issue(const h::Event&,const h::Observation&,unsigned){++ordinary;return false;}
    bool Confirm(const h::Event&,const h::Observation&){return false;}
    void Drain(){Link(true);channel.Drain(now,[&](const h::Event& hit,h::Progress& p){return resolver.Step(hit,p,*this);});}
    void CheckWave(){
        auto key=book->OrderedKey(e.scope.run,e.scope.encounter,e.target.spawner,e.target.occurrence);
        const bool closed=book->WaveTerminal(key,e.target.hostId,false);
        Check(!terminal||closed,"wave credit survives refusal or delayed readback");
        if(closed&&!terminal)++advances;terminal=closed;
    }
    void Notice(){
        ej::EnemyPage p{};p.guestDeaths=true;p.role=ej::Role::Join;p.sender=e.scope.guestBoot;p.receiver=e.scope.hostBoot;
        p.seq=e.scope.run;p.epoch=e.scope.encounter;p.total=p.count=1;
        auto& r=p.entries[0];r.spawner=e.target.spawner;r.occurrence=e.target.occurrence;r.id=e.target.guestId;
        r.deathTarget=e.target.hostId;r.flags=ej::EnemyDead;book->Receive(p,now);CheckWave();
    }
    ej::EnemyReading ReadEnemy(std::uint64_t id)const{
        return id==e.target.hostId?ej::EnemyReading{hp>0||unconfirmed,hp==0&&!unconfirmed,true,1,2,3,hp}:reading;
    }
    std::optional<ej::EnemyReading> ReadHeldEnemyLife(std::uint64_t id,unsigned gen)const{
        if(gen!=bound.stamp.generation)return {};return ReadEnemy(id);
    }
    static std::uint8_t __fastcall Stock(void* event,void* victim){
        auto& self=*static_cast<Host*>(victim);auto* packet=static_cast<std::uint8_t*>(event);
        float amount{};std::uint64_t weapon{},joint{};std::memcpy(&amount,packet+0x40,4);
        std::memcpy(&weapon,packet+0x20,8);std::memcpy(&joint,packet+0x50,8);
        Check(weapon==self.e.blow.weapon&&!joint&&amount==lethal_blow::Lethal,"signed weapon-only stock lethal packet");
        self.entryHp=self.hp;++self.writes;if(!self.unconfirmed)self.Attack(amount);return 1;
    }
    void Attack(float amount){
        const float before=hp;hp=(std::max)(0.f,hp-amount);
        if(before>0&&hp==0)++deaths;
    }
    template<class Current> ej::DeathAttempt MirrorPeerDeath(std::uint64_t,std::uint64_t,const ej::DeathAction&,Current current){
        const auto row=Row();const auto claim=tf::journal.Get(row.slot,tf::Identity(e.scope,e.target,row),row.terminalFinisher);
        ej::DeathAttempt outcome{};outcome.recheckBeforeDamage=true;
        if(!claim.event.serial)return outcome;
        outcome.issued=tf::Service(row.slot,claim,bound,hp,[&](h::Stamp prior){return stable&&prior.generation==originalGeneration;},
            [&]{return tf::ClassifyPhysical(actors);},[&](const lethal_contacts::Key& key,auto safe,tf::P& why,bool& zero){
                why=lethal_contacts::ClaimShot(row.slot,key,e.serial,[&]{return safe()?tf::P::None:tf::P::PeerDeath;},[&]{
                    return !injectedRefusal&&current(false,originalGeneration,true);
                });
                if(why!=tf::P::None)return false;
                auto packet=std::make_unique<guest_combat::WeaponAttack>();lethal_blow::Fill(*packet,0,actors[2].actor.handle,e.blow,{},{});
                const float before=hp;std::uint8_t answer{};
                Check(lethal_blow::Fire(Stock,*packet,reinterpret_cast<std::uintptr_t>(this),answer)&&answer,"one stock entry");
                zero=!unconfirmed&&hp==0;outcome.damage={lethal_blow::Lethal,static_cast<int>(before),zero?std::optional<int>{0}:std::nullopt};
                return true;
            },now);
        outcome.held=!outcome.issued;return outcome;
    }
    void Poll(){book->AfterStandaloneFrame(*this,ej::VmCallSite,1);CheckWave();}
};
inline void Controls(){
    auto c=contacts[12];c.hostBoot+=17;c.occupied=Physical::Target;
    {
        auto host=std::make_unique<Host>(c);auto& f=*host;
        f.ReceiveStage(StageWire(c));f.channel.Receive(HitWire(f.e),f.now);f.Drain();f.CheckWave();
        f.now+=9000;f.Poll();Check(f.terminal&&!f.writes,"durable terminal proof waits beyond all receipt and presentation deadlines");
        f.SetRole(Physical::Released);f.injectedRefusal=true;++f.now;f.Poll();
        Check(!f.writes&&f.terminal,"provisional dispatch rolls back without spending the occurrence");
        f.injectedRefusal=false;f.unconfirmed=true;++f.now;f.Poll();
        Check(f.writes==1&&f.hp==c.hp,"entered but unconfirmed stock blow");
        for(unsigned i=0;i<4;++i){f.now+=3100;f.Poll();f.Notice();}
        Check(f.writes==1&&!f.ordinary&&f.advances==1,"pending native readback never re-enters either writer");
        f.unconfirmed=false;f.Attack(lethal_blow::Lethal);f.now+=500;f.Poll();
        Check(f.Row().killed&&f.deaths==1,"late native confirmation completes existing record");
    }
    ++c.hostBoot;
    {
        auto host=std::make_unique<Host>(c);auto& f=*host;
        f.ReceiveStage(StageWire(c));f.channel.Receive(HitWire(f.e),f.now);f.Drain();f.CheckWave();f.Poll();
        ++f.bound.stamp.generation;f.book->ObserveHostGeneration(f.Row(),f.bound.stamp.generation,++f.now);
        f.SetRole(Physical::Released);f.now+=5000;f.Poll();
        Check(!f.writes&&!f.deaths&&f.advances==1,"replacement generation never inherits the old lethal call");
    }
    ++c.hostBoot;
    {
        auto host=std::make_unique<Host>(c);auto& f=*host;
        f.Link(false);auto packet=HitWire(f.e);f.channel.Receive(packet,f.now);f.Drain();
        Check(!f.channel.retried&&!f.ordinary,"unnegotiated packet has no admission");
        f.Link(true);packet.back()^=1;f.channel.Receive(packet,f.now);f.Drain();
        Check(!f.channel.retried&&!f.Row().terminalFinisher,"modified hit MAC has no admission");
        auto staged=StageWire(c);staged.back()^=1;f.ReceiveStage(staged);
        packet=HitWire(f.e);f.channel.Receive(packet,f.now);f.Drain();
        f.now+=h::LifeMs-1;f.Drain();
        Check(!f.Row().terminalFinisher&&f.ordinary,"a missing authentic stage returns the unverified hit to ordinary handling");
        auto nonterminal=f.e;nonterminal.health.after=1;
        Check(!h::Valid(nonterminal),"nonterminal measured knife cannot carry terminal proof");
    }
    ++c.hostBoot;
    {
        auto host=std::make_unique<Host>(c);auto& f=*host;
        f.ReceiveStage(StageWire(c));auto foreign=f.e;foreign.finisher.playerRole=1;
        f.channel.Receive(HitWire(foreign),f.now);f.Drain();
        Check(!f.Row().terminalFinisher&&f.ordinary,"reversed ordered stage cannot authorize a finisher");
    }
    ++c.hostBoot;
    {
        auto host=std::make_unique<Host>(c);auto& f=*host;
        f.ReceiveStage(StageWire(c));f.Attack(c.hp);f.now+=ej::EnemyPollMs+1;f.Poll();
        Check(f.Row().killed&&f.advances==1,"independently observed original native death counted once");
        f.Link(true);f.channel.Receive(HitWire(f.e),f.now);f.Drain();f.Notice();f.Poll();
        Check(!f.writes&&f.deaths==1&&f.advances==1,"native-dead record completes without an HP writer");
    }
    {
        auto stageOnly=contacts[6];stageOnly.hostBoot+=41;
        auto host=std::make_unique<Host>(stageOnly);unsigned count{};
        for(const auto& s:followingStages)if(s.contactWire==stageOnly.wire&&s.episode==441){
            host->now=s.tick;host->ReceiveStage(StageWire(stageOnly,&s));host->Drain();host->Poll();++count;
        }
        Check(count==2&&!host->advances&&!host->deaths&&!host->writes,"archived signed second episode and END alone add zero deaths");
    }
    // Run 2 runner 5, the independently numbered bullet outside the finisher population.
    auto bullet=terminal_replay_tests::Run4Bullet();
    bullet.scope={contacts[12].hostBoot,contacts[12].guestBoot,1,1};
    bullet.target={contacts[12].spawner,5,8419387590394666736ULL,8419387590394666736ULL};bullet.serial=11;
    bullet.blow={bullet.bullet.weapon,terminal_replay_tests::head,terminal_replay_tests::point,
                 terminal_replay_tests::ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    terminal_replay_tests::ShotHost gun(bullet);h::HostResolver gunResolver;h::Progress progress{};
    Check(gunResolver.Step(bullet,progress,gun)==h::Result::Applied&&gun.deaths==1&&gun.credits==1&&
          !gun.book->TrialAt(gun.live.slot).terminalFinisher,"bullet 11 retains the gun path and its single occurrence");
    std::cout<<"PASS r352 reordered proof, occupied holds, scoped rebind, readback and legacy controls\n";
}
inline void Run(){
    const auto originalLookup=tf::lookup;
    unsigned totalDeaths{},totalAdvances{},runTwoNotices{},targetHolds{};
    for(const auto& c:contacts){
        auto host=std::make_unique<Host>(c);auto& f=*host;const auto wire=HitWire(f.e);auto stage=StageWire(c);
        auto bad=stage;bad.back()^=1;f.ReceiveStage(bad);
        if(c.wire==10){
            // Feed the legacy numbered wound and independent guest notice. The real roster determines the credit.
            f.book->NotePlayerLethal(f.Row(),c.hostBoot,c.guestBoot,c.guestId,{c.serial,f.now,c.generation,false,false},f.now);
            f.Notice();Check(f.advances==1,"wire 10 already earned its single occurrence credit");
        }
        const bool hitFirst=c.wire%2==0;
        if(hitFirst){f.channel.Receive(wire,f.now);f.Drain();Check(!f.Row().terminalFinisher&&!f.ordinary,"signed hit waits before subtraction");}
        f.ReceiveStage(stage);f.ReceiveStage(stage);
        if(!hitFirst)f.channel.Receive(wire,f.now);
        f.channel.Receive(wire,f.now);
        f.now+=h::ObserveMs+1;
        if(c.wire==216||c.wire==330)f.ReceiveStage(StageWire(c,&OriginalEnd(c)));
        f.Drain();f.CheckWave();
        Check(f.Row().terminalFinisher==c.serial&&f.advances==1&&!f.ordinary,"joined proof claims the original roster occurrence");
        f.ExpectAppliedAck();
        f.channel.Receive(wire,f.now);f.ExpectAppliedAck();
        if(c.wire!=10)for(unsigned i=0;i<c.notices;++i)f.Notice();
        if(c.arm==2)runTwoNotices+=c.notices;
        const auto occupied=f.actors;f.Poll();
        if(c.occupied!=Physical::Released){
            Check(!f.writes&&f.hp==c.hp&&f.actors==occupied,"P1's target and controller survive every occupied pass");
            if(c.occupied==Physical::Target)++targetHolds;
            auto currentRoles=occupied;
            for(const auto& s:followingStages)if(s.contactWire==c.wire&&s.episode==c.episode&&!s.ended){
                f.now=(std::max)(f.now,s.tick);f.SetRecordedRoles(s.wire);currentRoles=f.actors;
                f.ReceiveStage(StageWire(c,&s));f.Poll();
                Check(!f.writes&&f.actors==currentRoles,"recorded following rear stage preserves the fighting host");
            }
            if(c.wire==148){
                const auto& end=OriginalEnd(c);f.now=end.tick;f.ReceiveStage(StageWire(c,&end));f.Poll();
                Check(!f.writes&&f.actors==currentRoles,"a signed END cannot release the host's own controller");
            }
            if(c.wire==10){
                f.now=495283734;f.bound.stamp.component+=128;f.stable=false;f.SetRole(Physical::Released);f.Poll();
                Check(!f.writes&&f.terminal,"binding refusal retained the existing credit and live HP");
                f.stable=true;
            }
            f.SetRole(Physical::Released);++f.now;f.Poll();
        }
        Check(f.writes==1&&f.deaths==1&&f.hp==0&&f.entryHp==c.hp,"one causal dispatch uses independent host HP");
        f.now+=ej::EnemyPollMs+1;f.Poll();
        f.now=(std::max)(f.now,c.end);f.ReceiveStage(StageWire(c,&OriginalEnd(c)));
        f.Attack(999);f.channel.Receive(wire,f.now);f.Drain();f.Notice();++f.now;f.Poll();
        Check(f.Row().killed&&f.deaths==1&&f.writes==1&&f.advances==1,"later P1 attack, signed END and duplicate receipt preserve the original outcome");
        totalDeaths+=f.deaths;totalAdvances+=f.advances;
        std::cout<<"Finisher replay "<<c.arm<<" wire "<<c.wire<<" hit "<<c.serial<<" hostHp "<<f.entryHp<<" -> "<<f.hp
            <<" stock "<<f.writes<<" deaths "<<f.deaths<<" advances "<<f.advances<<" noticeDeliveries "<<c.notices<<"\n";
    }
    Check(totalDeaths==13&&totalAdvances==13&&runTwoNotices==325&&targetHolds==2,"independent owner-zero population and run-2 duplicate counts");
    Controls();tf::lookup=originalLookup;Host::active=nullptr;
    std::cout<<"PASS r352 thirteen guest physical zeros produce thirteen single host deaths and roster advances\n";
}
}
