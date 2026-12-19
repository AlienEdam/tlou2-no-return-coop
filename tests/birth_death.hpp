#pragma once

namespace r228_tests {
namespace waves=standalone::wave_spawns;
namespace roots=standalone::enemy_roots;

inline void Birth(){
    const waves::Scope room{11,22,1,1};
    const waves::Birth b{waves::Templates.front(),333,444,1,0,{-423.781799f,20.43334f,-169.651703f},true,{0,.6f,0,.8f}};
    const waves::Message msg{room,b,1,false,true};
    const auto bytes=waves::EncodeTransform(msg);
    waves::Message read{};
    Check(!waves::DecodePayload(bytes,false,read)&&waves::DecodePayload(bytes,true,read)&&read.birth==b,
          "only a receiver supporting the extended format decodes the complete immutable birth frame");
    auto corrupt=bytes;std::fill(corrupt.end()-16,corrupt.end(),std::uint8_t{});
    Check(!waves::DecodePayload(corrupt,true,read),"a missing or invalid extended quaternion cannot place a guest");
    Check(waves::DecodePayload(waves::Encode(msg),false,read)&&read.birth.point==b.point&&read.birth.rotation!=b.rotation,
          "r227 receives its existing position-only birth payload");
    waves::Placement placement{};placement.impose=true;placement.point=b.point;placement.rotation=b.rotation;
    const waves::Transform stock{{300,2,99,1},{0,0,0,1}};waves::Transform out{};
    Check(placement.Select(&stock,stock,out)==&out&&out.rotation==b.rotation&&out.position[0]==b.point[0]&&stock.position[0]==300,
          "stock arguments remain owned by the caller while the constructor receives host position and facing");
    auto ledger=std::make_unique<waves::Ledger>();ledger->Link(room,false);
    const waves::LocalBody body{123,456,11,789};
    Check(ledger->Receive(msg,176414750),"director receives signed birth before local construction");
    ledger->DirectorConstructor(room,b,body,true,&b.point);
    ledger->RegisteredOriginal(room,b,body);
    const waves::PlacementReadback receipt{176415015,b.point,true,false};
    Check(ledger->PendingPlacement(room,176414906).body==body,"director registration without a constructor callback schedules a readback");
    auto reused=body;++reused.generation;
    Check(!ledger->PlacementBinding(room,b,reused,&receipt)&&ledger->PlacementBinding(room,b,body)==176414750,"a recycled allocation cannot settle the original birth");
    Check(ledger->PendingPlacement(room,176415015).body==body&&ledger->PlacementBinding(room,b,body,&receipt)&&
          !ledger->PendingPlacement(room,176415120),"an unreadable first placement retries, and a verified one completes exactly once");
    const auto log=ledger->Journal();
    Check(log.find("\"signedBirthVerifiedTick\":176415015")!=std::string::npos&&log.find("\"passedToConstructor\":true")!=std::string::npos,
          "managed-wave constructor and final readback can be audited per signed occurrence");
}

inline void BirthBeforePeerAdvertisement(){
    namespace en=standalone::enemies;
    const waves::Scope room{228001,228002,1,1};
    const auto now=GetTickCount64();
    const nr_enemy::Link guest{room.host,room.guest,1,1,now,true,false,true};
    ++en::scopeVersion; // The earlier rescue fixture negotiated on the previous session.
    en::Clear();en::Configure(false);
    ej::Digest secret{};secret[0]=228;en::Pair(secret);
    en::book.Link(1,true);en::book.EnterStandaloneEncounter();en::waveOrders.Link(room,false);en::channel.LinkState(guest);
    const auto peer=ej::MakeAddress(L"127.0.0.1",42228);
    const waves::Birth birth{waves::Templates.front(),10,666,1,0,{1,2,3},true,{0,.6f,0,.8f}};
    const auto packet=[&](waves::Scope scope){
        const auto payload=waves::EncodeTransform({scope,birth,1,false,true});
        std::array<std::uint8_t,sizeof(payload)+32> bytes{};
        const auto mac=en::authentication->Mac(payload);
        std::copy(payload.begin(),payload.end(),bytes.begin());
        std::copy(mac.begin(),mac.end(),bytes.begin()+payload.size());
        return bytes;
    };
    const auto receive=[&](const auto& bytes){return en::Receive(bytes,peer.value,peer,now);};
    Check(!standalone::r97_melee::playerDodges.SupportsBirthTransform(en::scopeVersion.load()),"receiver has not yet seen the host catalogue reply");
    Check(guest.Fresh(now)&&!en::channel.Context(now).Fresh(now),"the signed join session is live before the first grouped motion heartbeat");
    auto bad=packet(room);bad.back()^=1;
    auto old=room;++old.run;
    Check(receive(bad)&&receive(packet(old))&&!en::waveOrders.Status().received,"a wrong MAC or encounter cannot supply an early extended birth");
    const auto good=packet(room);
    auto wrongRole=guest;wrongRole.host=true;en::channel.LinkState(wrongRole);
    Check(receive(good)&&!en::waveOrders.Status().received,"a host cannot accept a claimed host birth from the guest");
    en::channel.LinkState(guest);
    Check(en::Receive(good,peer.value,peer,now+nr_enemy::LinkFreshMs+1)&&!en::waveOrders.Status().received,
          "an expired join session cannot admit a birth before movement arrives");
    Check(receive(good)&&receive(good)&&en::waveOrders.Status().received==1&&en::waveOrders.Peek(room).birth==birth,
          "a signed complete host birth survives a delayed reciprocal catalogue, with exactly one delivery");
    en::Clear();
}

inline void Drift(){
    const nr_enemy::Link link{11,22,1,1,1200,true,false,true};
    nr_enemy::Sample a{},b{};
    a.hostBoot=11;a.joinBoot=22;a.run=a.encounter=1;a.spawner=7;a.occurrence=1;a.sequence=8;a.look=9;
    a.poseReady=true;a.received=1169;a.capturedUs=50000;a.pose.position={-407.499115f,14.7019739f,-154.836548f};
    b=a;b.sequence++;b.capturedUs+=16000;b.received+=16;b.pose.position={-407.469849f,14.7019739f,-154.835403f};
    const roots::Pose actual{{-418.295319f,14.6686754f,-156.964828f,1},{0,0,0,1}};
    const roots::Pose proposed{{-430.420868f,13.3003302f,-159.442505f,1},{0,0,0,1}};
    const roots::Pose host{{b.pose.position[0],b.pose.position[1],b.pose.position[2],1},b.pose.rotation};
    const auto persistent=[](const auto& older,const auto& newer,const auto& room,roots::Clock boundAt,roots::Clock now,
                             const auto& body,const auto& display){
        return roots::Corroborated(older,newer,room,boundAt,now)&&roots::OutsideHostPair(older,newer,body,display);
    };
    Check(persistent(a,b,link,1100,1200,actual,proposed)&&persistent(a,b,link,1100,1200,host,proposed),
          "the r227 frame-6719 local and compounded display offsets both trigger recovery");
    Check(!persistent(a,b,link,1100,1200,host,host)&&!persistent(b,b,link,1100,1200,actual,proposed)&&
          !persistent(a,b,link,1180,1200,actual,proposed)&&!persistent(a,b,link,1100,1400,actual,proposed),
          "nearby copies, duplicate samples, earlier allocations and stale motion cannot trigger relocation");
    auto wrong=a;wrong.occurrence++;Check(!persistent(wrong,b,link,1100,1200,actual,proposed),"different infected never corroborate a relocation");
    wrong=a;wrong.joinBoot++;Check(!persistent(wrong,b,link,1100,1200,actual,proposed),"different rooms never corroborate a relocation");
    wrong=a;wrong.pose.position[0]-=12;Check(!persistent(wrong,b,link,1100,1200,actual,proposed),"single host discontinuity requires a second landing sample");
}

inline void Death(bool noticeFirst,bool shot,bool finisher=false){
    using namespace r194_tests;
    Fixture f;
    f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    const unsigned slot=shot?Shot:Knife;
    const auto now=KnifeAt;
    const auto row=f.book->TrialAt(slot);
    auto notice=f.Proof(slot);
    const auto witness=[&](Id serial,Id at,unsigned generation,bool bullet){
        return f.book->NotePlayerLethal(row,Host,Guest,row.peerId,{serial,at,generation,bullet,finisher},now+1);
    };
    if(noticeFirst){
        f.PeerDead(slot,now-2);f.book->Receive(notice,now);
        f.Frame(now+1);f.Counts(9,0,0);
        Check(!f.scene.calls[slot]&&f.book->Json().find("no linked player lethal wound or finisher")!=std::string::npos,
              "a full-health host remains alive after the ordinary dead page and exact uncaused guest notice");
    }
    Check(!witness(1,now-3100,Gen(slot),shot)&&!witness(2,now,Gen(slot)+1,shot),"a stale wound or recycled native generation cannot authorize a death");
    if(shot&&noticeFirst){Check(witness(27,now,Gen(slot),true),"unrelated same-body shot can be recorded");f.Counts(9,0,0);}
    Check(witness(shot?28:15,now,Gen(slot),shot),"a signed lethal wound binds the exact host and guest");
    if(!noticeFirst){f.PeerDead(slot,now+1);f.book->Receive(notice,now+2);}
    f.Counts(8,1,0);f.book->Receive(notice,now+3);
    f.Frame(now+400);f.Frame(now+850);f.Frame(now+3100);f.Frame(now+3350);
    Check(f.scene.calls[slot]==1,"a verified player death orders the native kill only once across retransmissions");
}
inline void GuestDamageSettlement(){
    using namespace r194_tests;
    constexpr unsigned slot=0;
    for(unsigned scenario=0;scenario<8;++scenario){
        Fixture f;
        f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        const auto row=f.book->TrialAt(slot);
        const auto note=[&](Id host,unsigned generation,float before,float after,Id at){
            return f.book->NoteGuestDamage(row,host,Guest,row.peerId,generation,before,after,at);
        };
        Check(!note(Host+1,Gen(slot),70,1,KnifeAt)&&!note(Host,Gen(slot)+1,70,1,KnifeAt)&&
              !note(Host,Gen(slot),1,1,KnifeAt),"other boot, other generation and unchanged health give no guest history");
        if(scenario!=1)Check(note(Host,Gen(slot),70,1,scenario==4?KnifeAt-31000:KnifeAt),"same-life real guest debit");
        auto notice=f.Proof(slot);
        if(scenario==5)notice.entries[0].bulletSerial=77;
        f.PeerDead(slot,KnifeAt);f.book->Receive(notice,KnifeAt);
        f.scene.reading.health=1;
        for(unsigned step=0;step<=15;++step){
            const auto at=KnifeAt+step*200;
            if(scenario==2&&step==5)f.scene.reading.health=2;
            if(scenario==2&&step==6)f.scene.reading.health=1;
            if(scenario==3&&step==5)f.book->ObserveHostGeneration(row,Gen(slot)+1,at);
            if(scenario==6&&step>=2&&step<=11)continue;
            f.scene.partner=scenario==7&&step==4?ej::PairOwner::Host:ej::PairOwner::Free;
            f.Frame(at);
            f.book->Receive(notice,at+1);
            if(step<10||(scenario&&scenario!=7))f.Counts(9,0,0);
            if(scenario==7&&step==10)f.Counts(8,1,0);
        }
        if(!scenario||scenario==7){
            Check(f.scene.calls[slot]==1&&f.book->TrialAt(slot).killed,
                  "sustained one HP plus guest damage and a bound guest corpse reaches stock death once");
        }
    }
    std::puts("PASS r609 B17 a host pair alone preserves guest damage, two-second credit and one death");
    std::cout<<"PASS r476 persistent host one HP requires same-life guest damage and a bound corpse\n";
}
// The private replay supplies the two peers' measured life and hit times.
inline void RecordedGuestDamage(const char* path){
    using Id=std::uint64_t;
    Id host{},guest{},spawner{},hostId{},guestId{},first{},last{},count{};
    unsigned run{},encounter{},generation{},occurrence{};
    std::ifstream input(path);
    Check(bool(input>>host>>guest>>run>>encounter>>spawner>>occurrence>>hostId>>guestId>>generation>>first>>last>>count),
          "read archived life and notice interval");
    auto book=std::make_unique<ej::EnemyBook>();
    host_hit_fixture::Roster scene;
    book->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);
    book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    book->Link(run,true);book->EnterStandaloneEncounter();
    const auto spawn=book->NaturalSpawn(spawner).key;
    Check(spawn.occurrence==occurrence&&book->RecordSpawn(spawn,77,hostId,ej::WaveSpawnRecipe,false,first-1000,false,0,true,generation),
          "register recorded host occurrence and generation");
    const auto frame=[&](Id tick){scene.now=tick;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);};
    frame(first-900);
    ej::EnemyPage page;
    Check(book->Build(first-899,true,host,guest,page)&&page.count==1&&page.epoch==encounter,"bind recorded boots and encounter");
    page.role=ej::Role::Join;page.sender=guest;page.receiver=host;page.entries[0].id=guestId;
    book->Receive(page,first-800);frame(first-500);
    page.entries[0].flags=ej::EnemyDead;++page.serial;book->Receive(page,first);
    page.guestDeaths=true;page.entries[0].deathTarget=hostId;book->Receive(page,first);
    unsigned contacts{};Id tick{};float before{},after{};
    while(input>>tick>>before>>after){
        Check(before==after&&tick>=first&&tick<=last,"retained physical contact in notice window");
        scene.reading.health=after;frame(tick);
        const auto row=book->TrialAt(0);
        Check(row.alive&&row.peerKilled&&!row.killed,"recorded contact cannot create guest damage history");
        ++contacts;
    }
    // Intermediate retry timestamps were not retained. Reuse the final host
    // tick to test duplicates without inventing extra health samples or clock time.
    for(Id i=1;i<count;++i)book->Receive(page,last);
    frame(last);
    Check(contacts&&book->TrialAt(0).alive&&book->Json().find("settled persistent one HP")==std::string::npos,
          "recorded inputs cannot settle a life without attributed guest damage");
    std::cout<<"PASS archived same-life guest damage replay "<<contacts<<" contacts, "<<count<<" notices\n";
}
inline void Run(){
    Birth();BirthBeforePeerAdvertisement();Drift();Death(false,false);Death(true,false);Death(false,true);Death(true,true);Death(true,false,true);
    std::cout<<"PASS r228 signed birth transforms, corroborated host relocation and player-linked death authority\n";
}
}
