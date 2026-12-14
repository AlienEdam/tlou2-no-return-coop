#pragma once
#include "../src/command_wire.hpp"
#include <map>

namespace r52_native {
bool Initialize();
std::uint64_t NowUs();
void Health(bool alive);
standalone::r97_commands::Actor Body(bool host,std::uint64_t scope,std::uint64_t spawner,std::uint64_t local,std::uint64_t peer,unsigned kind);
bool Draw();
void CheckClasses(standalone::r97_commands::Actor);
void Close();
}
namespace r17_peer_native {bool Publish(float,const standalone::r97_commands::Phase&,standalone::r97_commands::Record&);}
namespace r52_death_tests {
namespace cmd=standalone::r97_commands;
namespace death=standalone::enemy_death;
namespace wire=standalone::command_wire;
namespace rt=standalone::r97_roots;
using Id=std::uint64_t;
constexpr Id Host=8711,Guest=8712,Spawner=0x9102;
constexpr std::uint32_t Run=31;
struct Incident {Id id;unsigned elapsedMs;bool hostFirst,active;};
constexpr std::array<Incident,10> Jackson{{
    {31408,532,true,false},{31442,0,false,false},{31316,15,true,false},{31338,1109,true,false},{31386,0,false,false},
    {58884,641,true,false},{58900,0,false,true},{58933,453,true,false},{58917,843,true,false},{58853,16,true,true}}};
using Jobs=std::array<cmd::Actor,4>;
using Roster=death::Roster<cmd::Actor,4>;
inline void Units(){
    cmd::Actor a{{5,Spawner,0},123,78,90,6,false,false,81,{Host,Guest,Run,1,2}};
    nr_enemy::View v{};v.key={Run,1,2,Spawner,78,0};v.paired=v.alive=v.peerKilled=true;v.peerId=81;
    {
        death::Frames frames;
        const auto key=death::OnGuest(a);
        const auto moved=key.actor+16;
        const auto alive=[&](const auto& observed){
            Check(observed.actor==moved&&observed.guestId==key.guestId,"life check reads the moved guest");
            return death::Life::Alive;
        };
        frames.Bind(0,key,1,false,10);
        Check(frames.UseNative(0,moved,1,11,alive)&&!frames.UseNative(0,moved,1,11,alive,true),
              "only a verified ordinary move may carry the death check");
        frames.Bind(0,key,1,true,12);
        Check(frames.UseNative(0,moved,1,12,alive,true),"pending host death preserves stock on the moved body");
        frames.Bind(0,key,2,false,13);
        Check(frames.UseNative(0,moved,2,14,[](const auto&){return death::Life::Dead;},true)&&frames.Dead(0,2),
              "local death on the live occupant retires the original binding");
    }
    const auto exercise=[&](auto alter,Id drawing,bool owned=false,bool replacement=false){
        Roster roster;Jobs jobs{};unsigned n=1;jobs[0]=a;jobs[0].ownedHere=owned;
        auto view=v;auto lookup=[&](const auto&){return view;};auto draw=[&](const auto&,const auto&){return drawing;};
        roster.Submit(jobs,n,5,Host,Guest,Run,1,lookup,draw);
        auto room=a.room;alter(view,room);
        jobs={};n=0;if(replacement){jobs[n++]=a;++jobs[0].generation;}
        roster.Submit(jobs,n,5,room.hostBoot,room.guestBoot,room.run,room.encounter,lookup,draw);
        return n&&jobs[0].deathEpoch==441;
    };
    const auto same=[](auto&,auto&){};
    Check(exercise(same,441)&&!exercise(same,0)&&!exercise(same,441,true)&&!exercise(same,441,false,true),
          "only an existing, actually drawn ordinary enemy can carry over the host death");
    Check(!exercise([](auto& e,auto&){++e.peerId;},441)&&!exercise([](auto& e,auto&){++e.key.id;},441)&&
          !exercise([](auto& e,auto&){++e.key.occurrence;},441)&&!exercise([](auto& e,auto&){++e.key.book;},441)&&
          !exercise([](auto& e,auto&){e.peerKilled=false;},441)&&!exercise([](auto& e,auto&){e.friendly=true;},441)&&
          !exercise([](auto&,auto& r){++r.hostBoot;},441)&&!exercise([](auto&,auto& r){++r.guestBoot;},441)&&
          !exercise([](auto&,auto& r){++r.encounter;},441),"a different paired enemy, session or nonterminal sample cannot retain the old network graph");
    death::Frames frames;const auto k=death::OnGuest(a);frames.Bind(0,k,3,false,10);
    const auto alive=[](const auto&){return death::Life::Alive;};const auto missing=[](const auto&){return death::Life::Unknown;};
    Check(!frames.UseNative(0,a.actor,3,11,alive)&&frames.UseNative(0,a.actor,3,12,missing)&&
          frames.UseNative(0,a.actor+1,3,13,alive)&&frames.UseNative(0,a.actor,4,13,alive),"unavailable, mismatched and recycled bodies take the stock path");
    frames.Bind(0,k,4,false,14);Check(!frames.DrawingMayContinue(0,k,3)&&frames.DrawingMayContinue(0,k,4),"old display epoch is retired");
    std::cout<<"PASS r52 same-enemy death presentation, renderer binding and local ownership\n";
}
struct Tape {
    std::array<cmd::Record,2> clips{};
    std::map<Id,std::array<ej::EnemyPage,2>> rosters;
};
inline ej::EnemyPage Page(Id hostId,bool terminal){
    ej::EnemyPage p{};p.role=ej::Role::Host;p.sender=Host;p.receiver=Guest;p.seq=Run;p.epoch=1;p.serial=terminal?2:1;p.count=1;p.total=1;
    p.entries[0]=enemy_fixture::Entry(Spawner,0,hostId,terminal?ej::EnemyDead:ej::EnemyAlive);
    return p;
}
inline void Transfer(bool guest,unsigned port,std::span<const Incident> cases,Tape& tape){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"open death presentation test sockets");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto secret=r41_wound_tests::PairKey();ej::Signer signer(secret);
    auto sign=[&](auto msg){return ej::Hmac(secret,msg);};
    auto verify=[&](auto msg,auto digest){const auto mac=sign(msg);return std::equal(mac.begin(),mac.end(),digest.begin());};
    auto transmit=[&](auto bytes){return udp.Send(peer,bytes);};
    const std::array<std::uint8_t,1> request{1},done{2};
    const auto start=GetTickCount64();Id last{};
    while(GetTickCount64()-start<5000){
        const auto now=GetTickCount64();const nr_enemy::Link link{Host,Guest,Run,1,now,true,!guest,true};
        if(guest&&(!last||now-last>=100)){Check(udp.Send(peer,request),"request death recordings");last=now;}
        std::array<std::uint8_t,2048> packet{};sockaddr_in from{};
        for(int n=udp.Receive(from,packet);n>=0;n=udp.Receive(from,packet)){
            if(!peer.Same(from))continue;
            if(!guest&&n==1&&packet[0]==2)return;
            if(!guest&&n==1&&packet[0]==1){
                for(const auto& clip:tape.clips)Check(wire::Emit(clip,link,sign,transmit),"transmit the original ordinary animation command");
                for(const auto& c:cases)for(bool terminal:{true,false,true}){
                    const auto data=signer.SignEnemies(Page(c.id,terminal));
                    Check(udp.Send(peer,data),"send signed death and living roster pages, including repeats");
                }
            }else if(guest){
                const auto bytes=std::span(packet).first(n);
                if(wire::Read(bytes,link,now,verify,[&](const cmd::Record& r){
                    const unsigned i=r.captureUs==2000704?0:1;Check(r.captureUs==2000704+i*60000,"original source clock");
                    tape.clips[i]=r;return true;}))continue;
                ej::EnemyPage p{};
                Check(n==ej::EnemyWireBytes&&signer.Authentic(bytes)&&ej::DecodeEnemies(bytes.first(ej::EnemyPayloadBytes),p)&&
                    p.role==ej::Role::Host&&p.sender==Host&&p.receiver==Guest&&p.seq==Run&&p.epoch==1&&p.count==1&&
                    (p.serial==1||p.serial==2),"only an authenticated host roster enters this trial");
                tape.rosters[p.entries[0].id][p.serial-1]=p;
            }
        }
        if(guest&&tape.clips[0].sequence&&tape.clips[1].sequence&&std::all_of(cases.begin(),cases.end(),[&](auto c){
            const auto found=tape.rosters.find(c.id);return found!=tape.rosters.end()&&found->second[0].count&&found->second[1].count;})){
            Check(udp.Send(peer,done),"complete the host/guest transfer");return;
        }
        Sleep(1);
    }
    throw std::runtime_error("death presentation peer transfer timed out");
}
inline std::string Replay(const Incident& c,unsigned index,const Tape& tape,bool controls){
    const auto id=c.id+50000;const auto scope=Id{0x520100}+index;
    auto book=std::make_unique<ej::EnemyBook>();host_hit_fixture::Roster world;
    book->Configure(ej::Role::Join,true,ej::EnemyFollow::Off);book->HostAuthority(true);book->Link(Run,true);book->EnterStandaloneEncounter();
    world.now=GetTickCount64();const auto& pages=tape.rosters.at(c.id);
    book->Receive(pages.front(),world.now);const auto birth=book->NaturalSpawn(Spawner);
    Check(birth.hostId==c.id&&book->RecordSpawn(birth.key,birth.location,id,ej::WaveSpawnRecipe,false,world.now),"the signed living host spawn binds a unique guest body");
    book->AfterStandaloneFrame(world,ej::VmCallSite,1);
    const auto view=book->TrialView(Spawner,0);
    Check(view.alive&&view.paired&&view.peerAlive&&view.peerId==c.id,"both roster identities are alive before the recorded incident");
    auto a=r52_native::Body(false,scope,Spawner,id,c.id,0);a.room={Host,Guest,Run,1,view.key.book};
    r52_native::CheckClasses(a);
    Jobs jobs{};unsigned n=1;jobs[0]=a;Roster roster;
    const auto submit=[&]{
        roster.Submit(jobs,n,scope,Host,Guest,Run,1,[&](const auto& actor){return book->TrialView(actor.key.spawner,actor.key.occurrence);},
            [](const auto& actor,const auto&){return cmd::DeathBinding(actor,GetTickCount64());});
        cmd::SetActors(std::span(jobs).first(n),false,scope,GetTickCount64());cmd::Refresh(scope,GetTickCount64());
    };
    submit();Id original{};
    if(c.active){
        const auto arrival=r52_native::NowUs();const auto now=GetTickCount64();
        rt::Pose first{},second{};first.position[0]=2.f;second.position[0]=12.f;
        Check(rt::Push(a.key,1,tape.clips[0].captureUs,first,now-60,arrival-60000)&&rt::Push(a.key,2,tape.clips[1].captureUs,second,now,arrival),"two ordinary root samples");
        Check(cmd::Store(scope,tape.clips[0])&&cmd::Store(scope,tape.clips[1]),"consume the two signed host animation lists");
        cmd::Refresh(scope,GetTickCount64());
        Check(r52_native::Draw()&&(original=cmd::DeathBinding(a,GetTickCount64())),"a network clip must actually reach the local animation job");
    }else Check(!r52_native::Draw()&&!cmd::DeathBinding(a,GetTickCount64()),"ordinary stock frame has no network presentation to retain");
    const auto registerLocalDeath=[&]{
        world.reading={false,true};world.now+=ej::EnemyPollMs+1;
        book->AfterStandaloneFrame(world,ej::VmCallSite,1);
        Check(book->TrialView(Spawner,0).killed,"the guest roster must independently observe its own enemy dead");
    };
    if(!c.hostFirst){
        r52_native::Health(false);
        Check(!r52_native::Draw()&&!cmd::DeathBinding(a,GetTickCount64()),"guest-native death reaches the stock builder before the host order");
        registerLocalDeath();
    }
    book->Receive(pages.back(),world.now+1);book->Receive(pages.back(),world.now+2);book->Receive(pages.front(),world.now+3);
    const auto terminal=book->TrialView(Spawner,0);
    Check(terminal.alive==c.hostFirst&&terminal.killed!=c.hostFirst&&terminal.peerKilled&&!terminal.peerAlive&&terminal.peerId==c.id,"duplicate or older host pages cannot make the bound enemy alive again");
    jobs={};n=0;submit();
    const bool held=c.active&&c.hostFirst;
    Check(n==static_cast<unsigned>(held)&&(!held||jobs[0].deathEpoch==original),"only the binding visibly drawing at the host death is retained");
    bool drawn=r52_native::Draw();Check(drawn==held,"normal job follows the preexisting presentation throughout the pending death");
    if(held){
        if(controls){
            auto recycled=a;++recycled.generation;auto other=a;++other.peerId;
            Check(!cmd::DeathBinding(recycled,GetTickCount64())&&!cmd::DeathBinding(other,GetTickCount64()),"another body or host ID cannot claim the displayed graph");
        }
    }
    if(c.hostFirst){
        Sleep(c.elapsedMs);
        Check(r52_native::Draw()==held,"the same presentation remains available up to the guest's local terminal frame");
    }
    r52_native::Health(false);Check(!r52_native::Draw()&&!r52_native::Draw(),"the guest's first terminal frame and a retried frame use the stock builder");
    if(c.hostFirst)registerLocalDeath();
    auto late=tape.clips[1];++late.sequence;
    Check(!cmd::Store(scope,late)&&!cmd::DeathBinding(a,GetTickCount64()),"a late animation cannot take a dead body back");
    jobs={};n=0;submit();Check(!n,"terminal carry retires on local death");
    return "{\"hostId\":"+std::to_string(c.id)+",\"guestId\":"+std::to_string(id)+",\"referenceMs\":"+std::to_string(c.elapsedMs)+
        ",\"guestDiedBeforeHostOrder\":"+(c.hostFirst?"false":"true")+",\"activeAtOrder\":"+(drawn?"true":"false")+",\"nativeAfterDeath\":true,\"released\":true,\"noReopen\":true}";
}
inline void Endpoint(bool guest,unsigned port,std::string_view profile){
    const bool controls=profile=="controls";Check(controls||profile=="jackson","recognised enemy death profile");
    const auto cases=controls?std::span(Jackson).last(1):std::span<const Incident>(Jackson);
    const bool retail=r52_native::Initialize();Tape tape;
    if(!guest){
        auto a=r52_native::Body(true,0x520001,Spawner,cases[0].id,cases[0].id+50000,0);
        cmd::SetActors(std::span(&a,1),true,a.key.scope,GetTickCount64());cmd::Refresh(a.key.scope,GetTickCount64());
        Check(r17_peer_native::Publish(2.f,{},tape.clips[0])&&r17_peer_native::Publish(12.f,{},tape.clips[1]),"capture two local host command lists");
        tape.clips[0].captureUs=2000704;tape.clips[1].captureUs=2060704;
    }
    Transfer(guest,port,cases,tape);
    std::string rows;
    for(unsigned i=0;i<cases.size();++i){
        if(i)rows+=",";
        rows+=guest?Replay(cases[i],i,tape,controls):std::to_string(cases[i].id);
    }
    std::string result=guest?"\"rows\":["+rows+"],\"journal\":"+death::journal.Json():
        "\"ids\":["+rows+"],\"commandLists\":2,\"signedPages\":"+std::to_string(cases.size()*2);
    r52_native::Close();std::cout<<"{\"retail\":"<<(retail?"true":"false")<<","<<result<<"}\n";
}
}
