#pragma once
#include "../src/finisher_victim_hold.hpp"
#include "../src/partner_velocity.hpp"
#include "../src/prototype_decisions.hpp"

namespace terminal_replay_tests {
using namespace standalone;
namespace h=hits;
constexpr std::uint64_t head=16544083329787210959ULL,weapon=6758344061047049178ULL;
inline const std::array<float,4> point{-109.760735f,5.596128f,187.743896f,5.628921f};
inline const std::array<float,4> ray{-.342171f,.022699f,.939364f,.003635f};
enum class ShotCase { Ready, GenerationMissing, HpRace, Unconfirmed, ClaimRace };
using Predicate=h::ShotPrecondition;
using Outcome=h::ShotOutcome;

inline h::Event Run4Bullet(){
    const h::Scope scope{3662587920895660019ULL,14999159210625252403ULL,2,1};
    const h::Target target{8410816843716098218ULL,3,8419394187464436002ULL,8419394187464436002ULL};
    h::Event e{scope,4,target,840,h::Cause::Bullet};e.health={42,0};
    e.bullet={weapon,{},{ray[0],ray[1],ray[2]},h::BulletWorld{point,ray[3],1,0}};
    return e;
}
inline h::Event SignedShot(h::Blow contact){
    const h::Digest key{};const auto e=Run4Bullet();
    const auto packet=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,15);
    h::Kind kind{};h::Event read{};unsigned age{};
    if(contact.weapon){
        auto wire=h::EncodeBlow(key,packet,contact);
        Check(h::Decode(key,wire,kind,read,age),"authenticated joint-bearing terminal impact decoded");
        wire.back()^=1;h::Event invalid{};
        Check(!h::Decode(key,wire,kind,invalid,age),"tampered terminal contact excluded");
    }else Check(h::Decode(key,packet,kind,read,age),"legacy measured impact decoded");
    return read;
}
struct ShotHost {
    struct Target {
        guest_combat::Actor actor{};
        std::uintptr_t component{};
        bool same{true};
        bool Same()const{return same;}
    };
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    std::unique_ptr<guest_combat::WeaponAttack> attack=std::make_unique<guest_combat::WeaponAttack>();
    std::unique_ptr<NavigationActor> player=std::make_unique<NavigationActor>(0,71);
    std::unique_ptr<NavigationActor> npc=std::make_unique<NavigationActor>(2,147159);
    std::array<std::uint8_t,0x80> health{};
    static inline thread_local ShotHost* ordinaryHost{};
    ShotCase scenario;
    std::uint64_t now{466422265};
    nr_enemy::View row{};
    h::Observation live{h::Health::Alive,{1,147159,123,456},0,42};
    h::BulletApplication bulletApplication{};
    lethal_contacts::Slot previousSlot{};
    unsigned attempts{},dispatches{},ordinary{},responses{},deaths{},credits{},inspections{},claims{},reservations{};
    unsigned lastRefusalInspection{},ordinaryInspection{};
    float dispatchHp{},ordinaryHp{};
    Predicate refusal{};
    Outcome outcome{Outcome::NotEntered};
    h::ShotRoute selected{};
    explicit ShotHost(const h::Event& e,ShotCase test=ShotCase::Ready):scenario(test){
        host_hit_fixture::Roster scene;scene.now=now;scene.reading.health=42;
        const auto start=[&](ej::EnemyBook& roster,ej::Role role,std::uint64_t id){
            roster.Configure(role,true,ej::EnemyFollow::Off);roster.HostAuthority(true);
            roster.Link(e.scope.run,true);roster.EnterStandaloneEncounter();
            for(unsigned i=0;i<=e.target.occurrence;++i)
                roster.Spawned(e.target.spawner,99,id-e.target.occurrence+i,now-1000);
            roster.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        };
        auto guest=std::make_unique<ej::EnemyBook>();
        start(*book,ej::Role::Host,e.target.hostId);start(*guest,ej::Role::Join,e.target.guestId);
        ej::EnemyPage page{};
        Check(book->Build(now,true,e.scope.hostBoot,e.scope.guestBoot,page)&&
              guest->Build(now,true,e.scope.guestBoot,e.scope.hostBoot,page),"two live rosters publish the traced occurrence");
        book->Receive(page,now);scene.now+=ej::EnemyPollMs+1;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);
        row=book->TrialView(e.target.spawner,e.target.occurrence);
        Check(row.alive&&row.paired&&row.peerId==e.target.guestId,"recorded runner is live and paired");
        live.slot=row.slot;live.victim={row.key.book,npc->handle.generation,npc->handle.slot,reinterpret_cast<std::uintptr_t>(health.data())};
        native::Write(player->Address()+0xc0,std::uint64_t{111});native::Write(npc->Address()+0xc0,e.target.hostId);
        native::Write(npc->Address()+0x610,live.victim.component);native::Write(live.victim.component,r31_bullet_tests::Image+guest_combat::HealthVtable);
        native::Write(live.victim.component+0x40,42);
        if(scenario!=ShotCase::GenerationMissing)book->ObserveHostGeneration(row,live.victim.generation,now);
        std::lock_guard guard(lethal_contacts::lock);
        previousSlot=lethal_contacts::slots[live.slot];lethal_contacts::slots[live.slot]={};
    }
    ~ShotHost(){std::lock_guard guard(lethal_contacts::lock);lethal_contacts::slots[live.slot]=previousSlot;}
    h::Observation Inspect(const h::Event&,const h::Progress&){++inspections;return live;}
    bool Confirm(const h::Event&,const h::Observation&){
        const bool alreadyDead=book->TrialAt(live.slot).killed;
        const bool confirmed=book->ConfirmHostDeath(row.key,now);
        if(confirmed&&!alreadyDead&&book->TrialAt(live.slot).killed)++credits;
        return confirmed;
    }
    void Kill(){++deaths;++live.ownDebits;live.health=0;live.state=h::Health::Killed;}
    static std::uint8_t __fastcall Stock(void* event,void* victim){
        auto& host=*static_cast<ShotHost*>(victim);
        Check(host.attack->data.data()==event&&host.live.health>0&&!host.ordinary,"stock entry sees the original live actor");
        host.dispatchHp=host.live.health;++host.dispatches;
        if(host.scenario!=ShotCase::Unconfirmed)host.Kill();
        return 1;
    }
    static void __fastcall Debit(void* object,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c){
        auto& host=*ordinaryHost;int hp{};
        Check(object==reinterpret_cast<void*>(host.npc->Address())&&amount==42&&a==0&&b==1&&c==0&&
              native::Read(host.live.victim.component+0x40,hp)&&hp==42&&!host.ordinary,"ordinary stock debit receives the complete 42 HP loss once");
        ++host.ordinary;host.ordinaryHp=static_cast<float>(hp);
        native::Write(host.live.victim.component+0x40,hp-static_cast<int>(amount));host.Kill();
    }
    static void __fastcall Respond(void* object,void* data,void*,std::uintptr_t,std::uintptr_t){
        auto& host=*ordinaryHost;const auto ptr=reinterpret_cast<std::uintptr_t>(data);
        const auto info=guest_combat::ReadNpcBullet(ptr);native::Handle shooter{};int hp{};
        Check(object==reinterpret_cast<void*>(host.npc->Address())&&host.ordinary==1&&!host.responses&&
              native::Read(host.live.victim.component+0x40,hp)&&hp==0&&info.Valid()&&info.raw==840&&info.impact==Run4Bullet().bullet&&
              native::Read(ptr+8,shooter)&&shooter==host.player->handle,"original ordinary stock response follows debit with archived geometry and shooter");
        ++host.responses;
    }
    bool Reserve(const h::Event& e){
        if(!book->ReserveHostHitDeath(row,e.target.guestId,now,e.serial))return false;
        ++reservations;return true;
    }
    Outcome Dispatch(const h::Event& e,const h::Observation& seen,Predicate& why){
        ++attempts;
        const guest_combat::Actor victim{{seen.victim.entry,seen.victim.generation},e.target.hostId};
        Target target{victim,seen.victim.component};
        const auto current=[&]{return lethal_blow::ShotBinding(book->TrialAt(live.slot),row.key,victim,target,e,seen,
            [&]{return live.health;});};
        if(scenario==ShotCase::HpRace&&attempts==1)live.health=35;
        why=current();
        if(why!=Predicate::None)return Outcome::NotEntered;
        const lethal_contacts::Key key{e.scope,e.target,seen.victim};
        why=lethal_contacts::ClaimShot(live.slot,key,e.serial,[&]{
            ++claims;
            if(scenario==ShotCase::ClaimRace){
                Check(!lethal_contacts::Claim(live.slot,key),"the provisional shot excludes the roster dispatcher");
                target.same=false;
            }
            return current();
        },[&]{return Reserve(e);});
        if(why!=Predicate::None)return Outcome::NotEntered;
        const lethal_blow::Frame frame{};
        lethal_blow::Fill(*attack,0x10000,{10,11},e.blow,frame,frame);
        std::uint8_t result{};const bool returned=lethal_blow::Fire(Stock,*attack,reinterpret_cast<std::uintptr_t>(this),result);
        Check(returned&&result==1,"stock dispatcher returned in the fixture");
        bulletApplication.terminalReturned=returned;
        const std::optional<int> after=scenario==ShotCase::Unconfirmed?std::nullopt:std::optional<int>{int(live.health)};
        return h::FiredShot(returned,after);
    }
    bool Issue(const h::Event& e,const h::Observation& seen,unsigned,h::ShotRoute route,Predicate& why){
        selected=route;
        if(route==h::ShotRoute::Lethal){
            outcome=Dispatch(e,seen,why);
            if(outcome==Outcome::NotEntered){refusal=why;lastRefusalInspection=inspections;}
            return h::IssuedShot(outcome,bulletApplication);
        }
        ordinaryInspection=inspections;ordinaryHost=this;
        const guest_combat::ScopedDebit owner(seen.victim.component);
        using Calls=r43_bullet_tests::Fixture;
        const bool issued=guest_combat::ApplyWeaponAttack(r31_bullet_tests::Image,e,player->handle,reinterpret_cast<void*>(npc->Address()),
            {Calls::Init,Calls::Destroy,Debit,Respond},[&]{return seen.victim==live.victim;},[&]{return Reserve(e);},
            bulletApplication.nativeAttack,&bulletApplication);
        ordinaryHost=nullptr;return issued;
    }
};
inline void Shot(unsigned example,h::Blow contact){
    const auto read=SignedShot(contact);ShotHost game(read);h::HostResolver resolver;h::Progress progress{};
    Check(resolver.Step(read,progress,game)==h::Result::Applied,"one confirmed terminal settlement");
    resolver.Step(read,progress,game);
    Check(game.deaths==1&&game.credits==1&&game.dispatches+game.ordinary==1,"repeated service kept the same kill and credit");
    if(example<2){
        Check(game.dispatches==1&&!game.ordinary&&game.dispatchHp==42&&game.outcome==Outcome::Fired&&
              game.attack->Get<std::uint64_t>(0x50)==(example?55:head)&&
              game.attack->Get<std::uint8_t>(0x9b4)==(example?0:1)&&game.attack->Get<std::uint64_t>(0x20)==weapon&&
              game.attack->Get<std::array<float,4>>(0x110)==point&&game.attack->Get<std::array<float,4>>(0x120)==ray,
              "retail dispatcher receives the archived joint, cause, weapon, contact and ray before a generic debit");
        Check(!lethal_contacts::Claim(game.live.slot,{read.scope,read.target,game.live.victim}),"later roster death cannot enter the dispatcher twice");
    }else Check(!game.dispatches&&game.ordinary==1&&game.selected==(example==2?h::ShotRoute::MissingPart:h::ShotRoute::MissingContact),
                "named incomplete-contact fallbacks reach the ordinary stock route once");
}
inline void DispatchRecovery(){
    const auto shot=SignedShot({weapon,head,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete});
    using Result=h::Result;
    const auto count=[](Predicate why){return h::lethalPreconditionFallback[static_cast<unsigned>(why)].load();};
    {
        const auto before=count(Predicate::ObservedGeneration);
        h::HostResolver resolver;h::Progress p{};ShotHost host(shot,ShotCase::GenerationMissing);
        Check(resolver.Step(shot,p,host)==Result::Retry&&host.attempts==1&&!host.ordinary,"first missing generation defers");
        host.now+=45;
        Check(resolver.Step(shot,p,host)==Result::Retry&&host.attempts==2&&!host.ordinary,"second missing generation defers");
        host.now+=45;
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.attempts==3&&host.ordinary==1&&host.responses==1&&host.ordinaryHp==42&&
              host.ordinaryInspection>host.lastRefusalInspection&&!host.dispatches&&host.deaths==1&&host.credits==1,
              "third refusal gives the original 42-to-zero ordinary kill on a new observation");
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.ordinary==1&&host.reservations==1&&host.credits==1&&
              count(Predicate::ObservedGeneration)==before+1&&p.terminalRetry.reason==Predicate::ObservedGeneration&&
              lethal_contacts::Status().find("\"observed host generation changed\":"+std::to_string(before+1))!=std::string::npos,
              "one fallback and one recorded blocking predicate for the signed serial");
    }
    {
        h::HostResolver resolver;h::Progress p{};ShotHost host(shot,ShotCase::GenerationMissing);
        p.service.received=p.service.lastCheck=host.now;p.service.senderAge=2985;
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.attempts==1&&host.ordinary==1&&
              host.ordinaryInspection>host.lastRefusalInspection,"late arrival uses its last open issue interval");
    }
    {
        h::HostResolver resolver;h::Progress p{};ShotHost host(shot,ShotCase::GenerationMissing);
        Check(resolver.Step(shot,p,host)==Result::Retry,"pre-entry refusal starts the service budget");
        host.live.state=h::Health::Wait;host.now+=45;
        Check(resolver.Step(shot,p,host)==Result::Retry&&!p.terminalRetry.ordinary,"one temporarily unavailable observation");
        host.now+=45;
        Check(resolver.Step(shot,p,host)==Result::Retry&&p.terminalRetry.ordinary&&host.attempts==1&&
              !host.ordinary&&!host.deaths,"unavailable observations consume the bound without debiting");
        host.book->ObserveHostGeneration(host.row,host.live.victim.generation,host.now);host.live.state=h::Health::Alive;
        host.now+=45;
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.attempts==1&&!host.dispatches&&
              host.ordinary==1&&host.credits==1,"recovered authority permits only the selected ordinary path");
    }
    std::puts("PASS r342 persistent lethal precondition gives one ordinary kill on fresh HP before expiry");
    {
        const auto before=count(Predicate::HpChanged);
        h::HostResolver resolver;h::Progress p{};ShotHost host(shot,ShotCase::HpRace);
        Check(resolver.Step(shot,p,host)==Result::Retry&&host.refusal==Predicate::HpChanged&&
              host.live.health==35&&!host.dispatches&&!host.ordinary,"the HP change between observation and dispatch is refused");
        host.now+=45;
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.outcome==Outcome::Fired&&host.dispatchHp==35&&
              host.attempts==2&&host.dispatches==1&&!host.ordinary&&host.deaths==1&&host.credits==1&&
              count(Predicate::HpChanged)==before&&host.attack->Get<std::uint64_t>(0x50)==head,
              "the new 35-HP observation dispatches the signed joint once");
    }
    std::puts("PASS r342 changed host HP is reobserved before one signed lethal dispatch");
    {
        h::HostResolver resolver;ShotHost host(shot,ShotCase::Unconfirmed);
        auto channel=std::make_unique<h::Channel>();const h::Digest secret{};channel->Pair(secret);
        const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
        const auto start=host.now;
        const auto packet=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,shot,0);
        const auto wire=h::EncodeBlow(key,packet,shot.blow);
        channel->Link(shot.scope,true,start,true,false,true);Check(channel->Receive(wire,start),"authenticated terminal shot received");
        for(unsigned elapsed:{0u,45u,250u,2999u,3000u,5999u}){
            host.now=start+elapsed;channel->Link(shot.scope,true,host.now,true,false,true);
            channel->Drain(host.now,[&](const auto& hit,auto& p){
                const auto result=resolver.Step(hit,p,host);
                Check(result==Result::Retry&&p.issued&&p.bullet.terminalDispatched&&p.bullet.terminalReturned&&
                      !p.terminalRetry.ordinary,"the entered blow permits only readback");
                return result;
            });
        }
        host.now=start+6000;channel->Link(shot.scope,true,host.now,true,false,true);
        channel->Flush(host.now,[](h::Bytes){Check(false,"unconfirmed hit has no applied receipt");});
        Check(channel->expired==1&&!channel->applied&&host.attempts==1&&host.dispatches==1&&host.outcome==Outcome::FiredUnconfirmed&&
              !host.ordinary&&!host.deaths&&!host.credits,"unconfirmed native entry expires at the six-second receipt deadline");
        Check(channel->Receive(wire,++host.now),"retransmission after expiry");
        unsigned refused{};channel->Flush(host.now,[&](h::Bytes bytes){
            h::Kind kind{};h::Event seen{};unsigned age{};
            Check(h::Decode(key,bytes,kind,seen,age)&&kind==h::Kind::Refused&&seen==shot,"duplicate retrieves cached refusal");++refused;
        });
        Check(refused==1&&host.dispatches==1&&!host.ordinary,"expired serial never issues another native");
        h::Progress fault{};fault.issued=true;fault.victim=host.live.victim;
        fault.bullet.terminalDispatched=true;fault.bullet.terminalReturned=false;
        Check(resolver.Step(shot,fault,host)==Result::Refused&&!host.ordinary&&host.dispatches==1,"a fault after entry is refused without replay");
    }
    std::puts("PASS r342 fired but unconfirmed shot expires refused and duplicate never debits");
    {
        const auto before=count(Predicate::TargetBinding);
        h::HostResolver resolver;h::Progress p{};ShotHost host(shot,ShotCase::ClaimRace);
        lethal_contacts::Remember(shot,host.live.victim,host.book->TrialAt(host.live.slot),true);
        const auto& slot=lethal_contacts::slots[host.live.slot];
        for(unsigned pass=0;pass<2;++pass){
            Check(resolver.Step(shot,p,host)==Result::Retry&&!slot.issued&&!slot.pendingShot&&slot.serial==4&&slot.hit==shot.blow&&
                  !host.reservations&&!host.ordinary,"pre-Fire refusal restores the exact contact slot and leaves the roster available");
            host.now+=45;
        }
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.claims==3&&!slot.issued&&!slot.pendingShot&&
              !host.dispatches&&host.ordinary==1&&host.responses==1&&host.deaths==1&&host.credits==1&&host.reservations==1&&
              count(Predicate::TargetBinding)==before+1&&host.book->TrialAt(host.live.slot).killed&&
              !host.book->ReserveHostHitDeath(host.row,shot.target.guestId,host.now,shot.serial),
              "ordinary damage owns the one roster reservation and one confirmed death after rollback");
        Check(resolver.Step(shot,p,host)==Result::Applied&&host.credits==1&&host.ordinary==1&&!host.dispatches,
              "repeated service cannot double the death or the wave credit");
    }
    std::puts("PASS r342 provisional lethal claim rolls back before one ordinary death and roster credit");
}
inline void Reverse(){
    h::Blow blow{8122814453186765533ULL,head,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    guest_combat::WeaponAttack output{},golden{};
    lethal_blow::Frame to{},from{};
    for(unsigned i=0;i<to.size();++i){to[i]=static_cast<unsigned char>(i+1);from[i]=static_cast<unsigned char>(200-i);}
    // Independently construct the complete r340 stock buffer, including all untouched bytes.
    auto field=[&](size_t offset,const auto& value){std::memcpy(golden.data.data()+offset,&value,sizeof(value));};
    field(0,std::uintptr_t{0x10000+guest_combat::HitEvent});field(8,std::uintptr_t{321});field(0x10,123u);
    field(0x20,blow.weapon);field(0x40,1000000.f);field(0x44,1u);field(0x48,1u);field(0x50,head);
    field(0x110,point);field(0x120,ray);field(0x150,1000000.f);field(0x8e0,to);field(0x950,from);
    field(0x9a0,1u);field(0x9a8,blow.weapon);field(0x9b4,std::uint8_t{1});
    lethal_blow::Fill(output,0x10000,{321,123},blow,to,from);
    Check(output.data==golden.data,"host-to-guest terminal attack is byte-identical to the r340 layout");
}
inline void Victim(){
    using R=finisher_victim::Release;
    constexpr std::uint64_t entry=464510093,corpse=464510125,end=464512343,clip=15237286554238442876ULL;
    finisher_victim::Clock clock{entry,117,121,0.f,2.6f};
    unsigned frames=0,deadFrames=0;
    Check(clock.Check(end+5000,true,true,false,false)==R::Keep&&clock.At(end+5000)==1.f,"terminal frame remains under the live signed lease until END");
    for(auto now=entry;now<end;now+=16){
        Check(clock.Check(now,true,true,false,false)==R::Keep,"signed victim survives native death");
        const auto d=clock.Demand(clip,12,now);bool missing=false;
        const auto drawn=clicker_pose::DrawRole(d,51,[](auto,auto id){return clicker_pose::ResolvedClip{id==clip?0xa123ULL:0,157};},
            [](auto demand){return demand.action==117&&demand.stage==121;},
            [&](const auto& words,auto){
                Check(words[0]==0x20003&&words[2]==0x60007&&words[3]==51&&words[4]==0xa123&&words[8]==0x20004,
                      "signed victim asset is in every submitted render list");
                return std::uintptr_t{1};
            },missing);
        Check(drawn&&!missing,"full-weight signed victim program");++frames;deadFrames+=now>=corpse;
    }
    Check(frames==141&&deadFrames==139&&clock.Check(end,true,true,false,true)==R::End&&
          clock.Check(corpse,false,true,false,false)==R::Lease&&clock.Check(corpse,true,false,false,false)==R::Body&&
          clock.Check(corpse,true,true,true,false)==R::Physical&&!finisher_victim::enabled.load(),
          "END, body, lease and physical takeover release, default preserves stock");
}
inline void Velocity(){
    using namespace partner_velocity;
    auto file=std::make_unique<Extended>();auto* log=&file->velocity;Identity id{11,22,1,1,23,155461,624098776960ULL};
    Row r=Start(id,Event::WriterBefore);r.fields=partner_velocity::Velocity;r.velocity=Bits({1,2,3});
    r.site=0x1d379f4;r.callerModule=1;r.caller=0x1234;r.frame=18;r.invocation=15;
    for(unsigned i=0;i<260;++i)Put(*log,r);
    r.event=static_cast<W>(Event::WriterAfter);r.velocity=Bits({std::numeric_limits<float>::quiet_NaN(),1,1});Put(*log,r);
    const auto first=log->latched.load();Check(first==261&&log->rolled==5,"first nonfinite and rollover recorded");
    r=Start(id,Event::Probe);r.fields=Ray|partner_velocity::Velocity|Interval;r.ray=Bits({-9717402624.f,3.0541675f,3493376000.f});
    r.velocity=Bits({-804014784512.f,0,289040826368.f});r.squared=std::bit_cast<unsigned>(1.0663158963429809e20f);
    auto foreign=GetModuleHandleW(L"kernel32.dll");
    auto address=GetProcAddress(foreign,"GetTickCount64");MEMORY_BASIC_INFORMATION region{};
    Check(address&&VirtualQuery(reinterpret_cast<const void*>(address),&region,sizeof(region))!=0,"fixture caller belongs to an image");
    Caller(r,reinterpret_cast<W>(address));
    Check(r.callerModule==reinterpret_cast<W>(region.AllocationBase)&&r.callerModule+r.caller==reinterpret_cast<W>(address),
          "external caller retains its module base and relative offset");
    r.interval=std::bit_cast<unsigned>(.012086f);++r.actor.generation;Put(*log,r);--r.actor.generation;Put(*log,r);Put(*log,r);
    Check(log->latched==first&&log->consumer==262&&log->rows.next==262,"only the original generation's consumer follows the latch");
    constexpr auto name=L"NR_PARTNER_VELOCITY_FIXTURE";
    if(const DWORD needed=GetEnvironmentVariableW(name,nullptr,0)){
        std::wstring target(needed,L'\0');
        const auto count=GetEnvironmentVariableW(name,target.data(),needed);
        Check(count&&count<needed,"read the private capture fixture destination");target.resize(count);
        file->original.prefix.magic=freeze::Magic;file->original.prefix.version=freeze::Format;
        file->original.prefix.pid=100;file->original.prefix.birth=200;
        std::ofstream archive(std::filesystem::path(target),std::ios::binary);
        archive.write(reinterpret_cast<const char*>(file.get()),sizeof(*file));
        Check(static_cast<bool>(archive),"write the exact mapped capture structure for the independent decoder");
    }
    auto second=std::make_unique<Journal>();Put(*second,r);
    Check(second->consumer==1&&second->latched==1,"measured run-3 probe limit latches without a prior nonfinite input");
}
inline void Decisions(){
    namespace pd=prototype_decisions;
    pd::RunnerCounts counts;
    const pd::Runner runner{10,8410816843716098218ULL,8,101,201,16};
    auto other=runner;++other.occurrence;
    counts.Note(runner,pd::Binding::Capability);counts.Note(runner,pd::Binding::Capability);
    counts.Note(other,pd::Binding::Handle);
    const auto summary=counts.Json();
    Check(summary.find("\"missing authority capability\":2")!=std::string::npos&&
          summary.find("\"live handle changed\":1")!=std::string::npos,"two runners retain their distinct gate refusals");
    signed_stage::History history;nr_enemy::Link link{};link.hostBoot=1;link.joinBoot=2;link.run=link.encounter=1;
    r97_melee::Move move{};move.serial=4;move.episode=2;move.name=r97_melee::InfectedReactionNames.front();
    const auto initial=history.Flinches();history.Put(link,move,1,1,{},"preserved","attacker body changed");
    Check(history.Flinches()==initial,"default off produces no mode totals");
    pd::traceFlinch=true;pd::bundle=7;history.Put(link,move,1,2,{},"waited","reach");
    history.Put(link,move,1,3,{},"preserved","attacker body changed");history.Put(link,move,1,4,{},"preserved","attacker body changed");
    pd::bundle=0;++move.serial;history.Put(link,move,1,5,{},"started","confirmed by native readback");
    const auto modes=history.Flinches();pd::traceFlinch=false;
    Check(modes.find("\"local\",\"decisions\":{\"started\":1}")!=std::string::npos&&
          modes.find("\"puppet\",\"decisions\":{\"attacker body changed\":1}")!=std::string::npos,
          "one final flinch decision recorded per wire with its actual bundle");
    std::puts("PASS r342 per-runner setter predicates and final flinch reasons retain independent mode totals");
}
inline void Run(){
    h::Blow contact{weapon,head,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    Shot(0,contact);contact.cause=h::BlowCause::Gun;contact.joint=55;Shot(1,contact);
    contact.detail=h::BlowDetail::MissingPart;contact.joint=0;contact.point={};contact.ray={};Shot(2,contact);Shot(3,{});
    DispatchRecovery();Decisions();Reverse();std::puts("PASS r342 authenticated run-4 terminal headshot body shot incomplete contact and reverse attack bytes");
    Victim();std::puts("PASS r342 signed run-2 victim program survives the corpse until player END and yields on lease loss");
    Velocity();std::puts("PASS r342 crash ring retains preceding partner stores and same-generation consumed probe");
}
}
