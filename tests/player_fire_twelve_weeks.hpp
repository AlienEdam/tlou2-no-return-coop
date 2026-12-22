#pragma once
#include "../src/player_fire_twelve_weeks.hpp"
#include <stdexcept>

namespace player_fire_twelve_weeks_tests {
namespace fire=standalone::player_fire_twelve_weeks;
namespace shot=standalone::player_shots;
namespace id=standalone::r15_audio::identity;
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
inline unsigned stockRounds{};
inline void __fastcall Spend(Ptr){++stockRounds;}
struct BodyStorage {
    alignas(16) std::array<std::uint8_t,0x140> data{};
    alignas(16) std::array<Ptr,2> entry{};
    id::Body who{};
    explicit BodyStorage(Id sid,unsigned gen){
        auto p=reinterpret_cast<Ptr>(data.data());entry[1]=p;
        who={reinterpret_cast<Ptr>(entry.data()),sid,gen};
        native_join::native::Write(p+0x80,who.entry);native_join::native::Write(p+0x94,gen);native_join::native::Write(p+0xc0,sid);
    }
};
struct RunScope {fire::Scope scope{};Ptr otherGun{},otherBody{};bool stopped{},unrelatedPassed{},authored{};};
inline void __fastcall Probe(void* argument){
    auto& test=*static_cast<RunScope*>(argument);auto& scope=test.scope;const auto& g=scope.holder;
    test.stopped=fire::Emitting(g.gun,g.actor,g.gun+0xdb0,101);
    test.unrelatedPassed=!fire::Emitting(g.gun,test.otherBody,g.gun+0xdb0,101);
    fire::DebitHook(g.gun);fire::DebitHook(test.otherGun);
    native_join::Body pose{{1,2,3,1,0,0,0,1}};
    test.authored=fire::AuthoredMuzzle(g.gun,g.actor,pose)&&pose.v[0]==scope.event.start[0];
    fire::ObservedMuzzle(test.otherGun,g.actor);
    fire::ObservedMuzzle(g.gun,g.actor);
    fire::ObservedSound(test.otherBody,standalone::r20_melee_audio::SoundState::Ready,0,0);
    fire::ObservedSound(g.actor,standalone::r20_melee_audio::SoundState::Failed,0,0);
    fire::ObservedSound(g.actor,standalone::r20_melee_audio::SoundState::Pending,0x12340,7);
}
inline void CheckWeaponAudio(){
    namespace gun=standalone::player_shot_sound;
    namespace audio=standalone::gunfire_audio;
    for(const auto& route:nr_feedback::WeaponBankRoutes){
        const auto source=route.source,legacy=nr_feedback::ThirdPersonShot(source),selected=gun::ReplicaCue(source);
        const auto contains=[&](Id cue){
            return std::find(route.spatial.begin(),route.spatial.end(),cue)!=route.spatial.end();
        };
        if(gun::WorldOnly(source)){
            if(route.spatial[0]||legacy==source||!nr_feedback::DefinedWeaponSound(source)||
               nr_feedback::DefinedWeaponSound(legacy)||selected!=source||!gun::ListenerCue(selected)||
               gun::For(source).cue[0]!=source||!gun::SameCue(source,legacy))
                throw std::runtime_error("undefined alias selected over a positioned player cue");
            continue;
        }
        if(gun::ListenerCue(selected))throw std::runtime_error("replica constructor returned a listener cue");
        if(route.spatial[0]&&!contains(selected))throw std::runtime_error("constructor selected an unauthored spatial cue");
        if(contains(source)&&selected!=source)throw std::runtime_error("existing spatial source remapped");
        if(!contains(source)&&(contains(legacy)||!route.spatial[0])&&selected!=legacy)
            throw std::runtime_error("compatible legacy cue lost");
    }
    if(gun::ReplicaCue(0x12345)!=0x12345)throw std::runtime_error("unknown cue passthrough");
    alignas(16) std::array<std::uint8_t,0x78> settings{};
    std::array<std::array<Id,2>,2> ammoCues{{{0,0x111},{0x42,0x222}}};
    struct Table {int count;int pad;Ptr entries;} table{2,0,reinterpret_cast<Ptr>(ammoCues.data())};
    const auto base=reinterpret_cast<Ptr>(settings.data());
    native_join::native::Write(base+0x58,reinterpret_cast<Ptr>(&table));
    native_join::native::Write(base+0x68,Id{0x333});
    if(fire::PlayerCueFromSettings(base,0x42,1)!=0x222||fire::PlayerCueFromSettings(base,0x51,1)!=0x111||
       fire::PlayerCueFromSettings(base,0x42,3)!=0x333||fire::PlayerCueFromSettings(base,0x42,2)!=0||
       fire::PlayerCueFromSettings(0,0x42,1)!=0)throw std::runtime_error("per-gun player cue settings");
    table.count=129;
    if(fire::PlayerCueFromSettings(base,0x42,1)!=0)throw std::runtime_error("invalid weapon ammo table accepted");
    if(gun::ReplicaCue(0x9ce8a54c948b7081ULL)!=0x87805aaa90c4fcdfULL||
       gun::ReplicaCue(0x4ca7be7d9180eec0ULL)!=0x87805aaa90c4fcdfULL)
        throw std::runtime_error("ordinary and burst VEPR use the authored rifle bank");
    if(gun::ReplicaCue(0xf5363301a2ac71a0ULL)!=0x077e5be855a581d0ULL)
        throw std::runtime_error("r435 Beretta observer cue changed");
    for(const auto cue:{0x0eb01351acc125e3ULL,0x5558c6b83b1f0042ULL}){
        if(!gun::WorldOnly(cue))throw std::runtime_error("missing saved world-only route");
        fire::Scope s;s.wire=true;s.worldSource=cue;s.event.origin=1;s.event.start={1,2,3};
        auto& g=s.holder;g.pair={{11,12,13},{21,22,23}};g.who=g.pair.remote;g.actor=4;g.gun=5;
        for(unsigned mask=0;mask<64;++mask){
            s.wire=!(mask&1);s.event.origin=(mask&2)?0:1;g.who=(mask&4)?g.pair.local:g.pair.remote;
            s.deferredCue=0;
            if(fire::DeferWorld(s,(mask&8)?6:5,(mask&16)?3:4,(mask&32)?cue+1:cue)!=(mask==0)||
               s.deferredCue!=(mask?0:cue))throw std::runtime_error("signed world cue requires the exact discharge");
        }
        s.wire=true;s.event.origin=1;g.who=g.pair.remote;s.event.start[0]=std::numeric_limits<float>::quiet_NaN();
        if(fire::DeferWorld(s,5,4,cue))throw std::runtime_error("invalid signed muzzle");
    }
    if(gun::WorldOnly(0x92888f87d1a6720bULL)||gun::WorldOnly(17)||gun::WorldOnly(0x9ce8a54c948b7081ULL))
        throw std::runtime_error("unrelated weapon rerouted");
    std::puts("PASS r749 defined player cues at signed world muzzles retain listener suppression and reject 126 mismatches");
    audio::Journal evidence;
    const audio::Key key{0xabc,0x123,0x456,audio::Route::ReplicaConstructor,audio::Bank::Selected,3,0x789};
    evidence.Note(key,audio::Result::Selected);
    evidence.Note({0xabc,0x123,0x456,audio::Route::RelayWorld},audio::Result::Pending,8);
    evidence.Note({0xabc,0x123,0x456,audio::Route::RelayWorld},audio::Result::Ready);
    evidence.Note({0xdef,0x123,0,audio::Route::ReplicaConstructor,audio::Bank::Missing},audio::Result::Failed);
    evidence.Note({0,0,0,audio::Route::Fire,audio::Bank::Unknown,2,0,0xbeef},audio::Result::Expired);
    evidence.Note({0xbeef,0,0,audio::Route::Fire,audio::Bank::Unknown,2,0,0xbeef},audio::Result::Ready);
    const auto fields=evidence.Fields();
    const auto unknown=fields.find(R"("weaponId":"0")");
    const auto bound=fields.find(R"("weaponId":"beef")");
    const auto hasSigned=[&](size_t start){
        return start!=fields.npos&&fields.substr(start,fields.find('}',start)-start).find(R"("signedWeaponId":"beef")")!=fields.npos;
    };
    if(!hasSigned(unknown)||!hasSigned(bound))throw std::runtime_error("signed and observed Fire weapon identities");
    for(const char* part:{R"("weaponId":"abc")",R"("originalCueId":"789")",R"("bankResolved":true)",
                          R"("bankResolved":null)",R"("bankResolved":false)",R"("weaponId":"def")",
                          R"("maxEmitterDistanceM":8)",R"("processReady":1,"processPending":1)"})
        if(fields.find(part)==std::string::npos)throw std::runtime_error("incomplete weapon audio status");
}
inline void Run(){
    auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    BodyStorage local{0x4580fab03b7eb9c0ULL,41},partner{0x212e1df85a0298ffULL,63};
    alignas(16) std::array<std::uint8_t,0x1100> gunData{};
    const auto gun=reinterpret_cast<Ptr>(gunData.data()),localActor=local.entry[1],peerActor=partner.entry[1];
    fire::Gun g;g.pair={local.who,partner.who};g.who=partner.who;g.gun=gun;g.actor=peerActor;
    g.weapon=0x70ba08b56a9b22ddULL;g.ammo=0x123456;g.style=3;
    auto& ctx=g.context;ctx.link={41,94,3,9,100,true,true,true};ctx.binding=1;
    ctx.localLook=1;ctx.remoteLook=2;ctx.rules=42;
    const auto put=[&](std::size_t off,const auto& value){return native_join::native::Write(gun+off,value);};
    const shot::Vec aim{15,2,-6},velocity{12,4,-5},muzzle{5,1,-5};
    const std::array<float,4> q{0,0,0,1},world{5,1,-5,1},latch{8,2,-3,0};
    put(0xdb0,aim);put(0xdb0+0x10,std::uint8_t{1});put(0xf10,q);put(0xf20,world);
    put(0xf30,std::uint8_t{1});put(0xf40,velocity);
    put(0xdb0+0x40,native_join::native::Handle{partner.who.entry,partner.who.generation,0});
    auto captured=fire::Source(g,gun+0xdb0);
    const native_join::Body worldMuzzle{{5,1,-5,1,0,0,0,1}};
    check(fire::CopyWorld(captured,worldMuzzle),"world muzzle joint frame");
    check(shot::Valid(captured)&&captured.origin==15&&captured.joint==g.ammo&&captured.style==3&&captured.cue==g.weapon&&
          captured.start==muzzle&&captured.destination==aim&&captured.direction==velocity&&captured.rotation==q,"full source Fire on the actual gun");
    for(bool host:{true,false}){
        g.context.link.host=host;
        auto other=captured;other.cue++;
        check(!fire::Compatible(captured,g.weapon+1,g.ammo,3)&&!fire::Compatible(captured,g.weapon,g.ammo+1,3)&&
              !fire::Compatible(captured,g.weapon,g.ammo,1)&&fire::Compatible(captured,g.weapon,g.ammo,3),"role-independent gear and silencer gate");
        fire::Credits ledger;
        ledger.Add(g,captured,100,true,true);ledger.Add(g,captured,105,true,false);
        check(!ledger.Take(g,other,110,true)&&!ledger.Take(g,captured,110,false),"disjoint native and network credits");
        auto changed=g;changed.context.binding++;
        check(!ledger.Take(changed,captured,110,true),"same gun across binding generations");
        auto a=ledger.Take(g,captured,110,true),b=ledger.Take(g,captured,110,true);
        check(a&&*a&&b&&!*b&&!ledger.Take(g,captured,110,true),"repeated physical shots each get exactly one credit");
        ledger.Add(g,captured,100,false,true);check(!ledger.Take(g,captured,281,false),"native late credit expiry");
        other=captured;other.destination[0]+=10;check(!fire::SameShot(captured,other),"different aim cannot consume another shot");
        fire::ActiveFires running;
        const auto first=running.Begin(g,captured,true);
        check(first&&!running.Begin(g,captured,true)&&!running.Begin(g,captured,false)&&running.Release(first),
              "a concurrent replica shot consumes one in-progress wire presentation without blocking an engine fiber");
        const auto next=running.Begin(g,captured,false);
        check(next&&!running.Begin(g,captured,true)&&!running.Release(next),"a receiver retries after a stock call on another fiber");
    }
    auto badAim=aim;badAim[1]=std::numeric_limits<float>::quiet_NaN();
    put(0xdb0,badAim);put(0xf30,std::uint8_t{0});put(0xf10,std::array<float,4>{9,0,0,0});
    auto none=fire::Source(g,gun+0xdb0);
    check(!fire::CopyWorld(none,native_join::Body{{1,2,3,1,9,0,0,0}})&&!none.origin&&none.direction==shot::Vec{}&&
          none.destination==shot::Vec{}&&shot::Valid(none),"invalid world pose omitted; relative quaternion never used as a point");
    put(0xf10,q);put(0xf40,latch);
    fire::LaunchLatch previous;
    check(fire::SetLaunch(gun,captured,previous)&&previous.armed==0&&previous.velocity==latch,"charge latch snapshots only the paired gun");
    bool armed{};shot::Vec actual{};native_join::native::Read(gun+0xf30,armed);native_join::native::Read(gun+0xf40,actual);
    check(armed&&actual==velocity,"charged aim from the owner");
    const auto savedDebit=fire::stockDebit;fire::stockDebit=&Spend;
    check(fire::scopes.Prepare(),"test fiber scope");
    for(bool host:{true,false}){
        g.context.link.host=host;
        RunScope peer;peer.scope.holder=g;peer.scope.event=captured;peer.scope.wire=true;peer.otherGun=gun+32;peer.otherBody=localActor;
        const auto before=stockRounds;
        fire::scopes.Within(&peer.scope,Probe,&peer);
        check(peer.stopped&&peer.unrelatedPassed&&stockRounds==before+1&&peer.scope.debits==1&&peer.scope.stopped==1,
              "only the replica physics issuer and its own clip debit are blocked");
        check(peer.authored&&peer.scope.muzzle==1&&!peer.scope.sound&&peer.scope.pendingGeneration==7&&
              peer.scope.event.start==muzzle,"stock muzzle and verified pending audio are separate evidence");
        auto mine=peer;mine.scope.holder.who=local.who;mine.scope.holder.actor=localActor;mine.otherBody=peerActor;
        put(0xdb0+0x40,native_join::native::Handle{local.who.entry,local.who.generation,0});
        fire::scopes.Within(&mine.scope,Probe,&mine);
        check(!mine.stopped&&!mine.authored&&stockRounds==before+3,"the owner keeps its stock projectile and round on both roles");
        put(0xdb0+0x40,native_join::native::Handle{partner.who.entry,partner.who.generation,0});
    }
    fire::scopes.Close();fire::stockDebit=savedDebit;
    BodyStorage process{12,71};alignas(16) std::array<std::uint8_t,0x680> more{};
    const auto obj=reinterpret_cast<Ptr>(more.data());
    process.entry[1]=obj;
    native_join::native::Write(obj+0x80,process.who.entry);native_join::native::Write(obj+0x94,process.who.generation);
    shot::SoundAttempt attempt;attempt.bank=1;attempt.entry=process.who.entry;attempt.generation=process.who.generation;
    native_join::native::Write(obj+0x668,std::int64_t{1});check(fire::PendingSound(attempt)==shot::Presentation::Pending,"bank still pending");
    native_join::native::Write(obj+0x668,std::int64_t{99});check(fire::PendingSound(attempt)==shot::Presentation::Played,"same sound actually ready");
    ++attempt.generation;check(fire::PendingSound(attempt)==shot::Presentation::Dropped,"recycled sound handle is not success");
}
}

