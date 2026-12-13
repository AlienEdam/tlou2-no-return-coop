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
    if(e.cause==h::Cause::Bullet){const auto shot=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,0);return h::EncodeBlow(key,shot,e.blow);}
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
    unsigned family{1};
    float hp,entryHp{};unsigned originalGeneration,writes{},deaths{},advances{},ordinary{};
    unsigned releasing{},releaseAnimations{},ordinaryInputReturns{};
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
        if(!tf::SupportedVictim(family,false,Row().friendly))return {};
        const auto observe=[&](tf::Binding& b,float& value){b=bound;value=hp;};
        if(hit.finisher)return tf::Admit(*book,hit,p,Row(),now,observe);
        return tf::AdmitPair(*book,hit,p,Row(),now,observe,[&](auto){return tf::ClassifyPhysical(actors);});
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
    void Notice(std::uint64_t shot=0){
        ej::EnemyPage p{};p.guestDeaths=true;p.role=ej::Role::Join;p.sender=e.scope.guestBoot;p.receiver=e.scope.hostBoot;
        p.seq=e.scope.run;p.epoch=e.scope.encounter;p.total=p.count=1;
        auto& r=p.entries[0];r.spawner=e.target.spawner;r.occurrence=e.target.occurrence;r.id=e.target.guestId;
        r.deathTarget=e.target.hostId;r.bulletSerial=shot;r.flags=ej::EnemyDead;book->Receive(p,now);CheckWave();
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
        Check(weapon==self.e.blow.weapon&&joint==self.e.blow.joint&&amount==lethal_blow::Lethal&&
              (packet[0x9b4]!=0)==(self.e.blow.cause==h::BlowCause::Headshot),"signed stock lethal packet");
        self.entryHp=self.hp;++self.writes;if(!self.unconfirmed)self.Attack(amount);
        // Retail substitute owns cleanup. It sees only the delivered packet, its local HP and live controller rows.
        const auto& infected=self.actors[0];
        if(self.entryHp>0&&self.hp==0&&infected.action.instance&&infected.roles[0]==infected.actor.handle){
            for(unsigned i=1;i<3;++i)if(infected.roles[1]==self.actors[i].actor.handle){
                self.releasing=i;++self.releaseAnimations;
                self.actors[i].action.instance=0x78000;self.actors[i].action.generation=25;
                self.actors[i].roles={};self.actors[0].action={};self.actors[0].roles={};
            }
        }
        return 1;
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
                const bool grabbed=actors[0].roles[1]==actors[1].actor.handle;
                const auto prior=PlayerReading();const float before=hp;std::uint8_t answer{};
                Check(lethal_blow::Fire(Stock,*packet,reinterpret_cast<std::uintptr_t>(this),answer)&&answer,"one stock entry");
                zero=!unconfirmed&&hp==0;outcome.damage={lethal_blow::Lethal,static_cast<int>(before),zero?std::optional<int>{0}:std::nullopt};
                if(grabbed&&zero)tf::releases.Arm(row.slot,claim.life,e.serial,prior);
                return true;
            },now);
        outcome.held=!outcome.issued;return outcome;
    }
    tf::PhysicalWitness PlayerReading()const{
        const auto& a=actors[1];return {a.actor.id,a.actor.handle.slot,a.action.instance,a.actor.handle.generation,a.action.generation};
    }
    void ReturnInput(){
        if(releasing){actors[releasing].action={};actors[releasing].roles={};releasing=0;++ordinaryInputReturns;}
        tf::releases.OrdinaryInput(e.scope,PlayerReading(),[&](unsigned i){return book->TrialAt(i);},[&](auto&){return !actors[0].action.instance;},now);
    }
    void Poll(){book->AfterStandaloneFrame(*this,ej::VmCallSite,1);CheckWave();}
};
inline void HumanVictim(){
    // The first variant is the archived guest shot and its 313 numbered notices.
    // The others change just the cause, stock part or ordered physical role.
    auto c=contacts[0];c.hostBoot=15531573206062550374ULL;c.guestBoot=16966198244578188447ULL;
    c.run=c.encounter=1;c.spawner=492604962505519556ULL;c.occurrence=0;c.guestId=c.hostId=9494768692265860641ULL;
    c.generation=35495;c.guestGeneration=23250;c.serial=8;c.at=26996656;c.hp=c.loss=100;
    c.weapon=2480600429267913356ULL;
    Check(!tf::SupportedVictim(2,true,false)&&!tf::SupportedVictim(2,false,true)&&
          !tf::SupportedVictim(0,false,false)&&!tf::SupportedVictim(3,false,false),"practice, friendly and unsupported exclusions");
    const auto originalGame=enemy_animation::game;
    enemy_animation::game=0x10000000;
    for(unsigned i=0;i<3;++i){
        const auto table=enemy_animation::game+enemy_death::retail::Classes[i];
        Check(enemy_animation::Family(reinterpret_cast<std::uintptr_t>(&table))==(i?2u:1u),"all three verified retail enemy tables");
    }
    enemy_animation::game=originalGame;
    for(unsigned i=0;i<5;++i){
        c.guestBoot+=i!=0;auto host=std::make_unique<Host>(c);auto& f=*host;f.family=2;
        const bool offensive=i==4;
        f.SetRole(offensive?Physical::Role:Physical::Target);
        Check(tf::ClassifyPhysical(f.actors)==(offensive?tf::Physical::Role:tf::Physical::Target),"ordered human P1 attacker and defender roles");
        const bool gun=i==0||i==3||offensive;
        if(gun){
            const std::array<float,4> point{400.290161f,3.002869f,238.127472f,2.973882f};
            const std::array<float,4> ray{-.645973f,-.028610f,.762824f,-.009605f};
            h::Event shot{f.e.scope,c.serial,f.e.target,1020,h::Cause::Bullet};shot.health={100,0};
            shot.bullet={c.weapon,{},{ray[0],ray[1],ray[2]},h::BulletWorld{point,ray[3],1,0}};
            shot.blow={c.weapon,0,{},{},i==3?h::BlowCause::Gun:h::BlowCause::Headshot,h::BlowDetail::MissingPart};f.e=shot;
        }else if(i==1){f.ReceiveStage(StageWire(c));}
        else{f.e.finisher={};f.e.blow.cause=h::BlowCause::Melee;}
        const auto payload=HitWire(f.e);f.channel.Receive(payload,f.now);f.Drain();f.Poll();
        if(offensive){
            Check(!f.deaths&&!f.writes&&f.hp==100,"P1's offensive human action remains active");
            f.SetRole(Physical::Released);f.now+=ej::EnemyPollMs+1;f.Poll();
        }else{
            Check(f.releasing==1&&f.releaseAnimations==1,"stock ended the human hold");
            f.ReturnInput();Check(f.ordinaryInputReturns==1,"P1 regained ordinary input");
        }
        for(unsigned n=0;n<(i==0?313u:2u);++n){f.Notice(gun?c.serial:0);++f.now;}
        f.channel.Receive(payload,f.now);f.Drain();f.now+=ej::EnemyPollMs+1;f.Poll();
        Check(f.hp==0&&f.writes==1&&f.deaths==1&&f.advances==1&&!f.ordinary,"human kill gives one stock death and one occurrence credit");
    }
    std::puts("PASS r357 human holder shot, melee and finisher settle once through 313 notices and preserve offensive P1");
}
inline void VictimPairControls(){
    auto c=contacts[0];c.hostBoot+=300;c.hp=100;c.generation=61801;c.guestGeneration=62588;
    c.spawner=5454861603677196160ULL;c.occurrence=1;c.guestId=c.hostId=14514634894673008242ULL;c.serial=13;
    for(unsigned kind=0;kind<5;++kind){
        ++c.hostBoot;auto host=std::make_unique<Host>(c);auto& f=*host;f.SetRole(Physical::Target);
        const bool gun=kind==0||kind==2||kind==3;
        if(gun){
            auto shot=terminal_replay_tests::Run4Bullet();shot.scope=f.e.scope;shot.target=f.e.target;shot.serial=13;shot.health={100,0};
            shot.blow={shot.bullet.weapon,terminal_replay_tests::head,terminal_replay_tests::point,
                       terminal_replay_tests::ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
            if(kind==3)shot.blow={shot.bullet.weapon,0,{},{},h::BlowCause::Gun,h::BlowDetail::MissingPart};
            f.e=shot;
        }else if(kind==4){f.e.finisher={};f.e.blow.cause=h::BlowCause::Melee;}
        if(kind==2){
            f.actors[0].roles[1]=f.actors[2].actor.handle;f.actors[2].action=f.actors[1].action;
            f.actors[2].roles=f.actors[0].roles;f.actors[1].action={};f.actors[1].roles={};
            auto packet=std::make_unique<guest_combat::WeaponAttack>();
            lethal_blow::Fill(*packet,0,f.actors[1].actor.handle,f.e.blow,{},{});
            Check(pin_match::Hash(packet->data)==0x0ea7cd7a3a8cd62dULL,"entire 2560-byte mirrored stock event agrees with r348");
            std::uint8_t answer{};Check(lethal_blow::Fire(Host::Stock,*packet,reinterpret_cast<std::uintptr_t>(&f),answer)&&answer,"mirrored stock callback");
            f.ReturnInput();Check(f.deaths==1&&f.releaseAnimations==1&&f.ordinaryInputReturns==1&&!f.Row().terminalFinisher,"local P1 rescue uses ordinary stock");
            continue;
        }
        if(kind==1)f.ReceiveStage(StageWire(c));else if(gun){
            auto unmeasured=f.e;unmeasured.health={};h::Progress p{};
            Check(!f.AdmitFinisher(unmeasured,p)&&!f.Row().terminalFinisher,"raw damage alone cannot authorize a lethal blow");
            f.Notice(13);
        }
        const auto wire=HitWire(f.e);f.channel.Receive(wire,f.now);f.Drain();f.Poll();
        if(f.writes!=1||f.deaths!=1||f.releasing!=1||f.releaseAnimations!=1||f.ordinaryInputReturns)
            throw std::runtime_error("immediate victim settlement "+std::to_string(kind)+" serial "+std::to_string(f.Row().terminalFinisher)+
                " stock "+std::to_string(f.writes)+" credit "+std::to_string(f.advances)+" ordinary "+std::to_string(f.ordinary));
        f.now+=ej::EnemyPollMs+1;f.Poll();
        const auto life=tf::Identity(f.e.scope,f.e.target,f.Row());
        const auto count=[&](tf::Note n){return tf::journal.Counts(life)[static_cast<unsigned>(n)];};
        tf::releases.OrdinaryInput(f.e.scope,f.PlayerReading(),[&](unsigned i){return f.book->TrialAt(i);},[&](auto&){return !f.actors[0].action.instance;},f.now);
        Check(count(tf::Note::VictimHit)==1&&count(tf::Note::VictimEntry)==1&&count(tf::Note::GrabEnded)==1&&count(tf::Note::ControlRestored)==0,
              "stock release animation is distinct from return to ordinary input");
        f.ReturnInput();f.channel.Receive(wire,f.now);f.Drain();f.Notice(gun?13:0);
        f.ReceiveStage(StageWire(c,&OriginalEnd(c)));++f.now;f.Poll();f.ReturnInput();
        Check(f.advances==1&&f.deaths==1&&f.writes==1&&f.ordinaryInputReturns==1&&count(tf::Note::ControlRestored)==1&&
              count(tf::Note::GrabEnded)==1&&!f.actors[1].action.instance,"ordinary P1 controller and all once-only readbacks");
    }
    std::cout<<"PASS r352 guest headshot and finisher interrupt the P1 victim pair once and preserve the stock mirror\n";
}
inline void Controls(){
    auto c=contacts[12];c.hostBoot+=17;c.occupied=Physical::Role;
    {
        auto host=std::make_unique<Host>(c);auto& f=*host;
        f.SetRole(Physical::Role);f.ReceiveStage(StageWire(c));f.channel.Receive(HitWire(f.e),f.now);f.Drain();f.CheckWave();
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
        f.SetRole(Physical::Role);f.ReceiveStage(StageWire(c));f.channel.Receive(HitWire(f.e),f.now);f.Drain();f.CheckWave();f.Poll();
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
inline void DrawHandbacks(){
    auto c=contacts[1];const auto original=tf::lookup;
    for(bool matched:{false,true})for(bool host:{false,true})for(const auto timing:std::array<std::array<unsigned,2>,3>{{{1,17},{4,28},{1,24}}}){
        ++c.hostBoot;++c.guestBoot;++c.serial;
        auto f=std::make_unique<Host>(c);
        auto m=r197_tests::Stage(false);m.partnerRelative.reset();m.name=m.performers->player.move=c.move;
        m.performers->infected.move=c.victimMove;m.spawner=c.spawner;m.ordinal=c.occurrence;
        m.episode=c.episode;m.serial=c.wire;m.hostId=c.hostId;m.guestId=c.guestId;m.phase={c.root,c.previous,c.phase};
        finisher_presentation_tests::Handback(host,matched,timing[0],timing[1],m,[&]{
            const auto packet=HitWire(f->e);f->ReceiveStage(StageWire(c));f->channel.Receive(packet,f->now);
            f->now+=h::ObserveMs+1;f->Drain();f->CheckWave();f->ExpectAppliedAck();f->Notice();f->Poll();
            f->channel.Receive(packet,f->now);f->ReceiveStage(StageWire(c,&OriginalEnd(c)));f->Notice();
            f->now+=ej::EnemyPollMs+1;f->Drain();f->Poll();
            if(f->writes!=1||f->deaths!=1||f->advances!=1)throw std::runtime_error("streamed settlement writes/deaths/credits "+
                std::to_string(f->writes)+"/"+std::to_string(f->deaths)+"/"+std::to_string(f->advances));
            return f->Row().killed;
        });
    }
    tf::lookup=original;
    std::puts("PASS r366 confirmed finisher handback and next ordinary draw in newest and matched");
    std::puts("PASS r362 render, script handback, signed stage and late END across both seats and three frame-rate pairs");
}
// The archived victim readbacks for wires 93 and 95 establish the native start.
// Exercise both possible native HP outcomes against the real credit book and stock reservation.
struct ClipSettlementHost : Host {
    using Host::Host;
    standalone::finisher_presentation::Ledger presentation;
    bool clipEnded{};unsigned holds{},transitions{};
    template<class Current> ej::DeathAttempt MirrorPeerDeath(std::uint64_t id,std::uint64_t peer,
            const ej::DeathAction& previous,Current current){
        const auto row=Row();
        const auto clip=presentation.ForDeath({e.scope,e.target,row.key.book,originalGeneration},e.finisher.wire,e.blow.cause);
        if(clip.wire&&presentation.Hold(clip,e.serial,now,hp==0,clipEnded?"victim clip ended":nullptr)){
            ++holds;ej::DeathAttempt result{};result.held=true;result.recheckBeforeDamage=true;return result;
        }
        return Host::MirrorPeerDeath(id,peer,previous,current);
    }
    void Frame(){
        const auto prior=Row().killed;
        book->AfterStandaloneFrame(*this,ej::VmCallSite,1);
        if(!prior&&Row().killed)++transitions;
        CheckWave();
    }
};
inline void RecordedClipSettlements(){
    constexpr RecordedContact starts[]{
        {1ULL,2449302403586805893ULL,15299016089986856201ULL,1ULL,1ULL,8410816843716098218ULL,3ULL,8419394187464436002ULL,8419394187464436002ULL,34628ULL,38663ULL,88ULL,5ULL,93ULL,493658760041231124ULL,13ULL,14373038215927900109ULL,10.0,10.0,93439078ULL,93439062ULL,0ULL,795152392362633780ULL,4731576851523064348ULL,10379155562923261742ULL,12768149704274710631ULL,493658760041231124ULL,49488ULL,49488ULL,0ULL,Physical::Released},
        {1ULL,2449302403586805893ULL,15299016089986856201ULL,1ULL,1ULL,8410816843716098218ULL,4ULL,8419388689906294947ULL,8419388689906294947ULL,43843ULL,47544ULL,95ULL,0ULL,95ULL,12537608447685518181ULL,16ULL,14373038215927900109ULL,10.0,10.0,93449968ULL,93449984ULL,0ULL,0ULL,0ULL,9112370508718676957ULL,4005594353644245792ULL,12537608447685518181ULL,56001ULL,56001ULL,0ULL,Physical::Released},
    };
    for(auto recorded:starts)for(bool pairZeros:{false,true}){
        auto c=recorded;
        if(pairZeros)++c.hostBoot; // Give the independent outcome a fresh authenticated session.
        auto host=std::make_unique<ClipSettlementHost>(c);auto& f=*host;
        f.SetRole(Physical::Released);
        namespace fp=standalone::finisher_presentation;
        const bool previous=fp::stageFirst.exchange(true);
        f.ReceiveStage(StageWire(c));f.channel.Receive(HitWire(f.e),f.now);f.Drain();f.Notice();
        melee::Move signedMove{};signedMove.serial=c.wire;signedMove.episode=c.episode;signedMove.name=c.move;
        signedMove.spawner=c.spawner;signedMove.ordinal=c.occurrence;signedMove.hostId=c.hostId;signedMove.guestId=c.guestId;
        signedMove.phase.index=c.phase;signedMove.performers.emplace();signedMove.performers->player.role=static_cast<std::uint8_t>(c.role);
        auto wrong=signedMove;++wrong.serial;
        const auto row=f.Row();
        Check(row.terminalFinisher==c.serial&&row.alive&&row.peerKilled&&
              player_dodge::OwnTerminalDebit(row,f.link,signedMove,f.now)&&!player_dodge::OwnTerminalDebit(row,f.link,wrong,f.now)&&
              !player_dodge::OwnTerminalDebit(row,f.link,signedMove,f.now+501),"only the exact live signed stage passes its own debit before expiry");
        fp::stageFirst=previous;
        Check(!player_dodge::OwnTerminalDebit(row,f.link,signedMove,f.now),"stage-first off keeps the original refusal");
        f.presentation.Started({f.e.scope,f.e.target,f.Row().key.book,c.generation},c.episode,c.wire,c.move,
            {c.victimAllocation,f.bound.stamp.entry,c.victimMove,c.victimClip,c.end,1000,c.victimAllocation});
        f.now=(std::max)(f.now,c.end)+32;f.Frame();
        Check(f.holds&&f.advances==1&&!f.deaths&&!f.writes,"one credit while the signed victim plays");
        if(pairZeros)f.Attack(f.hp);
        f.clipEnded=true;
        for(unsigned step=0;step<6;++step){f.now+=ej::EnemyPollMs+1;f.Frame();}
        Check(f.writes==unsigned(!pairZeros)&&f.deaths==1&&f.advances==1&&f.transitions==1,
              "recorded clip settles with one HP zero, one credit and one native roster transition");
    }
    std::puts("PASS r368 recorded finisher starts settle once through the native roster and stock reservation");
}
inline void Run(){
    {
        namespace fp=standalone::finisher_presentation;
        auto ledger=std::make_unique<fp::Ledger>();
        fp::Key life{{7,9,1,1},{12,3,14,15},1,28913};
        fp::Clip role{11,12,13,14,100,2134,22,240,140};
        standalone::victim_roots::Action replacement{31,13,{65,4,7},23};
        Check(!role.SameStage(replacement),"an unmeasured original lineage cannot follow a replacement");
        role.lineage=replacement.lineage;
        Check(role.SameStage(replacement),"a replacement can retain the same named signed stage");
        ++replacement.lineage.step;
        Check(!role.SameStage(replacement),"a later attack in the same chain cannot settle this death");
        --replacement.lineage.step;++replacement.name;
        Check(!role.SameStage(replacement),"a different move cannot settle this death");
        ledger->Started(life,3,5,13,role);
        auto entry=ledger->Playing(life,5),stale=entry;
        Check(ledger->RelocatedClip(entry,150,250)&&entry.clip.component==250&&entry.clip.body==150&&
              entry.clip.started==100&&!ledger->RelocatedClip(stale,151,251),"wire 5 rebinds the original victim ticket once");
        ledger->Debit(entry,2,450,.4f,true);
        Check(!ledger->RelocatedClip(entry,160,260),"settled victim ticket cannot move");
    }
    {
        using namespace standalone;
        victim_roots::GrabSuccessor receipt{};receipt.scope=8;receipt.episode=352;receipt.ended=868408656;
        receipt.enemy.id=8419393087952807791ULL;receipt.peer=receipt.enemy.id;
        receipt.victim.id=receipt.enemy.id;receipt.victim.handle.generation=27010;
        Check(terminal_tracks::Matches({0xa86088737c5d6d1eULL,0x11ac6f5807f0330cULL})&&
              !terminal_tracks::Matches({0x11ac6f5807f0330cULL,0xa86088737c5d6d1eULL}),"ordered terminal roles from archived host reversal");
        auto other=receipt.victim;++other.handle.generation;
        Check(receipt.Same(8,receipt.enemy,receipt.peer,receipt.victim)&&!receipt.Same(8,receipt.enemy,receipt.peer,other)&&
              !receipt.Same(9,receipt.enemy,receipt.peer,receipt.victim)&&receipt.Waiting(868408906)&&!receipt.Waiting(868409156),
              "same-life grab end precedes measured guest debit by 250 ms");
        unsigned submits{};
        Check(receipt.HoldDeath(868408906,true,std::nullopt)&&!receipt.HoldDeath(868408906,false,std::nullopt),
              "pending signed reversal holds only matching melee damage");
        Check(!receipt.Start(868408880,42,0x11ac6f5807f0330cULL,3,.1f,{},[]{return false;})&&
              receipt.Start(868408906,42,0x11ac6f5807f0330cULL,3,.1f,{},[&]{++submits;return true;})&&
              !receipt.Start(868408922,42,receipt.clip,3,.1f,{},[&]{++submits;return true;})&&submits==1,
              "rejected victim layer retries and an accepted stage plays once");
        Check(receipt.HoldDeath(868409000,true,.4f)&&!receipt.HoldDeath(868409000,true,1.f)&&
              !receipt.HoldDeath(receipt.deadline,true,{}),"completed or expired victim returns death to stock");
        Check(!receipt.Waiting(868408906)&&receipt.Playing(868410000)&&!receipt.Playing(receipt.deadline),"victim playback has one bounded deadline");
        std::puts("PASS signed grab reversal reserves the same victim across guest death credit");
    }
    DrawHandbacks();
    const auto originalLookup=tf::lookup;
    RecordedClipSettlements();
    unsigned totalDeaths{},totalAdvances{},runTwoNotices{},victimEntries{};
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
        const auto occupied=f.actors;
        if(c.wire==10){f.bound.stamp.component+=128;f.stable=false;f.Poll();
            Check(!f.writes&&f.terminal&&f.actors==occupied,"binding refusal retains existing wire-10 credit");f.stable=true;++f.now;}
        f.Poll();
        if(c.occupied==Physical::Role){
            Check(!f.writes&&f.hp==c.hp&&f.actors==occupied,"P1 offensive or unidentified physical role is protected");
            f.SetRole(Physical::Released);++f.now;f.Poll();
        }else if(c.occupied==Physical::Target){
            ++victimEntries;Check(f.writes==1&&f.releaseAnimations==1&&f.releasing==1,"stock lethal dispatch began P1 victim release while occupied");
            for(const auto& s:followingStages)if(s.contactWire==c.wire&&s.episode==c.episode&&!s.ended){
                f.ReceiveStage(StageWire(c,&s));f.Poll();Check(f.writes==1&&f.releasing==1,"following signed stage leaves release with stock");
            }
        }
        Check(f.writes==1&&f.deaths==1&&f.hp==0&&f.entryHp==c.hp,"one causal dispatch uses independent host HP");
        f.now+=ej::EnemyPollMs+1;f.Poll();
        f.ReturnInput();f.ReturnInput();
        if(c.occupied==Physical::Target)Check(f.ordinaryInputReturns==1&&!f.actors[1].action.instance,"one stock return to ordinary after the observed death");
        f.now=(std::max)(f.now,c.end);f.ReceiveStage(StageWire(c,&OriginalEnd(c)));
        f.Attack(999);f.channel.Receive(wire,f.now);f.Drain();f.Notice();++f.now;f.Poll();
        Check(f.Row().killed&&f.deaths==1&&f.writes==1&&f.advances==1,"later P1 attack, signed END and duplicate receipt preserve the original outcome");
        totalDeaths+=f.deaths;totalAdvances+=f.advances;
        std::cout<<"Finisher replay "<<c.arm<<" wire "<<c.wire<<" hit "<<c.serial<<" hostHp "<<f.entryHp<<" -> "<<f.hp
            <<" stock "<<f.writes<<" deaths "<<f.deaths<<" advances "<<f.advances<<" noticeDeliveries "<<c.notices<<"\n";
    }
    Check(totalDeaths==13&&totalAdvances==13&&runTwoNotices==325&&victimEntries==2,"independent owner-zero population and run-2 duplicate counts");
    {
        auto ledger=std::make_unique<finisher_presentation::Ledger>();
        const finisher_presentation::Key life{{11,12,1,1},{11288121080509118904ull,1,
            6128708888206916346ull,6128708888206916346ull},3,7};
        ledger->Receipt(life,156,156,12537608447685518181ull,259127281);
        Check(ledger->BeforeMeasuredDebit(life,156,259127296,259127296),"earlier paired stage gets its decision before hit 17");
        auto recycled=life;++recycled.generation;
        Check(!ledger->BeforeMeasuredDebit(recycled,156,259127296,259127296)&&
              !ledger->BeforeMeasuredDebit(life,156,259127280,259127296)&&
              !ledger->BeforeMeasuredDebit(life,156,259127296,259127782),"another life, later stage or expired window cannot delay a debit");
        ledger->Decide(life.scope,156,259127312,false,"alignment");
        Check(!ledger->BeforeMeasuredDebit(life,156,259127296,259127313),"refused stage releases the original debit");
    }
    std::puts("PASS r423 measured human lethal debit respects an earlier signed pair and its deadline");
    Controls();VictimPairControls();HumanVictim();tf::lookup=originalLookup;Host::active=nullptr;
    std::cout<<"PASS r352 thirteen guest physical zeros produce thirteen single host deaths and roster advances\n";
}
}
