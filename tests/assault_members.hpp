#pragma once
#include "../src/assault_members.hpp"
#include <fstream>

namespace r203_tests {
namespace ad=standalone::assault_director;
namespace am=standalone::assault_members;
namespace ws=standalone::wave_spawns;
namespace aw=standalone::assault_waves;
using Id=std::uint64_t;
using Site=ad::Site;
using Answer=ad::Answer;
constexpr char Pass[]="PASS r203 original Assault members, once-only death credit and late director seals";
struct Row {Id spawner,hostId,handle,ctor,recycle,standin;unsigned occurrence,generation;};
struct Input {
    ws::Scope scope{71,73,1,1};
    Id map=5180291575167387738ULL;
    std::array<Row,3> rows{{
        {8410816843716098218ULL,8419394187464436002ULL,0x74000,22522031,22544218,8419387590394666736ULL,3,79294},
        {8410816843716098218ULL,8419388689906294947ULL,0x75000,22522062,22550968,8419390888929551369ULL,4,79308},
        {8646814886783720135ULL,17821508523882670250ULL,0x76000,22522109,22555343,17821509623394298461ULL,0,79324}
    }};
};
inline void Stall(const Input& in,unsigned which,std::ostream& out){
    auto h=std::make_unique<ad::Director>(),g=std::make_unique<ad::Director>();
    const auto scope=in.scope;Id tick=400;unsigned rows=0;
    h->Link(scope,true);g->Link(scope,false);h->Negotiate(scope);g->Negotiate(scope);
    auto gate=[&](ad::Director& d,Site site,unsigned n){return d.Gate(scope,in.map,site,n,rows,++tick);};
    auto sync=[&](unsigned n){
        tick+=300;bool found=false;
        for(unsigned i=0;i<ad::Limit;++i){const auto w=h->Send(scope,tick);if(!w)break;
            ad::Wave decoded{};Check(ad::Decode(ad::Encode(*w),decoded)&&g->Receive(decoded,scope),"sealed snapshots accepted after reorder");
            if(w->ordinal==n)found=true;
        }Check(found,"requested host wave reached guest");
    };
    Check(gate(*g,Site::First,1)==Answer::Wait,"guest held for first signed wave");gate(*h,Site::First,1);
    if(which!=2)h->Birth(scope,1,in.rows[0].hostId,++tick);
    if(which!=2){const int total=which==3?1:2;h->Hud(scope,in.map,{aw::Kind::Opening,total,total},++tick);}
    sync(1);
    if(which==0){h->Birth(scope,2,in.rows[1].hostId,++tick);sync(1);rows=2;}
    if(which==3){
        rows=1;Check(gate(*g,Site::First,1)==Answer::Allow,"ordinary first start");
        auto prior=*g->Current(scope);h->Birth(scope,2,in.rows[1].hostId,++tick);
        h->Hud(scope,in.map,{aw::Kind::Population,0,-1,in.rows[0].hostId},++tick);sync(1);
        const auto after=*g->Current(scope);Check(prior.members==after.members&&!after.members.Has(2),"post-seal birth left the signed set fixed");
        Check(g->Receive(prior,scope),"older pre-extra snapshot idempotent");
    }else if(which==0)Check(gate(*g,Site::First,1)==Answer::Allow,"last late birth sealed without another HUD call");
    else Check(gate(*g,Site::First,1)==Answer::Wait,"unsealed partial or empty host wave is held while active");
    gate(*h,Site::InRecovery,1);sync(1);
    if(which==1||which==2)Check(gate(*g,Site::First,1)==Answer::Allow,"closed wave admitted even with missing birth pages");
    Check(gate(*g,Site::Died,1)==Answer::Allow&&gate(*g,Site::Poll,1)==Answer::Consumed,"one exit for closed wave");
    gate(*h,Site::Next,2);h->Birth(scope,3,in.rows[2].hostId,++tick);
    h->Hud(scope,in.map,{aw::Kind::Opening,1,1},++tick);sync(2);rows=3;
    Check(gate(*g,Site::Next,2)==Answer::Allow&&gate(*g,Site::Next,2)==Answer::Consumed,"following wave admitted once");
    Check(gate(*g,Site::EventSuccess,2)==Answer::Wait,"success waits for host");
    gate(*h,Site::InSuccess,2);sync(2);
    Check(gate(*g,Site::Poll,2)==Answer::Allow&&gate(*g,Site::EventSuccess,2)==Answer::Allow&&
          gate(*g,Site::RecoverySuccess,2)==Answer::Consumed,"following wave exits and succeeds exactly once");
    out<<"{\"host\":"<<h->Json()<<",\"guest\":"<<g->Json()<<"}";
}
struct Scene:host_hit_fixture::Roster {
    std::vector<Id> killed;
    ej::EnemyReading ReadEnemy(Id id)const{
        return std::find(killed.begin(),killed.end(),id)==killed.end()?reading:ej::EnemyReading{false,true};
    }
    bool Die(Id id){Check(std::find(killed.begin(),killed.end(),id)==killed.end(),"no second native order");killed.push_back(id);return true;}
};
struct Seat {
    am::Registry members;ws::Ledger births;ej::EnemyBook book;Scene scene;
    void Start(ws::Scope s,bool host){members.Link(s,host);births.Link(s,host);
        book.Configure(host?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);
        book.HostAuthority(true);book.Link(s.run,true);book.EnterStandaloneEncounter();}
    void Poll(Id now){scene.now=now;book.AfterStandaloneFrame(scene,ej::VmCallSite,1);}
};
inline void WaveEndSettlement(const Input& in,std::ostream& out){
    auto guest=std::make_unique<Seat>();const auto s=in.scope;guest->Start(s,false);
    const auto& row=in.rows[0];const Id at=row.ctor;
    ws::Birth b{row.spawner,33,row.hostId,4,static_cast<std::uint16_t>(row.occurrence)};
    ws::LocalBody body{b.hostId,0x20700,row.generation,row.handle};
    guest->members.Born(s,b,false,at);Check(guest->members.Returned(s,2,4,b.spawner,body,at),"retained VM at host close");
    guest->members.Service(s,guest->book,at);
    Check(!guest->members.ProtectsFromSettlement(s,body,guest->book,at),"a reservation alone cannot block host-close settlement");
    ej::EnemyPage p{};p.role=ej::Role::Host;p.sender=s.host;p.receiver=s.guest;p.seq=s.run;p.epoch=s.encounter;p.serial=p.total=p.count=1;
    auto& e=p.entries[0];e.spawner=b.spawner;e.id=b.hostId;e.occurrence=b.occurrence;e.recipe=ej::WaveSpawnRecipe;e.flags=ej::EnemyAlive;
    guest->book.Receive(p,at+1);
    Check(guest->members.ProtectsFromSettlement(s,body,guest->book,at+1),"fresh matching host roster protects pending registration");
    const auto stale=at+ej::EnemyFreshMs+2;
    const auto staleRow=guest->book.Local(body.id);
    Check(staleRow.paired&&staleRow.peerAlive&&!guest->members.ProtectsFromSettlement(s,body,guest->book,stale),
          "a retained alive bit without a fresh sample cannot freeze settlement");
    guest->members.SettlementOrder(s,body,guest->book,true);
    guest->members.Death(s,2,body.id,stale+1);guest->members.Service(s,guest->book,stale+2);
    ej::EnemyPage ordinary{},proof{};Check(guest->book.Build(stale+3,true,s.guest,s.host,ordinary,&proof)&&ordinary.count==1&&
        ordinary.entries[0].flags==ej::EnemyDead&&!proof.count,"host-directed cleanup never emits a player kill notice");
    Check(guest->members.Json().find("host wave-end settlement")!=std::string::npos,"cleanup origin retained");
    out<<"{\"guestDeathNotices\":"<<unsigned(proof.count)<<",\"ordinaryState\":"<<unsigned(ordinary.entries[0].flags)<<",\"ledger\":"<<guest->members.Json()<<"}";
}
inline void Members(const Input& in,std::ostream& out){
    auto host=std::make_unique<Seat>(),guest=std::make_unique<Seat>();
    const auto s=in.scope;host->Start(s,true);guest->Start(s,false);
    const auto& rows=in.rows;const Id base=rows[0].ctor,offset=187766050; // Host clock offset from the paired review.
    ad::Wave w{s,in.map,11,2,ad::Phase::Active};w.sealed=true;
    std::array<ws::Birth,3> births{};std::array<ws::LocalBody,3> bodies{};
    const ws::Point point{20,1,7};
    for(unsigned i=0;i<3;++i){
        const auto& r=rows[i];
        ws::Birth opening{r.spawner,8,200+i,static_cast<std::uint16_t>(i+1),static_cast<std::uint16_t>(40+i),point,true};
        Check(guest->births.Receive({s,opening,3,false,true},base-100),"earlier contiguous birth");
        Check(guest->members.Returned(s,1,i+1,r.spawner,{200+i,0x40000+i*16,17+i,0x51+i},base-100),"prior three VM returns");
    }
    for(unsigned i=0;i<3;++i){
        const auto& r=rows[i];auto slot=static_cast<std::uint16_t>(i+4);
        w.members.Set(slot);w.outstanding.Set(slot);
        births[i]={r.spawner,800+i,r.hostId,slot,static_cast<std::uint16_t>(r.occurrence),point,true};
        bodies[i]={r.hostId,0x10000+0x100*i,r.generation,r.handle}; // Fixture VM addresses, archived IDs/handles/generations.
        Check(guest->members.Returned(s,2,0,r.spawner,bodies[i],r.ctor,&point),"retain actual original before any host birth");
        ws::Message claim;Check(guest->members.Claim(s,r.ctor,claim)&&claim.birth.slot==slot,"original claimed its own constructor point");
        const auto key=host->book.OrderedKey(s.run,s.encounter,r.spawner,static_cast<std::uint16_t>(r.occurrence));
        Check(host->book.RecordSpawn(key,800+i,r.hostId,ej::WaveSpawnRecipe,false,offset+r.ctor+5,true,0,true,180+i,true),"host combat constructor");
        host->members.Born(s,births[i],false,offset+r.ctor+5);
        Check(host->members.Returned(s,2,slot,r.spawner,{r.hostId,0x50000+i*16,180+i,0x61+i},offset+r.ctor+5),"host VM receipt");
    }
    host->Poll(offset+base+150);ej::EnemyPage hostPage{},ordinary{},proof{};
    Check(host->book.Build(offset+base+160,true,s.host,s.guest,hostPage),"host live roster");
    guest->book.Receive(hostPage,base+160);guest->members.Wave(w);
    auto publish=[&](unsigned i,Id at){
        const auto& b=births[i];ws::Message decoded{};
        Check(ws::Decode(ws::Encode({s,b,6,false,true}),decoded)&&guest->births.Receive(decoded,at),"ordered birth datagram");
        guest->members.Born(s,b,false,at);guest->members.Service(s,guest->book,at,&guest->births);
        const auto key=guest->book.OrderedKey(s.run,s.encounter,b.spawner,b.occurrence);
        Check(guest->book.SpawnRecorded(key,b.hostId),"combat registered the VM original on receipt, without a root sample or relookup");
    };
    publish(2,base+200);publish(0,base+210);publish(2,base+220);
    guest->Poll(base+260);
    Check(guest->book.Build(base+270,true,s.guest,s.host,ordinary)&&ordinary.count==2,"two original guest members published first");
    host->book.Receive(ordinary,offset+base+270);host->Poll(offset+base+500);
    Check(guest->members.Next(s,2,w).exhausted,"no new constructor can fill any of the three original reservations");
    auto mask=guest->members.OrdinarySlots(s);
    Check(guest->births.Maintain(s,base+1200,&mask).job==ws::Job::None,"repair cannot fill a reserved director slot");
    for(unsigned i:{0u,2u,1u}){
        const auto& b=bodies[i];
        const Id at=base+(i==0?3000:i==2?6000:9000); // The r201 HUD supplies victim order but has no event ticks.
        ws::LocalBody replacement{rows[i].standin,b.actor,b.generation+1,b.handle};
        Check(!guest->members.Returned(s,3,7+i,rows[i].spawner,replacement,at-1),"recycle evidence alone cannot release a living original");
        guest->members.Death(s,3,b.id,at-1);guest->members.Death(s,2,b.id,at);guest->members.Death(s,2,b.id,at+1);
        guest->members.Service(s,guest->book,at+2,&guest->births);
    }
    // The original for slot 5 has already died and its handle recycled before its host birth arrives.
    std::array<unsigned,3> recycleOrder{0,1,2};
    for(auto i:recycleOrder){
        const auto& b=bodies[i];const auto at=rows[i].recycle;
        const auto p=guest->members.Probe(s,at);Check(p&&p->vm==b,"probe visits the exact terminal original");
        guest->members.Observed(s,*p,{},at);guest->members.Observed(s,*p,{b.id,b.actor+64,b.generation,b.handle},at);
        guest->members.Observed(s,*p,{rows[i].standin,b.actor+128,b.generation+1,b.handle+16},at);
        Check(guest->members.Json().find("\"verifiedRecycleTick\":"+std::to_string(at))==std::string::npos,"missing, relocated and foreign handles preserve ownership");
        guest->members.Observed(s,*p,{rows[i].standin,b.actor+128,b.generation+1,b.handle},at);
    }
    Id late=rows[2].recycle+300;
    ad::Wave next=w;next.ordinal=3;next.members={};next.outstanding={};
    for(unsigned i=0;i<3;++i)next.members.Set(7+i);
    guest->members.Wave(next);
    Check(guest->members.Next(s,3,next).slot==7,"new wave cannot spend its constructor on older slot 5 while that birth is missing");
    publish(1,late);publish(1,late+1);
    Check(!guest->members.Returned(s,3,5,rows[1].spawner,{rows[1].standin,0x90000,22,777},late+2),"later stock cannot occupy a closed original slot");
    Check(guest->book.Build(late+5,true,s.guest,s.host,ordinary,&proof)&&ordinary.count==3&&proof.count==3,"all three originals emitted existing guest death notices");
    ej::EnemyPage decoded{};Check(ej::DecodeEnemies(ej::EncodeEnemies(proof),decoded)&&decoded==proof,"real guest death wire");
    host->book.Receive(proof,offset+late+6); // A terminal-only notice can precede its ordinary page.
    host->book.Receive(ordinary,offset+late+7);
    host->book.Receive(proof,offset+late+8);host->book.Receive(proof,offset+late+9);
    ej::EnemyPage credited{};Check(host->book.Build(offset+late+10,true,s.host,s.guest,credited)&&credited.count==3,"host advertised credited deaths");
    for(unsigned i=0;i<3;++i){
        Check(credited.entries[i].flags==ej::EnemyDead,"every paired occurrence credited exactly once");
        Check(ordinary.entries[i].id==proof.entries[i].id&&proof.entries[i].id==proof.entries[i].deathTarget,"both sides of notice name original");
    }
    host->Poll(offset+late+220);host->Poll(offset+late+620);
    Check(host->scene.killed.size()==3,"three native host deaths after three logical credits");
    for(const auto& r:rows)host->members.Death(s,2,r.hostId,offset+late+630);
    guest->book.Receive(credited,late+640);
    host->members.Service(s,host->book,offset+late+800);guest->members.Service(s,guest->book,late+800);
    ej::EnemyPage repeated{};Check(guest->book.Build(late+801,true,s.guest,s.host,ordinary,&repeated)&&!repeated.count,"host acknowledgement stops death offers");
    nr_enemy::Signer signer(ej::Digest{});auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto tag){auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    auto exchange=[&](am::Registry& from,am::Registry& to,Id at){
        unsigned sent{};while(from.SendAudit(s,at,sign,[&](auto packet){
            Check(!to.ReceiveAudit(s,packet,false,verify),"old capability cannot take audit");
            auto wrong=s;++wrong.run;Check(!to.ReceiveAudit(wrong,packet,true,verify),"prior run rejected");
            std::vector<std::uint8_t> bad(packet.begin(),packet.end());bad.back()^=1;
            Check(!to.ReceiveAudit(s,bad,true,verify)&&!from.ReceiveAudit(s,packet,true,verify),"bad tag and wrong direction rejected");
            Check(to.ReceiveAudit(s,packet,true,verify)&&to.ReceiveAudit(s,packet,true,verify),"peer timing readback idempotent");
            ++sent;return true;
        })){}Check(sent==3,"three signed member timelines");
    };
    exchange(host->members,guest->members,offset+late+805);exchange(guest->members,host->members,late+805);
    const auto hostJson=host->members.Json();
    for(unsigned i=0;i<3;++i){
        auto birth=births[i];birth.slot=static_cast<std::uint16_t>(7+i);birth.hostId=rows[i].standin;birth.occurrence+=7;
        guest->members.Born(s,birth,false,late+900+i);
        const auto p=guest->members.Next(s,3,next);
        Check(p.slot==birth.slot&&p.choice.birth==birth,"later native wave selects its own signed birth");
        const auto& old=bodies[i];
        Check(guest->members.Returned(s,3,p.slot,birth.spawner,{birth.hostId,old.actor+128,old.generation+1,old.handle},late+950+i),"recycled slot returns only to a new wave");
        guest->members.Service(s,guest->book,late+950+i);
    }
    Check(guest->members.Next(s,3,next).exhausted,"three later constructors consumed exactly once");
    const auto guestJson=guest->members.Json();host->members.Link({},false);guest->members.Link({},false);
    Check(host->members.Json()==hostJson&&guest->members.Json()==guestJson,"both peer ledgers survive teardown");
    out<<"{\"host\":"<<hostJson<<",\"guest\":"<<guestJson<<",\"hostRoster\":"<<host->book.Json()<<",\"guestRoster\":"<<guest->book.Json()<<"}";
}
inline void OrdinaryAndCapabilities(const Input& in){
    using C=standalone::r97_melee::PlayerCatalogue;
    using Messages=standalone::r97_melee::Messages;
    using Stream=standalone::r97_melee::Stream;
    const auto scope=in.scope;const Id version=73,at=20000;
    nr_enemy::Link h{scope.host,scope.guest,scope.run,scope.encounter,at,true,true,true};auto g=h;g.host=false;
    Messages hc(Stream::PlayerDodges),gc(Stream::PlayerDodges);
    nr_enemy::Signer signer(ej::Digest{});const auto sign=[&](auto data){return signer.Mac(data);};
    const auto verify=[&](auto data,auto tag){auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    auto toGuest=[&](auto p){return gc.Receive(p,g,version,g.at,verify);};
    auto toHost=[&](auto p){return hc.Receive(p,h,version,h.at,verify);};
    hc.Send<C::IncludeAssaultMembers>(h,version,at,sign,toGuest,true);
    gc.Send<C::IncludeAssaultDirector>(g,version,at,sign,toHost,true);
    Check(hc.SupportsAssaultDirector(version)&&!hc.SupportsAssaultMembers(version)&&!gc.SupportsAssaultMembers(version),"mixed pair keeps director 15");
    h.at=g.at=at+2500;
    gc.Send<C::IncludeAssaultMembers>(g,version,g.at,sign,toHost,true);
    Check(hc.SupportsAssaultMembers(version)&&gc.SupportsAssaultMembers(version),"both advertise member capability 16");
    auto host=std::make_unique<am::Registry>(),guest=std::make_unique<am::Registry>();host->Link(scope,true);guest->Link(scope,false);
    auto orders=std::make_unique<ws::Ledger>();orders->Link(scope,false);
    ws::Birth b{in.rows[0].spawner,99,in.rows[0].hostId,1,3};ws::Message m{scope,b,1,false,true};
    host->Born(scope,b,false,at);guest->Born(scope,b,false,at);
    Check(orders->Receive(m,at),"post-seal actor has an ordinary birth record");
    Check(host->Returned(scope,1,1,b.spawner,{b.hostId,0x200,4,0x20},at,nullptr,true),"post-seal birth classified by host");
    Check(host->SendAudit(scope,at,sign,[&](auto p){return guest->ReceiveAudit(scope,p,true,verify);}),"ordinary classification received");
    const auto mask=guest->OrdinarySlots(scope);Check(mask[0],"two peers agree on post-seal ordinary birth");
    Check(orders->Receive(m,at+1500),"ordinary peer remains active");
    const auto work=orders->Maintain(scope,at+1500,&mask);
    Check(work.job==ws::Job::Backfill&&work.choice.birth==b,"ordinary actor still reaches normal birth path");
    ad::Wave sealed{scope,in.map,8,1,ad::Phase::Active};sealed.sealed=true;
    Check(guest->Next(scope,1,sealed).exhausted,"extra birth cannot become a VM member of a sealed wave");
}
inline void Replay(const Input& in,std::ostream& out){
    OrdinaryAndCapabilities(in);
    out<<"{\"settlement\":";WaveEndSettlement(in,out);
    out<<",\"director\":[";
    for(unsigned i=0;i<4;++i){if(i)out<<',';Stall(in,i,out);}
    out<<"],\"originals\":";Members(in,out);out<<"}";
}
inline void Archive(const char* path,const char* result){
    Input in;std::ifstream f(path);f>>in.scope.host>>in.scope.guest>>in.scope.run>>in.scope.encounter>>in.map;
    for(auto& r:in.rows)f>>r.spawner>>r.hostId>>r.handle>>r.ctor>>r.recycle>>r.standin>>r.occurrence>>r.generation;
    Check(bool(f),"r201 original member archive");std::ofstream out(result);Replay(in,out);Check(bool(out),"member replay journal");
}
inline void Run(){std::ostringstream out;Replay(Input{},out);std::cout<<Pass<<"\n";}
}
