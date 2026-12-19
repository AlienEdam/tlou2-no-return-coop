#pragma once

namespace r194_tests {
using Id=std::uint64_t;
namespace finish=standalone::infected_finisher_order;
namespace hit=standalone::hits;
constexpr Id Host=11877011227048381275ULL,Guest=14096444028511288679ULL;
constexpr Id KnifeAt=145110546,ShotAt=145113875,Scope=194;
constexpr Id CommonSpawn=8410816843716098218ULL,OtherSpawn=5454861603677196160ULL;
struct Birth {Id spawner,id;};
constexpr std::array<Birth,9> Births{{
    {CommonSpawn,8419393087952807791ULL},{CommonSpawn,8419391988441179580ULL},
    {8646814886783720135ULL,17821508523882670250ULL},{CommonSpawn,8419395286976064213ULL},
    {OtherSpawn,14514635994184636453ULL},{OtherSpawn,14514634894673008242ULL},
    {CommonSpawn,8419394187464436002ULL},{CommonSpawn,8419388689906294947ULL},{OtherSpawn,14514633795161380031ULL}
}};
constexpr unsigned Shot=6,Knife=7,Survivor=8;
constexpr std::uint32_t Gen(unsigned slot){return slot==Knife?100835:slot==Shot?100817:19400+slot;}
inline finish::Order* activeOrder{};
namespace melee=standalone::r97_melee;
inline melee::Messages* incoming{};
inline ej::GuestNoticeVisual Visual(const nr_enemy::Key& key,unsigned slot,Id peer,std::uint32_t generation,Id now){
    return finish::NoticeVisual(*incoming,*activeOrder,Scope,now,key,slot,peer,generation);
}
struct Scene : host_hit_fixture::Roster {
    ej::PairOwner partner{ej::PairOwner::Free};
    ej::PairOwner RegisteredPartner(Id id,std::uintptr_t&)const{
        return id==Births[0].id?partner:ej::PairOwner::Free;
    }
    std::array<bool,9> dead{};
    std::array<unsigned,9> calls{};
    mutable unsigned reads{};
    bool paused{};
    bool Paused()const{return paused;}
    unsigned Slot(Id id)const{
        for(unsigned slot=0;slot<Births.size();++slot)if(id==Births[slot].id)return slot;
        throw std::runtime_error("unknown r194 fixture body");
    }
    ej::EnemyReading ReadEnemy(Id id)const{++reads;return dead[Slot(id)]?ej::EnemyReading{false,true}:reading;}
    ej::EnemyBook* book{};
    template<class Current> ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction&,Current current){
        const auto slot=Slot(id);const auto row=book->Local(id);
        if(!current(false,Gen(slot)))return {};
        if(Visual(row.key,slot,peer,Gen(slot),now).reserved.value_or(false))return {true};
        if(!current(true,Gen(slot)))return {};
        Check(!dead[slot]&&!calls[slot],"one native death for the original registered body");
        ++calls[slot];dead[slot]=true;
        return {false,true};
    }
};
struct Fixture {
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    finish::Order order;
    melee::Messages receiver{melee::Stream::PlayerDodges};
    Scene scene;
    ej::EnemyPage plain{};
    explicit Fixture(bool knifeGeneration=true,bool bind=true){
        activeOrder=&order;incoming=&receiver;scene.book=book.get();
        book->Configure(ej::Role::Host,true,ej::EnemyFollow::Off,Visual);book->HostAuthority(true);
        book->Link(1,true);book->EnterStandaloneEncounter();
        for(unsigned slot=0;slot<Births.size();++slot){
            const auto birth=Births[slot];const auto key=book->NaturalSpawn(birth.spawner).key;
            Check(book->RecordSpawn(key,77,birth.id,ej::WaveSpawnRecipe,false,KnifeAt-1000,false,0,true,
                slot==Knife&&!knifeGeneration?0:Gen(slot)),"register one host-owned spawn occurrence");
        }
        Frame(KnifeAt-950);
        Check(book->Build(KnifeAt-945,true,Host,Guest,plain)&&plain.count==9,"serialize all nine registered enemies");
        plain.role=ej::Role::Join;plain.sender=Guest;plain.receiver=Host;
        book->Receive(plain,KnifeAt-900);
        if(bind)Frame(KnifeAt-690);
    }
    ~Fixture(){activeOrder=nullptr;incoming=nullptr;}
    void Frame(Id now){scene.now=now;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);}
    ej::EnemyPage Proof(unsigned slot)const{
        const auto& e=plain.entries[slot];ej::EnemyPage page=plain;
        page.guestDeaths=true;page.count=1;page.entries={};auto& fact=page.entries[0];
        fact.spawner=e.spawner;fact.occurrence=e.occurrence;fact.id=e.id;fact.deathTarget=e.id;
        fact.flags=ej::EnemyDead;fact.bulletSerial=slot==Shot?28:0;
        ej::EnemyPage decoded;
        Check(ej::DecodeEnemies(ej::EncodeEnemies(page),decoded)&&decoded==page,"archived notice uses the existing death-page codec");
        return decoded;
    }
    void PeerDead(unsigned slot,Id now){
        plain.entries[slot].flags=ej::EnemyDead;++plain.serial;book->Receive(plain,now);
    }
    void Baseline(){
        for(unsigned slot=0;slot<6;++slot){
            scene.dead[slot]=true;
            Check(book->ConfirmHostDeath(book->TrialAt(slot).key,KnifeAt-520),"the first six host deaths are already native");
        }
        Frame(KnifeAt-5);
    }
    void LethalReservation(){
        const auto row=book->TrialAt(Knife);
        hit::Event debit{{Host,Guest,1,1},27,{row.key.spawner,row.key.occurrence,row.peerId,row.key.id},22.f,hit::Cause::MeasuredMelee};
        debit.health={22.f,0.f};
        order.ReserveDebit(Scope,KnifeAt-1,row,{{0x19400,Gen(Knife)},row.key.id},debit,22.f);
        Check(Visual(row.key,Knife,row.peerId,Gen(Knife),KnifeAt).reserved==true&&
              Visual(row.key,Knife,row.peerId,Gen(Knife)+1,KnifeAt).reserved==false,"only a matching native finisher reservation is pending");
    }
    void QueueKnife(){
        const auto target=book->TrialAt(Knife);
        Id now=KnifeAt-172;
        nr_enemy::Link host{Host,Guest,1,1,now,true,true,true},guest=host;guest.host=false;
        melee::Messages sender(melee::Stream::PlayerDodges);
        const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
        const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(mac.begin(),mac.end(),expected.begin());};
        const auto toHost=[&](auto bytes){return receiver.Receive(bytes,host,Scope,now,verify);};
        const auto toGuest=[&](auto bytes){return sender.Receive(bytes,guest,Scope,now,verify);};
        sender.Send<melee::PlayerCatalogue::IncludeInfectedLead>(guest,Scope,now,sign,toHost,true);
        receiver.Send<melee::PlayerCatalogue::IncludeInfectedLead>(host,Scope,now,sign,toGuest,true);
        const auto names=finish::Recorded[0];
        melee::Move stage{};
        stage.spawner=target.key.spawner;stage.ordinal=target.key.occurrence;stage.hostId=target.key.id;stage.guestId=target.peerId;
        stage.witnessedPair=true;stage.name=names.intro;stage.performers=melee::NativePair{{stage.name,61,17,0},{stage.name,62,19,1}};
        const auto send=[&]{
            const auto episode=sender.Publish(Scope,now,stage);Check(episode!=0,"owner signed the archived chest-finisher pair");
            stage.episode=episode;sender.Send(guest,Scope,now,sign,toHost);receiver.Send(host,Scope,now,sign,toGuest);
        };
        send();++now;stage.phase={names.intro,names.intro,1};stage.name=names.final;
        stage.performers->player.move=stage.performers->infected.move=names.final;send();
        Check(Visual(target.key,Knife,target.peerId,Gen(Knife),KnifeAt).queued==true&&
              Visual(target.key,Knife,target.peerId+1,Gen(Knife),KnifeAt).queued==false&&
              Visual(target.key,Knife,target.peerId,Gen(Knife),now+501).queued==false,
              "only the same signed target has a still-serviceable queued lethal stage");
    }
    void Counts(unsigned alive,unsigned dead,unsigned native)const{
        const auto json=book->Json();
        Check(json.find("\"alive\":"+std::to_string(alive)+",\"dead\":"+std::to_string(dead)+",")!=std::string::npos&&
              json.find("\"nativeDead\":"+std::to_string(native)+",")!=std::string::npos,"host wave and native counts match this delivery order");
    }
};
inline void Replay(bool stalled){
    Fixture f;f.Baseline();f.QueueKnife();if(!stalled)f.LethalReservation();f.Counts(3,6,6);
    if(stalled)f.PeerDead(Knife,KnifeAt-1);
    const auto knife=f.Proof(Knife);f.book->Receive(knife,KnifeAt);f.book->Receive(knife,KnifeAt+1);
    f.Counts(2,7,6);
    if(!stalled){
        const auto before=f.scene.reads;f.Frame(KnifeAt+2);
        Check(f.scene.reads==before+1&&!f.scene.calls[Knife],"the first eligible frame reads only the new death and preserves its lethal visual");
        f.PeerDead(Knife,KnifeAt+3);f.Frame(KnifeAt+503);f.Frame(KnifeAt+704);
        Check(f.scene.calls[Knife]==1,"native death is serviced after the reservation expires");
    }
    f.PeerDead(Shot,ShotAt-1);const auto shot=f.Proof(Shot);f.book->Receive(shot,ShotAt);f.book->Receive(shot,ShotAt+1);
    f.Counts(1,8,stalled?6:7);
    ej::EnemyPage host{};
    Check(f.book->Build(ShotAt+2,true,Host,Guest,host),"host sends its authoritative roster while native work is pending");
    unsigned dead{};
    for(unsigned i=0;i<host.count;++i)dead+=host.entries[i].flags==ej::EnemyDead;
    Check(dead==8&&f.book->WaveTerminal(f.book->OrderedKey(1,1,CommonSpawn,4),Births[Knife].id,false)&&
          !f.book->TrialAt(Shot).killed,"host wave credit and native readback have distinct lifetimes");
    if(!stalled){
        f.Frame(ShotAt+5);f.Frame(ShotAt+2800);
        Check(!f.scene.calls[Shot],"numbered bullet still has its original arrival grace");
        f.Frame(ShotAt+3001);f.Frame(ShotAt+3210);f.book->Receive(shot,ShotAt+3211);
        f.Counts(1,8,8);
        Check(f.scene.calls[Shot]==1&&f.scene.calls[Knife]==1&&!f.scene.calls[Survivor],"exactly one native death for each notice");
    }
    f.book->Link(1,false);const auto retained=f.book->Json();
    Check(retained.find("\"retained\":true")!=std::string::npos&&retained.find("\"following\":false")!=std::string::npos&&
          retained.find("\"spawned\":9")!=std::string::npos&&!f.book->Local(Births[Knife].id).key,"retained roster is status-only");
    f.book->Link(0,false);f.book->Link(0,false);
    Check(f.book->Json()==retained&&!f.book->Build(ShotAt+4000,true,Host,Guest,host),"repeated teardown retains the same roster and cannot broadcast it");
    if(stalled)std::cout<<"r194 archived host roster "<<retained<<"\n";
    f.book->Link(2,true);f.book->EnterStandaloneEncounter();f.book->Receive(knife,ShotAt+4050);
    Check(f.book->Json().find("\"retained\":false")!=std::string::npos&&f.book->Json().find("\"spawned\":0")!=std::string::npos,
          "a new live run starts empty and rejects the prior death");
}
inline void Guards(){
    Fixture f;
    auto fact=f.Proof(Knife);
    for(unsigned i=0;i<6;++i){
        auto wrong=fact;auto& e=wrong.entries[0];
        switch(i){case 0:++wrong.seq;break;case 1:++wrong.epoch;break;case 2:++wrong.sender;break;
                  case 3:++wrong.receiver;break;case 4:++e.id;break;default:++e.occurrence;break;}
        f.book->Receive(wrong,KnifeAt+i);
    }
    f.book->HostAuthority(false);f.book->Receive(fact,KnifeAt+6);f.book->HostAuthority(true);
    auto row=f.book->TrialAt(Knife);
    f.book->ObserveHostGeneration(row,Gen(Knife)+1,KnifeAt+7);f.book->Receive(fact,KnifeAt+8);
    f.Frame(KnifeAt+211);f.Counts(9,0,0);
    const auto rejected=f.book->Json();
    for(const auto* why:{"boot pair differs","run or encounter differs","host occurrence or body differs","guest occurrence or body differs",
                         "host authority unavailable","host body generation changed"})
        Check(rejected.find(why)!=std::string::npos,"journal explains each refused notice");
    Check(!f.scene.calls[Knife],"a reused body cannot inherit a kill");
    f.scene.dead[Shot]=true;Check(f.book->ConfirmHostDeath(f.book->TrialAt(Shot).key,ShotAt-1),"host death won the race");
    f.book->Receive(f.Proof(Shot),ShotAt);f.Counts(8,1,1);
    Check(f.book->Json().find("host native death already counted")!=std::string::npos,"a completed native kill is counted once");
    const auto claimed=f.book->OrderedKey(1,1,CommonSpawn,3);
    Check(!f.book->RecordSpawn(claimed,77,Births[Shot].id+1,ej::WaveSpawnRecipe,false,ShotAt+1),
          "a new body cannot reopen a counted host occurrence");
}
inline void QueuedBeforeScript(){
    Fixture f;f.Baseline();f.QueueKnife();f.PeerDead(Knife,KnifeAt-1);f.book->Receive(f.Proof(Knife),KnifeAt);
    f.Frame(KnifeAt+1);f.Counts(2,7,6);
    Check(f.scene.calls[Knife]==0,"a priority poll cannot retire a finisher that the script has not serviced");
    melee::Move move{};
    Check(f.receiver.Take(Scope,KnifeAt+2,move)&&f.receiver.Take(Scope,KnifeAt+2,move),"the script receives both signed finisher stages");
    f.Frame(KnifeAt+3);
    Check(f.scene.calls[Knife]==1,"after a stage is consumed without a reservation the next eligible frame services the kill");
}
inline void Deferred(){
    Fixture f(false,false);const auto fact=f.Proof(Knife);
    f.book->Receive(fact,KnifeAt-899);f.Counts(9,0,0);
    f.Frame(KnifeAt-690);f.Counts(9,0,0);
    const auto row=f.book->TrialAt(Knife);
    f.book->ObserveHostGeneration(row,Gen(Knife),KnifeAt-680);
    f.Counts(8,1,0);
    Check(f.book->Json().find("awaiting exact peer binding")!=std::string::npos,"original early notice survives binding and generation resolution");
    f.scene.paused=true;f.Frame(KnifeAt-660);Check(!f.scene.calls[Knife],"a paused script does no native work");
    f.scene.paused=false;f.Frame(KnifeAt-650);Check(f.scene.calls[Knife]==1,"pending native work resumes on the next eligible frame");
}
inline void Run(){
    Replay(true);Replay(false);Guards();Deferred();QueuedBeforeScript();
    std::cout<<"PASS r194 bound guest deaths credit the host once and retain the last encounter roster\n";
}
}
