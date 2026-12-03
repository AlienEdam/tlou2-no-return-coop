#pragma once
#include "src/r28_victim_dodge.hpp"

namespace r28_victim_fixture {
namespace v=standalone::r28_victim;
namespace en=standalone::enemies;
using Id=std::uint64_t;
using Read=standalone::melee_query::Reading;
constexpr Id Windup=0x4f0fbf524eb5cc69ULL,Swing=0xdfa2ba6576015fd1ULL,Hold=0x5338de5a78a316a6ULL;
constexpr Id Open=0x031d2fe2481e67b1ULL,Context=0xefe4507d34d96128ULL,Counter=0x8d7a2565d221755cULL;
constexpr v::Owner Player{455,82,0x12000,7};
constexpr v::Source Runner{51,61},Second{52,62};
constexpr Id Body=0x20000,Spawner=89;constexpr unsigned Gen=3;
inline v::Phase Stage(v::Source source,Id move,Id episode,unsigned extra=0){
    return {Player.scope,episode,move,Spawner+extra,source.host,source.guest,Player.id,Body+extra,Player.body,
            Gen,Player.generation,0,false};
}
inline nr_enemy::Hit Hit(v::Source source,Id at,Id move=Swing,Id episode=12){
    nr_enemy::Hit hit;hit.spawner=Spawner;hit.amount=5;hit.serial=1;hit.received=at;
    hit.attack={source.host,source.guest,episode,move,7,v::Cause::Ordinary};hit.contactAt=at;return hit;
}
struct Health {
    int hp{50},writes{},reads{};bool Faulted()const{return false;}
    Id Call(const encounter_start_pin::Target& pin,Id count,const Id* args){
        if(pin.rva==en::ep::PlayerHealthEntry.rva){++reads;return static_cast<Id>(hp);}
        if(pin.rva==en::ep::ObjectLocator.rva){Check(count==1&&args&&args[0]==Runner.guest,"r28 victim uses the resolved guest NPC");return 101;}
        Check(pin.rva==en::ep::TakeDamageEntry.rva&&count==2&&args&&args[0]==101&&args[1]==5,"r28 expected stock damage source and amount");
        ++writes;hp-=static_cast<int>(args[1]);return 0;
    }
    bool Land(const v::Verdict& verdict){
        return en::SettlePlayerHit(verdict,[&]{
            return en::ConfirmPlayerDamage(*this,Runner.guest,[]{return true;},[&](Id frame){en::DamagePlayerFrom(*this,frame,5);});
        });
    }
};
inline void Attribution(){
    v::Stages stages;v::Dodges dodges;Health hp;
    const auto opening=Stage(Runner,Windup,11),strike=Stage(Runner,Swing,12);
    stages.Note(0,opening,900,false);
    dodges.Observe(Player,{Open,Player.id,0,true},1000,stages);
    stages.Note(0,strike,1020,false);
    dodges.Observe(Player,{Context,Player.id,0,true},1085,stages);
    dodges.Observe(Player,{0,0,0,true},1200,stages);
    const auto decide=[&](const nr_enemy::Hit& hit,v::Source source=Runner,bool localGrab=false){
        return v::Decide(hit,source==Runner?0u:1u,Player,source,Body+(source==Runner?0:1),Gen,localGrab,stages,dodges);
    };
    const auto during=decide(Hit(Runner,1090));
    Check(during.decision==v::Decision::Dodge&&during.dodge.timed&&during.dodge.relative==90&&hp.Land(during)&&!hp.reads&&!hp.writes,
        "a signed combo crossing a native open-to-contextual dodge skips the normal health call");
    auto delayed=Hit(Runner,1090);delayed.received=1770;delayed.age=680;
    Check(decide(delayed).decision==v::Decision::Dodge,"an aged retry still judges the original contact after dodge exit");
    Check(decide(Hit(Runner,944)).decision==v::Decision::Apply&&decide(Hit(Runner,951)).decision==v::Decision::Dodge,
        "native sampling slack stops at fifty milliseconds after the contact");
    const auto follow=decide(Hit(Runner,1201));
    Check(follow.decision==v::Decision::Apply&&hp.Land(follow)&&hp.hp==45&&hp.writes==1&&hp.reads==2,
        "a clean strike after an observed exit debits real guest health once");
    stages.Note(1,Stage(Second,Swing,14,1),1080,false);
    Check(decide(Hit(Second,1090),Second).decision==v::Decision::Apply,"another attacker remains dangerous through this runner-specific dodge");
    auto ranged=Hit(Runner,1090);ranged.ranged=true;ranged.attack.cause=v::Cause::Other;ranged.attack.episode=ranged.attack.move=0;
    auto unrelated=ranged;unrelated.ranged=false;
    Check(decide(ranged).decision==v::Decision::Other&&decide(unrelated).decision==v::Decision::Other,
        "measured projectiles and unclassified damage keep the stock damage path during a dodge");
    auto otherOwner=Player;++otherOwner.generation;
    Check(v::Decide(Hit(Runner,1090),0,otherOwner,Runner,Body,Gen,false,stages,dodges).decision==v::Decision::Apply&&
        v::Decide(Hit(Runner,1090),0,Player,Runner,Body,Gen+1,false,stages,dodges).decision==v::Decision::Apply,
        "an earlier seat generation cannot protect its replacement");
    auto counter=Player;++counter.scope;auto next=strike;next.scope=counter.scope;
    v::Stages counterStages;counterStages.Note(0,next,1900,false);
    v::Dodges counterMoves;
    counterMoves.Observe(counter,{Open,counter.id,0,true},2000,counterStages);
    counterMoves.Observe(counter,{Counter,counter.id,Runner.guest,true},2200,counterStages);
    counterMoves.Observe(counter,{Counter,counter.id,Runner.guest,true},2390,counterStages);
    const v::Threat bound{Runner,Body,Gen,Spawner,0};
    Check(counterMoves.At(counter,bound,2180,counterStages).dodged&&!counterMoves.At(counter,bound,2395,counterStages).dodged,
        "a counter transition keeps the original press and cannot extend it for the entire counter");
    counterStages.Note(0,next,2830,false);
    counterMoves.Observe(counter,{Context,counter.id,0,true},2870,counterStages);
    Check(!counterMoves.At(counter,bound,2530,counterStages).dodged&&counterMoves.At(counter,bound,2900,counterStages).dodged,
        "lost observation intervals cannot bridge two genuine native actions and invent continuous protection");
    stages.Note(0,Stage(Runner,Hold,17),2200,false);
    auto fallback=Hit(Runner,2230);fallback.attack.cause=v::Cause::Other;fallback.attack.episode=fallback.attack.move=0;
    Check(decide(fallback).decision==v::Decision::NativeGrab&&hp.Land(decide(fallback))&&hp.writes==1,
        "an unflagged contact from the signed held runner leaves P2's actual native grab in charge");
    fallback.ranged=true;
    Check(decide(fallback).decision==v::Decision::Other,"a measured bullet cannot inherit the runner's grapple");
    fallback.ranged=false;stages.Note(0,Stage(Runner,Swing,18),2250,false);fallback.contactAt=2260;
    Check(decide(fallback).decision==v::Decision::Other&&decide(fallback,Runner,true).decision==v::Decision::NativeGrab,
        "a new swing supersedes the old grab while a positively identified local held pair owns its own injury");
    auto grab=fallback;grab.grab=true;grab.attack.cause=v::Cause::Grab;
    Check(decide(grab).decision==v::Decision::NativeGrab&&hp.Land(decide(grab))&&hp.writes==1,
        "a proxy's repeated bite notice cannot force player damage after P2 escapes");
}
inline void Delivery(){
    nr_enemy::Channel host,guest;
    nr_enemy::Link h{1,2,3,4,8000,true,true,true},g=h;g.host=false;
    host.LinkState(h);guest.LinkState(g);host.SetCapabilities(nr_enemy::CapKnown);guest.SetCapabilities(nr_enemy::CapKnown);
    auto basis=Hit(Runner,8008);Id serial{};
    Check(host.QueueHit(Spawner,0,basis.amount,8008,false,&h,false,&serial,basis.attack)&&serial==1,"incoming runner contact enters the normal host outbox");
    encounter_join::Digest secret{};secret[0]=85;nr_enemy::Signer signer(secret);
    nr_enemy::Packet offered;
    host.OutgoingHits(8028,[&](nr_enemy::Packet packet){packet.serial=23;const auto bytes=signer.Sign(packet);return signer.Read(bytes,offered);});
    Check(offered.hit.attack==basis.attack&&offered.hit.age==20&&guest.Receive(offered,8030)&&!guest.Receive(offered,8031),
        "signed scoped episode, participant identities and capture time survive transport, and a retry remains retired");
    nr_enemy::Packet invalid{},bad=offered;bad.hit.attack.guestId=0;
    Check(!nr_enemy::Decode(nr_enemy::Encode(bad),invalid),"an incomplete attacker binding fails the hit codec");
    bad=offered;bad.hit.grab=true;Check(!nr_enemy::Decode(nr_enemy::Encode(bad),invalid),"contradictory ordinary and grab classes fail the codec");
    bad=offered;bad.hit.attack.episode=0;Check(!nr_enemy::Decode(nr_enemy::Encode(bad),invalid),"an orphaned attack name fails the codec");
    std::array<nr_enemy::Hit,32> inbox{};
    auto drain=[&](Id now){return guest.DrainReadyHits(inbox,4,[&](nr_enemy::Hit& hit){return v::Ready(hit,Player.scope,now,0);});};
    Check(!drain(8035)&&!drain(8059)&&drain(8060)==1&&inbox[0].contactAt==8010&&!drain(8061),
        "receiver-age estimate, bounded poll grace and serial deduplication survive the actual deferred inbox");
    nr_enemy::View view;view.key={3,4,1,Spawner,Runner.guest,0};view.peerId=Runner.host;view.paired=view.peerAlive=view.alive=true;
    Check(en::PlayerHitEligible(inbox[0],g,view,view.key,8060,1.f),"a paired current source can settle on its true local player");
    ++view.peerId;Check(!en::PlayerHitEligible(inbox[0],g,view,view.key,8060,1.f),"a recycled roster slot cannot settle the previous attacker");
}
inline void PresentationTime(){
    namespace roots=standalone::r97_roots;
    const roots::Key key{1,0x24548a,0};
    // Two 180 ms jitter samples reach the inherited stream's 150 ms buffer cap.
    Check(roots::Push(key,1,1000000,{},9000,9000000)&&roots::Push(key,2,1010000,{},9190,9190000)&&
          roots::Push(key,3,1020000,{},9200,9200000),"r28 calibrates the real per-NPC r97 presentation clock");
    auto hit=Hit(Runner,0);hit.spawner=key.spawner;hit.received=9180;hit.age=80;hit.attack.capturedUs=1015000;
    Check(v::ContactAt(hit,key.scope,9300,9300000)==9165,"the 15 ms host contact plus a 150 ms buffer presents 165 ms after the first P2 time sample");
    Check(!v::Ready(hit,key.scope,9214,9214000)&&v::Ready(hit,key.scope,9215,9215000),
        "the native poll grace starts at the calibrated visual contact, including on a delayed packet");
    hit.attack.capturedUs=700000;
    Check(v::ContactAt(hit,key.scope,9300,9300000)==9100,"a timestamp outside the actor's measured stream uses the signed packet age");
    hit.attack.capturedUs=1015000;hit.age=500;
    Check(v::ContactAt(hit,key.scope,9300,9300000)==8680,"a source clock disagreeing with the received age by more than the allowed jitter falls back");
}
inline void HostDispatch(){
    namespace grab=standalone::r28_grab;
    nr_enemy::View view;view.key={3,4,1,Spawner,Runner.host,0};view.slot=121;view.peerId=Runner.guest;
    const auto classify=[&](Id at,bool bullet,bool melee,grab::Phase phase){
        return en::HostContactAttack(view,Body,Gen,Player,at,bullet,melee,phase);
    };
    const auto unknown=classify(4000,false,false,grab::Phase::None),direct=classify(4000,false,true,grab::Phase::None);
    Check(unknown.cause==v::Cause::Other&&direct.cause==v::Cause::Ordinary&&!direct.episode&&direct.hostId==Runner.host&&
        direct.guestId==Runner.guest,"an actual stock melee dispatch remains identifiable before the first VM stage");
    const auto held=classify(4010,false,false,grab::Phase::Connected);
    Check(held.cause==v::Cause::Grab&&!held.episode,"the host can identify the actual proxy's struggle between script observations");
    auto phase=Stage(Runner,Swing,71);phase.host=true;
    v::NoteStage(view.slot,phase,4020,false);
    const auto swing=classify(4021,false,false,grab::Phase::None),overlap=classify(4021,false,false,grab::Phase::Connected);
    Check(swing.cause==v::Cause::Ordinary&&swing.episode==phase.episode&&swing.move==Swing&&overlap.cause==v::Cause::Grab&&!overlap.episode,
        "the current matching source signs the normal swing, and an actual newly connected grab supersedes its previous VM action");
    const auto ranged=classify(4021,true,true,grab::Phase::Connected);
    Check(ranged.cause==v::Cause::Other&&!ranged.episode,"measured projectiles retain priority over both a VM melee action and a current native hold");
    v::NoteStage(view.slot,phase,4040,true);
}
inline void FirstNativeSwing(){
    v::Stages stages;v::Dodges dodges;
    const v::Threat one{Runner,Body,Gen,Spawner,0},two{Second,Body+1,Gen,Spawner+1,0};
    const Read player{Context,Player.id,0,true},swing{Swing,Runner.guest,0,true};
    v::NativeThreats seen;seen.Observe(one,swing,Player.id,Player.id,true);
    unsigned probes{};
    dodges.ObserveWithNative(Player,player,5000,stages,[&]{++probes;return seen.Unique();});
    dodges.ObserveWithNative(Player,player,5050,stages,[&]{++probes;return v::Threat{};});
    dodges.Observe(Player,{0,0,0,true},5225,stages);
    auto hit=Hit(Runner,5223);
    Check(probes==1&&v::Decide(hit,0,Player,Runner,Body,Gen,false,stages,dodges).decision==v::Decision::Dodge,
        "the first contextual dodge can bind the one local native attacker before any signed stage arrives and veto its later authenticated hit");
    Check(v::Decide(hit,0,Player,Runner,Body,Gen+1,false,stages,dodges).decision==v::Decision::Apply,
        "a first-swing native witness cannot extend across a physical actor replacement");
    seen.Observe(two,{Swing,Second.guest,Player.id,true},Player.id,0,false);
    v::Dodges ambiguous;ambiguous.ObserveWithNative(Player,player,5000,stages,[&]{return seen.Unique();});
    Check(!seen.Unique()&&v::Decide(hit,0,Player,Runner,Body,Gen,false,stages,ambiguous).decision==v::Decision::Apply,
        "a signed hit cannot pick one of two nearby native attackers for a previously unbound dodge");
    v::NativeThreats otherTarget;otherTarget.Observe(one,{Swing,Runner.guest,88,true},Player.id,Player.id,true);
    otherTarget.Observe(two,{Swing,Second.guest,0,true},Player.id,0,false);
    Check(!otherTarget.Unique(),"an unrelated native defender and an unresolved AI target cannot prove a threat to this victim");
    v::Dodges late;late.ObserveWithNative(Player,player,5000,stages,[&]{return v::Threat{};});
    late.ObserveWithNative(Player,player,5180,stages,[&]{return one;});hit.contactAt=5050;
    Check(v::Decide(hit,0,Player,Runner,Body,Gen,false,stages,late).decision==v::Decision::Apply,
        "a source first seen much later cannot retroactively protect an earlier blow");
}
}
inline void TestR28VictimDamage(){
    r28_victim_fixture::Attribution();r28_victim_fixture::Delivery();r28_victim_fixture::PresentationTime();
    r28_victim_fixture::HostDispatch();r28_victim_fixture::FirstNativeSwing();
}
