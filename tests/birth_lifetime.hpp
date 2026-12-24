#pragma once
#include "../src/spawn_choices.hpp"

namespace birth_lifetime_tests {
using namespace r40_wave_tests;
using Id=std::uint64_t;
namespace ad=standalone::assault_director;
namespace sc=ad::script;
namespace tr=standalone::wave_trace;
namespace obs=standalone::spawn_choices;
namespace outcome=standalone::encounter_outcome;
using E=outcome::Event;

// Oracle: the first valid credit belongs to the open attempt and its exact
// peer pair. Losing presence pauses recording but does not start a new attempt.
inline void CreditSchedules(){
    auto journal=std::make_unique<outcome::Journal>();
    const auto room=tr::Of(Room);
    auto peer=room;peer.guest++;
    auto other=room;other.encounter++;
    unsigned schedules{},checks{};
    std::array<unsigned,8> steps{0,1,2,3,4,5,6,7};
    do{
        Id ticket=10+2*Id(schedules),clock=100,credit{};
        bool recording=true,over=false;
        auto start=[&]{journal->Begin(ticket,Room.run,91,{clock,Room.run},true);};
        start();
        const auto stale=journal->Active()-1;
        for(auto step:steps){
            ++clock;
            const auto token=journal->Active();
            switch(step){
            case 0:case 1:
                journal->Note(token,E::Credited,{clock,Room.run},room);
                if(recording&&!over&&!credit)credit=clock;
                break;
            case 2:
                journal->Note(token,E::PostFlow,{clock,Room.run});
                if(recording)over=true;
                break;
            case 3:journal->Suspend();recording=false;break;
            case 4:start();recording=true;break;
            case 5:++ticket;start();recording=true;over=false;credit=0;break;
            case 6:journal->Note(token,E::Complete,{clock,Room.run});break;
            case 7:
                journal->Note(stale,E::Credited,{clock,Room.run},room);
                journal->Note(token,E::Credited,{clock,Room.run+1},room);
                journal->Note(token,E::Credited,{clock,0},room);
                journal->Note(token,E::Credited,{clock,Room.run},{});
                break;
            }
            Check(journal->GuestCredit(room)==credit&&!journal->GuestCredit(peer)&&
                  !journal->GuestCredit(other),"attempt credit diverged from independent model");
            ++checks;
        }
        ++schedules;
    }while(std::next_permutation(steps.begin(),steps.end()));
    journal->Begin(1,Room.run,91,{1,Room.run},false);
    journal->Note(journal->Active(),E::Credited,{2,Room.run},room);
    Check(!journal->GuestCredit(room),"local credit is not guest authority");
    std::cout<<"PASS credit schedules "<<schedules<<" prefixes "<<checks<<'\n';
}

inline void LifeSchedules(){
    // Each request sees a sealed roster. Only received, unclaimed live
    // occurrences are eligible. A terminal message is itself a receipt.
    auto registry=std::make_unique<standalone::assault_members::Registry>();
    std::array<unsigned,8> steps{0,1,2,3,4,5,6,7};
    unsigned schedules{},checks{};
    auto a=Record(0).birth,b=Record(1).birth;
    a.slot=7;a.occurrence=3;a.hostId=8419394187464436002ULL;
    b.slot=8;b.occurrence=4;b.hostId=8419388689906294947ULL;
    do{
        auto room=Room;room.run+=schedules;
        registry->Link(room,false);
        ad::Wave wave{room,91,1,1,ad::Phase::Active};wave.sealed=true;
        wave.members.Set(7);wave.members.Set(8);wave.outstanding=wave.members;
        registry->Wave(wave);
        bool present[2]{},retired[2]{},taken[2]{};
        Id tick=1;
        for(auto step:steps){
            ++tick;
            if(step<4){
                unsigned i=step/2;
                present[i]=true;retired[i]|=step==1;
                registry->Born(room,i?b:a,step==1,tick);
            }else if(step==4){
                auto remote=room;++remote.guest;
                registry->Born(remote,b,true,tick);
                if(present[1]){auto wrong=b;++wrong.occurrence;registry->Born(room,wrong,true,tick);}
            }else{
                unsigned expected{};
                for(unsigned i=0;i<2;++i)if(present[i]&&!retired[i]&&!taken[i]){expected=7+i;break;}
                // The production gate cannot admit an incomplete sealed roster.
                if(!present[0]||!present[1])continue;
                const auto pick=registry->Next(room,1,wave,true);
                Check(pick.slot==expected&&pick.exhausted==!expected,"wrong member lifetime");
                if(expected){
                    Check(pick.choice.birth==(expected==7?a:b),"wrong host occurrence");
                    taken[expected-7]=true;
                    Check(registry->Returned(room,1,expected,Runner,{1100+tick,2100+tick,unsigned(tick),3100+tick},tick),
                        "a member must be returned once");
                }
                registry->EndNative(room,1,pick);++checks;
            }
        }
        ++schedules;
    }while(std::next_permutation(steps.begin(),steps.end()));
    std::cout<<"PASS roster schedules "<<schedules<<" admitted calls "<<checks<<'\n';
    registry->Link(Room,false);
    ad::Wave wave{Room,91,1,1,ad::Phase::Active};wave.sealed=true;
    for(unsigned i=7;i<=10;++i){
        auto birth=a;birth.slot=static_cast<std::uint16_t>(i);birth.hostId+=i-7;
        if(i>7)birth.spawner=Stalker;
        registry->Born(Room,birth,false,173274390);wave.members.Set(i);
    }
    registry->Wave(wave);registry->Born(Room,a,true,173281236);
    tr::Row gate{};gate.scope=99;gate.requested=Runner;gate.tick=173287953;
    const auto before=tr::journal.Size();
    for(unsigned i=8;i<=11;++i){
        const auto pick=registry->Next(Room,1,wave,true,0,&gate);
        Check(i==11?pick.exhausted&&pick.slot==0:pick.slot==i,"never construct a closed runner");
        if(i!=11)Check(registry->Returned(Room,1,i,Stalker,{1000+i,2000+i,i,3000+i},++gate.tick),"return live member");
        registry->EndNative(Room,1,pick);
    }
    Check(tr::journal.Size()==before+1&&tr::journal.Line(before).find("host closed")!=std::string::npos,
          "the first skipped lifetime is visible exactly once");
    b.slot=11;wave.ordinal=2;wave.members={};wave.members.Set(11);registry->Wave(wave);
    registry->Born(Room,b,false,173360093);
    const auto next=registry->Next(Room,2,wave,true);
    Check(next.slot==11&&registry->Returned(Room,2,11,Runner,{a.hostId,5000,1709841,6000},173360094),
          "a different guest generation may reuse an earlier host number");
    registry->EndNative(Room,2,next);
}

inline void Hunted(){
    for(unsigned mode=0;mode<4;++mode){
        wave_gate_fixture::Driver d;
        const auto t=d.now;
        standalone::infected_archetype::registry.Observe(en::scopeVersion.load(),Stalker,encounter_start::Sid("infected-stalker"));
        auto& journal=outcome::journal;
        journal.Begin(9001+mode,Room.run,42,{t,Room.run},true);
        const auto token=journal.Active();
        bool complete=false;
        for(unsigned i=0;i<732;++i){
            const auto when=t+Id(i)*14999/731;
            if(!complete&&when>=t+7468){
                journal.Note(token,E::Complete,{t+7422,Room.run});
                if(mode)journal.Note(token,E::Credited,{t+7468,Room.run},tr::Of(Room));
                if(mode==2)journal.Begin(9002+mode,Room.run,43,{when,Room.run},true);
                complete=true;
            }
            Check(d.Try(when,Stalker)&&!d.returns,"waiting call constructed too soon");
        }
        if(mode==3){
            auto signedBirth=Record(0);signedBirth.birth.spawner=Stalker;
            Check(d.Receive(signedBirth,t+15015),"signed arrival at release");
        }
        const auto previous=tr::journal.Size();
        Check(!d.Try(t+15015,Stalker),"guest should finish its wait");
        const bool expected=mode!=1;
        Check(bool(d.out)==expected&&d.returns==unsigned(expected)&&d.fixture.calls==unsigned(expected),
              "wrong unsigned constructor disposition after 732 yields");
        if(mode==1){
            bool found=false;
            for(unsigned n=previous;n<tr::journal.Size();++n){
                const auto line=tr::journal.Line(n);
                found|=line.find("credited without host birth")!=std::string::npos&&
                       line.find(std::to_string(t+7468))!=std::string::npos;
            }
            Check(found,"credit time and reason recorded with the call");
        }
        journal.Suspend();
    }
    std::cout<<"PASS Hunted 732 yields, credit, live fallback, new attempt, signed arrival\n";
}
inline void PartnerRegions(){
    namespace sp=standalone::spawn_partner;
    namespace wire=standalone::tw_state;
    namespace anim=standalone::animation;
    constexpr Id region=18358537961751414308ULL,now=260956671;
    nr_enemy::Link link{3,4,2,1,now,true,true,true};
    standalone::tw_player_native::PublicSession session{3,4,11,19,true};
    anim::Binding binding{};
    binding.local={64,7};binding.partner={128,9};binding.look=30;binding.place={101,102,2};binding.ticket=11;
    anim::Lease lease(binding);
    auto local=lease.local,peer=lease.partner;
    auto channel=std::make_unique<wire::Channel>();
    channel->Bind(11,lease.place,30);
    const auto send=[&](unsigned seq,bool alive,bool cached){
        wire::Frame f{};f.lifeStartSeq=alive?1:seq;f.ownerAlive=alive;
        f.locator.position={63.4623f,-4.86239f,475.536f};
        wire::Header h{wire::Kind::State,{lease.place,30,7},seq,2000000ull+seq*16000ull,cached};
        join_flow::Bytes32 key{};key[7]=23;
        const auto packet=wire::Wrap(h,true,key,wire::Encode(f));
        wire::Span payload;wire::Header verified{};
        Check(wire::Open(packet,false,key,verified,payload)&&
              channel->Receive(verified,payload,11,now,double(now)),"receive signed partner root");
    };
    send(1,true,false);
    wire::Remote remote{};
    Check(channel->PumpWith(11,lease.place,30,[](auto,auto,auto){},[](double t){return t;},&remote),"player frame");
    auto sample=sp::Capture(13,session,lease,remote);
    const standalone::evidence::Point birth{58.8708f,-4.93641f,477.84f,true};
    Check(std::abs(sample.point.Distance(birth)-5.137681f)<.001f,"Capture slot 3 measured guest distance");
    Id scope=13,tick=now;
    auto current=[&](const sp::Sample& s){
        return sp::Matches(s,link,scope,tick,session,lease,local,peer)&&channel->SpawnCurrent(s.epoch);
    };
    auto begin=[&](Id pass=0,Id frame=190){
        return sp::pending.Begin(&lease,region,pass,tick,current,[&](auto p){
            Check(p==sample.point,"locator must use the owner");return frame;
        });
    };
    obs::Row row{};
    auto decide=[&](Id pass=0,Id stock=0,Id inside=1,Id locator=190,Id key=0){
        row={};row.tick=tick;
        return obs::Decision(std::array<Id,7>{obs::AvoidPartner,key?key:region,stock,0,inside,pass,locator},&lease,tick,current,row);
    };
    sp::Publisher publisher;
    publisher.Publish(sample);
    obs::Journal<1> store;
    for(bool traces:{true,false,true}){
        standalone::trace_options::wave=traces;
        Check(begin()==190&&decide()==1&&!decide(),"one use, independent of recording");
        Check(begin(1)==190&&decide(1)==1&&row.effective&&row.raw==0,"later region in the first pass");
        if(traces)store.Note(row);
    }
    Check(store.Full()&&store.Lost()==1&&store.Line(0).find("\"sampleAgeMs\":0")!=std::string::npos&&
          store.Line(0).find("\"raw\":0,\"effective\":1,\"pass\":1")!=std::string::npos,"decision evidence");
    Check(begin(2)&&!decide(2)&&row.pass==2&&!row.effective,"stock retry");
    Check(begin()&&!decide(0,1,0)&&row.effective,"stock wins");
    Check(begin()&&!decide(0,0,2)&&begin()&&!decide(0,0,3)&&begin()&&!decide(0,0,0),"only explicit inside");
    Check(!begin(0,0)&&!decide(0,0,1,0)&&begin()&&!decide(0,0,1,191)&&
          begin()&&!decide(0,0,1,190,region+1)&&begin()&&!decide(2),"missing or different locator, region or pass");
    Check(begin()&&!obs::Decision(std::array<Id,1>{obs::AvoidPartner},&lease,tick,current,row)&&!decide(),
          "bad event consumes its proof");
    Check(begin()!=0,"fresh before changed scope");++scope;Check(!decide()&&!begin(),"changed scope");--scope;
    Check(begin()!=0,"current before republish");sp::latest.Store(sample);Check(!decide(),"changed snapshot");
    sp::latest.Store({});auto reused=sample;++reused.pair.scope;publisher.Publish(reused);
    Check(!sp::latest.Load().received,"old sequence cannot inherit new scope");publisher.Publish(sample);
    Check(begin()!=0,"verified seats");++peer.generation;Check(!decide()&&!begin(),"recycled partner");peer=lease.partner;
    local={};Check(!begin(),"lost local seat");local=lease.local;
    tick=now+350;Check(begin()&&decide(),"fresh boundary");tick=now+351;Check(!begin(),"stale owner");
    tick=now-1;Check(!begin(),"future owner");tick=now;
    link.host=false;Check(!begin(),"guest");link.host=true;link.connected=false;Check(!begin(),"solo");link.connected=true;
    native_join::practiceProfile=true;Check(!begin(),"practice");native_join::practiceProfile=false;
    for(auto* key:{&link.hostBoot,&link.joinBoot,&session.ticket,&session.serial,&lease.place.node}){
        ++*key;Check(!begin(),"room or session changed");--*key;
    }
    link.at=now-501;Check(!begin(),"expired pair");link.at=now;
    for(unsigned i=0;i<7;++i){
        auto changed=remote;
        if(i==0)changed.ownerAlive=false;
        if(i==1)changed.cachedLocator=true;
        if(i==2)changed.ownerLocator.position[0]=std::numeric_limits<float>::infinity();
        if(i==3)changed.ownerLocator.rotation={};
        if(i==4)changed.owner.place.start++;
        if(i==5)changed.owner.look++;
        if(i==6)changed.seq=0;
        sp::latest.Store(sp::Capture(13,session,lease,changed));
        Check(!begin(),"missing, cached, dead, wrong room, look or bad locator");
    }
    sp::latest.Store(sample);Check(begin()!=0,"before withdrawal");
    send(2,true,true);Check(!decide()&&!begin(),"queued cached state revokes before pump");
    send(3,true,false);
    Check(channel->PumpWith(11,lease.place,30,[](auto,auto,auto){},[](double t){return t;},&remote),"resume owner");
    sp::latest.Store(sp::Capture(13,session,lease,remote));Check(begin()!=0,"fresh resumed owner");
    send(4,false,false);Check(!decide()&&!begin(),"queued death revokes before pump");
    channel->Disconnect();sp::latest.Store({});
    tr::Journal<1> journal;
    tr::Row construction{};construction.event=tr::Event::Construction;construction.host=true;construction.claimOffered=true;
    journal.Note(construction);
    Check(journal.Line(0).find("\"guestClaimOffered\":1,\"guestClaimApplied\":0")!=std::string::npos,"claim evidence");
    std::cout<<"PASS partner spawn regions, signed Capture root, revalidation, withdrawals, stock retry and claim evidence\n";
}
inline void Theater(){
    namespace th=standalone::theater;
    namespace bi=standalone::boss_infected;
    using Book=bi::Book;
    constexpr th::Room room{11,12,6,1};
    constexpr unsigned sources[]{1,0,2,2,2,1};
    constexpr Id ticks[]{262688937,262690593,262690906,262694796,262697921,262702062};
    constexpr unsigned generations[]{973632,975989,976319,980548,984083,988103};
    constexpr Id ids[]{14143771968201150559ULL,7629593654114220129ULL,6908405337639402224ULL,
                       6908406437151030435ULL,6908407536662658646ULL,14143770868689522348ULL};
    encounter_join::Digest secret{};secret[0]=9;encounter_join::Signer signer(secret);
    auto start=[&](bool host,unsigned factor){
        th::State s;s.scope=host?86:25;s.room=room;s.host=host;s.factor=factor;
        s.path.fill(host?th::Path::Repeat:th::Path::Committed);
        s.peer.fill(host?th::Path::Committed:th::Path::Repeat);
        s.until=ticks[5]+10000;s.peerAt=ticks[0];return s;
    };
    for(unsigned factor=1;factor<=8;++factor){
        auto h=start(true,factor),g=start(false,factor);
        auto guest=std::make_unique<Book>();boss_infected_tests::Start(*guest);
        unsigned n[3]{},rows{},lost{};
        for(unsigned j=0;j<6;++j){
            const unsigned type=sources[j];const auto source=th::Sources[type];
            Check(!standalone::wave_spawns::WaveTemplate(source),"Theater stays outside wave recipes");
            unsigned copy{};
            for(;;){
                const auto now=ticks[j]+copy;
                th::Request request{source,j/3+1,j%3,copy};
                const auto ord=static_cast<std::uint16_t>(n[type]);
                const auto id=bi::ScriptId(source,ord);
                Check(id!=bi::Special,"unique named boss");
                th::Proof proof{ord,40,th::Witness::Missing,true,false};
                g.peerAt=h.peerAt=now;
                if(factor==1){
                    Check(!h.Ready(request.phase,now)&&id==ids[j],"stock helper keeps six original occurrences");++rows;++n[type];break;
                }
                Check(g.Prepare(g.scope,request,proof,now)==th::Wait,"no construction before a matching decision");
                Check(h.Prepare(h.scope,request,proof,now)==th::Construct&&h.Allowed(h.armed[type],proof,now),
                      "single host reservation");
                const auto ticket=h.armed[type];const auto gen=generations[j]+copy;
                h.Constructed({ticket,3,0,id,th::Types[type],gen,0,0,0,true});
                const bool more=h.Finish(h.scope,request,id,true,40,now);
                Check(!h.Finish(h.scope,request,id,true,40,now),"duplicate append cannot commit twice");
                th::Update send{room,true,++h.serial,factor,h.committed,h.path},got{};
                auto packet=th::Encode(signer,send);
                packet.back()^=1;
                Check(!th::Decode(signer,packet,got),"unsigned decision rejected");packet.back()^=1;
                ++lost;send.serial=++h.serial;
                Check(th::Decode(signer,th::Encode(signer,send),got)&&g.Receive(got,now),"retried complete prefix");
                Check(!g.Receive(got,now)&&th::Decode(signer,packet,got)&&!g.Receive(got,now),"duplicates and reordered prefixes ignored");
                const auto key=guest->PeekNaturalSpawn(source);
                Check(key.occurrence==ord&&guest->ScriptHost(key,id,11,12,now)==Book::ScriptWitness::Missing,
                      "no position-only authority");
                if(copy)Check(g.Prepare(g.scope,request,proof,now)==th::Wait,"an extra needs a living signed body");
                encounter_join::EnemyPage page{};page.sender=11;page.receiver=12;page.seq=6;page.epoch=1;
                page.serial=rows+1;page.count=1;page.total=static_cast<std::uint16_t>(rows+1);
                auto& e=page.entries[0];e.id=id;e.spawner=source;e.occurrence=ord;e.flags=encounter_join::EnemyAlive;e.health=70;
                guest->Receive(page,now);
                Check(guest->ScriptHost(key,id,11,12,now)==Book::ScriptWitness::Living&&
                      guest->ScriptHost(key,id,11,13,now)==Book::ScriptWitness::Closed,"fresh witness and exact receiver");
                proof.peer=th::Witness::Live;
                Check(g.Prepare(g.scope,request,proof,now)==th::Construct&&g.Allowed(g.armed[type],proof,now),"guest drains in ordinal order");
                auto stale=proof;stale.current=false;
                Check(!g.Allowed(g.armed[type],stale,now),"last check rejects an exit");
                stale=proof;stale.peer=th::Witness::Terminal;
                if(copy)Check(!g.Allowed(g.armed[type],stale,now),"last check rejects terminal extra");
                Check(guest->RecordSpawn(key,0,id,0,false,now,true,0,true,gen,false,0,9000+rows),"script birth retains native handle");
                const auto v=guest->Local(id);
                Check(v.AdmitsBody(id,9000+rows,gen)&&!v.AdmitsBody(id,9000+rows,gen+1)&&
                      !v.guestDeathReported&&!v.killed,"stable life without unmatched credit");
                g.Constructed({g.armed[type],3,0,id,th::Types[type],gen,0,0,0,true});
                Check(g.Finish(g.scope,request,id,true,40,now)==more&&g.Prepare(g.scope,request,proof,now)==th::Skip,
                      "one append per signed occurrence on each seat");
                ++n[type];++rows;
                if(!more)break;
                ++copy;Check(copy<=14,"bounded repeats");
            }
        }
        Check(4+rows==(std::min)(10u*factor,24u)&&h.extras==g.extras&&
              (factor==1||lost==rows)&&(factor<=2||h.capped),"opening plus repeats and replacement headroom");
        if(factor==2)Check(n[0]==3&&n[1]==5&&n[2]==8,"ten ordinary repeats in recorded request order");
    }
    Check(!th::Budget(8,0,0,5)&&th::Budget(2,0,0,6)==1,"reserve all later originals");
    const th::Request original{th::Sources[0],1,0,0},extra{th::Sources[0],1,0,1};
    const th::Proof p{0,40,th::Witness::Live,true,false};
    const auto at=ticks[0];
    auto h=start(true,2);
    Check(h.Prepare(h.scope,original,p,at)==th::Construct&&!h.Finish(h.scope,original,0,false,40,at)&&
          !h.successes&&!h.extras,"failed stock allocation never earns extras");
    h=start(true,2);h.peerAt=0;
    Check(!h.Ready(1,at)&&h.Prepare(h.scope,extra,p,at)==th::Skip,"legacy peer cannot repeat");
    auto g=start(false,2);
    Check(g.Prepare(g.scope,extra,p,at)==th::Wait,"missing decision yields");
    g.peerAt=at+2500;
    Check(g.Prepare(g.scope,extra,p,at+2500)==th::Skip&&g.timeouts&&g.path[0]==th::Path::Stock&&
          g.Prepare(g.scope,original,p,at+2501)==th::Construct&&!g.armed[0],"lost decision preserves original without ordinal substitution");
    // A refused repeat must not consume an occurrence or exclude any original.
    auto roster=std::make_unique<Book>();boss_infected_tests::Start(*roster);
    for(unsigned j=0;j<3;++j){
        const auto source=th::Sources[j==0?0:2];
        const th::Request r{source,2,j,0};
        Check(g.Prepare(g.scope,r,p,at+2600+j)==th::Construct&&!g.armed[th::Source(source)],"ordinary after refusal");
        const auto key=roster->NaturalSpawn(source).key;
        const auto id=bi::ScriptId(source,key.occurrence);
        Check(key.occurrence==(j==2?1u:0u)&&roster->RecordSpawn(key,0,id,0,false,at+2600+j,false,0,true,17)&&
              roster->Local(id).key.id==id&&roster->PeekNaturalSpawn(source).occurrence==key.occurrence+1,
              "originals still enter the natural roster in order");
    }
    for(auto event:{E::Score,E::Credited,E::RunFailed,E::ObjectiveFailed,E::Complete,E::Abandoned,E::Hideout,E::PostFlow}){
        outcome::Journal journal;journal.Begin(41,6,bi::Theater,{at,6},true);
        Check(journal.OpenForBirths(6,bi::Theater,41),"live attempt");
        journal.Note(journal.Active(),event,{at+1,6},{11,12,6,1});
        Check(!journal.OpenForBirths(6,bi::Theater,41)&&!journal.OpenForBirths(6,bi::Theater,42),"score without credit or other closure cancels optional births");
    }
    std::cout<<"PASS r782 Theater 4+6 at 1x, 4+16 at 2x, signed retries, live witness, allocation and closure controls\n";
}
inline void Run(){
    Theater();
    PartnerRegions();
    CreditSchedules();LifeSchedules();Hunted();
    wave_gate_fixture::AssaultWithNames(true);
    tr::Journal<4> receipts;
    auto live=tr::Birth(tr::Event::Received,Room,Record(0).birth,730);
    auto closed=live;closed.terminal=true;closed.tick=760;
    receipts.Note(live,true);receipts.Note(closed,true);
    closed.event=tr::Event::Closed;receipts.Note(closed,true);receipts.Note(closed,true);
    Check(receipts.Size()==2&&receipts.Line(1).find("\"event\":\"closed\",\"tick\":760")!=std::string::npos,
          "a later terminal receipt survives live deduplication once");
    obs::Journal<2> store;
    obs::Row r{};
    Check(obs::Decode(std::array<Id,5>{obs::Occupied,44,55,66,1},r)&&r.playerSymbol==66&&r.region==55&&r.marker==44,
          "retain the player argument at the stock test");
    store.Note(r);r={};
    Check(!obs::Decode(std::array<Id,5>{obs::Available,44,55,66,0},r)&&
          !obs::Decode(std::array<Id,6>{obs::Available,44,55,66,0,2},r),"require the stock prior-match flag");
    for(Id prior:{0ULL,1ULL})for(Id answer:{0ULL,1ULL}){
        obs::Row row{};
        Check(obs::Decode(std::array<Id,6>{obs::Available,44,55,66,answer,prior},row),"decode available region");
        const auto expected=prior?"not tested":answer?"inside":"outside";
        Check(std::string_view(row.result)==expected&&row.playerSymbol==(prior?0:66)&&
              row.check==(prior?obs::RegionCheck::Skipped:obs::RegionCheck::Locator),"respect the stock short circuit");
    }
    std::cout<<"PASS available region distinguishes skipped, inside and outside\n";
    Check(obs::Decode(std::array<Id,5>{obs::RegionTest,55,0,2,1},r),"paired eligibility observation");
    std::ostringstream observation;r.Write(observation);
    Check(observation.str().find("\"localRootInRegion\":null,\"partnerRootInRegion\":true")!=std::string::npos,
          "a missing root remains distinct from outside");
    r={};
    Check(!obs::Decode(std::array<Id,2>{obs::Region,44},r)&&
          obs::Decode(std::array<Id,7>{obs::Pick,9,6,Runner,87,88,2},r),"validate picker record shape");
    store.Note(r);store.Note(r);
    Check(store.Full()&&store.Lost()==1&&store.Line(1).find("changed marker")!=std::string::npos,
          "bounded selector recorder exposes loss");
}

// Feed the emitted selector events through the production decoder and JSON writer.
inline void RegionRows(std::istream& input,std::ostream& output){
    std::array<Id,6> args{};
    unsigned count{};
    while(input>>count){
        Check(count==5||count==6,"marker event width");
        auto event=std::span(args).first(count);
        for(auto& value:event)Check(bool(input>>value),"marker event argument");
        obs::Row row{};
        Check(obs::Decode(event,row),"marker event decode");
        row.Write(output);
    }
    Check(input.eof()&&output.good(),"marker streams");
}

inline void Archived(const std::filesystem::path& dir,const std::filesystem::path& output){
    using encounter_scaling_tests::ReadWord;
    std::filesystem::create_directories(output);
    std::ifstream file(dir/"ss-wave-manager.bin",std::ios::binary);
    std::vector<std::uint8_t> data(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>{});
    const auto bytes=unsigned(ReadWord(data,8,4)),bitmap=unsigned(ReadWord(data,bytes,4));
    const auto count=unsigned(ReadWord(data,20,4)),root=unsigned(ReadWord(data,24,8));
    unsigned schema{};
    for(unsigned i=0;i<count;++i)if(ReadWord(data,root+24*i,8)==encounter_start::Sid("ss-wave-manager")&&
        ReadWord(data,root+24*i+8,8)==encounter_start::Sid("state-script"))schema=unsigned(ReadWord(data,root+24*i+16,8));
    Check(schema&&schema<bytes,"saved manager fixture");
    auto base=reinterpret_cast<Id>(data.data());
    for(unsigned off=0;off+8<=bytes;off+=8)if(off/64<bitmap&&(data[bytes+4+off/64]&(1u<<(off/8%8)))){
        auto ptr=ReadWord(data,off,8);Check(ptr<bytes,"manager fixture relocation");ptr+=base;
        std::memcpy(data.data()+off,&ptr,8);
    }
    const auto address=base+schema;
    auto dump=[&](const std::string& name,Id ptr){
        auto& fn=*reinterpret_cast<sc::Lambda*>(ptr);
        std::ofstream f(output/name,std::ios::binary);
        const unsigned n=fn.count;
        f.write(reinterpret_cast<const char*>(&n),4);
        f.write(reinterpret_cast<const char*>(fn.code),(fn.size-12)*2);
        Check(f.good(),"write observed VM fixture");
    };
    namespace st=sc::selection_trace;
    for(unsigned i=0;i<std::size(st::actions);++i){
        sc::Slot slot{};
        Check(sc::scaling_vm::LocateRule(address,st::actions[i].route,slot),"stock selector action");
        auto& fn=*reinterpret_cast<sc::Lambda*>(slot.original);
        auto& word=*reinterpret_cast<Id*>(fn.code);
        word^=1;
        Check(!st::Ensure(address,i)&&*reinterpret_cast<Id*>(slot.address)==slot.original,"preserve unknown selector");
        word^=1;
        Check(st::Ensure(address,i),"pinned selector installs");
        auto installed=*reinterpret_cast<Id*>(slot.address);
        Check(installed!=slot.original&&st::Ensure(address,i)&&*reinterpret_cast<Id*>(slot.address)==installed,
              "observer installs once");
        dump("trace-"+std::to_string(i)+".bin",installed);
    }
    st::Resolve(address);
    Check(obs::observedActions==15&&sc::EnsureRoster(address),"selectors coexist with roster");
    sc::Slot roster{};Check(sc::RosterSlot(address,roster),"roster action");
    dump("roster.bin",roster.original);
    std::cout<<"PASS pinned stock picker actions, refusal and roster coexistence\n";
}
}
