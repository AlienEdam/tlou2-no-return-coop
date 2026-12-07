#pragma once
#include "../src/player_shot_surface.hpp"
#include <limits>
#include <stdexcept>

namespace shot_surface_test {
namespace s=standalone::player_shots;
namespace a=standalone::player_shot_surface;
namespace fx=a::effects;
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline s::Event Fixture(){
    a::NativeHit hit{};hit.basis={0,0,0,1};hit.travel={0,0,1,0};hit.point={10,2,5,1};
    hit.weapon=0x226cdcf298320a8cULL;hit.effectClass=1; // pistol-beretta
    a::SurfaceCall args{};args.material=0x7226f312cd1575ecULL; // wood-thick in *surfaces*
    args.point={10,2,4.98f,1};args.normal={0,0,-1,0};args.face={.3f,.7f,.8f,.7f};args.uv={.25f,.75f};
    auto e=a::Event(hit,args);e.surface.outputs=a::Decal;
    e.surface.decal={0x3fc8f10ea9848089ULL,1.f,args.point,{0,0,0,1}};return e; // bullet-decal-wood
}
inline void Run(){
    using R=s::Presentation;
    auto e=Fixture();Require(s::Valid(e)&&a::ValidFields(e),"resolved indexed wall decal with beretta and actual material SID");
    Require(a::Firearm(0x0ffbe6b3052573baULL)&&a::Firearm(0x43ad000edb8757d2ULL)&&!a::Firearm(0x253e69372b4f0763ULL)&&
            !a::Firearm(0x805befa5c99a31b1ULL)&&!a::Firearm(s::MolotovItem)&&!a::Firearm(s::FlamethrowerItem),
            "rifles and shotguns enter, arrows, crossbows, melee and flames cannot count as instant bullets");
    auto bad=e;bad.surface.outputs=0;Require(!a::ValidFields(bad),"empty material command cannot publish");
    bad=e;bad.origin=1;Require(!a::ValidFields(bad),"ray lacking an indexed mesh cannot have a native decal");
    bad=e;bad.surface.outputs=a::Sound;Require(!a::ValidFields(bad),"sound requires authored response fingerprint");
    bad=e;bad.destination[0]+=5;Require(!a::ValidFields(bad),"unrelated distant material ray");
    bad=e;bad.direction={};Require(!a::ValidFields(bad),"no synthetic surface normal");
    bad=e;bad.surface.travel[1]=std::numeric_limits<float>::infinity();Require(!a::ValidFields(bad),"finite travel required");
    bad=e;bad.surface.face[3]=1;Require(!a::ValidFields(bad),"per-face vector packing is verified");
    bad=e;bad.surface.lanes[0]=100;Require(!a::ValidFields(bad),"invalid homogeneous input");
    bad=e;bad.style=64;Require(!a::ValidFields(bad),"impossible class");
    bad=e;bad.kind=s::Kind::Trail;bad.target=1;Require(!s::Valid(bad),"surface data cannot hitchhike on another message");
    const a::NativeHandle shooter{0x10000,7};
    Require(a::Static(shooter,{},{},0,false)&&a::Static(shooter,{},shooter,0,false)&&
            !a::Static(shooter,{0,8,0},{},0,false)&&!a::Static(shooter,{},{0x100,0,0},0,false)&&
            !a::Static(shooter,{},{shooter.entry,8},0,false)&&!a::Static(shooter,shooter,{},0,false)&&
            !a::Static(shooter,{},{},2,false)&&!a::Static(shooter,{},{},0,true),"static world fallback and attached, stale, parented and suppressed controls");
    const s::BodyPair pair{{0x189000,0x112,23},{0x190000,0x35a,37}};
    auto replay=a::Rebuild(e,pair.remote);
    Require(replay.hit.shooter.entry==pair.remote.entry&&replay.hit.shooter.generation==pair.remote.generation&&
            !replay.hit.victim.entry&&!replay.hit.target.entry&&!replay.hit.parent&&replay.point[3]==1&&
            replay.hit.point[3]==1&&replay.normal[3]==0&&replay.hit.travel[3]==0&&replay.uv[0]==.25f,"local remote actor and measured world vectors reconstruct the static-only native arguments");
    unsigned submitted{};
    auto ok=[&](a::Replay& r){++submitted;return r.hit.shooter.entry==pair.remote.entry;};
    Require(a::Apply(e,pair,[](a::Id){return false;},[]{return true;},ok)==R::Pending&&!submitted,"unloaded material is retryable before any native call");
    unsigned checks{};
    Require(a::Apply(e,pair,[](a::Id){return true;},[&]{return ++checks==1;},ok)==R::Pending&&!submitted,"scene change during preflight cannot submit");
    Require(a::Apply(e,pair,[](a::Id){return true;},[]{return true;},ok)==R::Played&&submitted==1,"one successful exact passive dispatch");
    Require(a::Apply(e,pair,[](a::Id){return true;},[]{return true;},[&](a::Replay&){++submitted;return false;})==R::Dropped&&submitted==2,
            "a stock fault or partial dispatch is terminal to prevent duplicated effects");
    a::Source src{};src.at=1000;src.ctx.binding=4;src.pair=pair;src.point={10,2,5,1};src.travel={0,0,1,0};src.weapon=e.joint;src.effectClass=1;
    a::Queries queries;a::Source out{};
    Require(queries.Add(src)&&queries.Add(src),"multiple pellets at the same point retain individual submissions");
    auto other=src;other.weapon=0x0ffbe6b3052573baULL;Require(!queries.Take(other,1100,out),"wrong gun rejected");
    other=src;++other.ctx.binding;Require(!queries.Take(other,1100,out),"stale binding rejected");
    other=src;++other.pair.local.generation;Require(!queries.Take(other,1100,out),"recycled shooter rejected");
    other=src;std::swap(other.pair.local,other.pair.remote);Require(!queries.Take(other,1100,out),"reverse seat does not borrow a contact");
    other=src;other.travel={1,0,0,0};Require(!queries.Take(other,1100,out),"mismatched travel cannot cover another pellet");
    other=src;other.point[0]+=0.001f;Require(!queries.Take(other,1100,out),"generic nearby timestamp cannot match");
    other=src;++other.effectClass;Require(!queries.Take(other,1100,out),"different ammunition impact class rejected");
    Require(queries.Take(src,1100,out)&&queries.Take(src,1100,out)&&!queries.Take(src,1100,out),"exact delayed cross-thread query is one for one");
    Require(queries.Add(src)&&!queries.Take(src,1451,out),"late material callback expires");
    a::Queries full;for(unsigned i=0;i<128;++i)Require(full.Add(src),"bounded query capacity");
    Require(!full.Add(src)&&full.Take(src,1001,out),"a burst cannot evict an unconsumed pellet");
    fx::Table table;table.count=4;table.entries[0]={17,.4f,0};table.entries[1]={18,0.f,0};table.entries[2]={19,.7f,0};table.entries[3]={17,.2f,0};
    const auto hash=table.Hash(31,32,33);
    auto changed=table;changed.entries[2].chance=.8f;
    Require(hash&&hash!=changed.Hash(31,32,33)&&hash!=table.Hash(31,34,33),"fingerprint authenticates original groups, sound and probabilities");
    a::Id selected{};
    Require(table.Mark(19,selected)&&table.Mark(17,selected)&&table.Mark(17,selected)&&!table.Mark(17,selected)&&selected==13,
            "multiple optional groups and repeated authored groups recorded individually");
    Require(table.Possible(13)&&!table.Possible(2)&&!table.Possible(16),"unknown or disabled optional rows rejected");
    const auto forced=table.Selected(5);
    Require(forced.count==table.count&&forced.entries[0].chance==2&&forced.entries[1].chance==0&&forced.entries[2].chance==2&&
            forced.entries[3].chance==0&&forced.entries[2].group==19&&table.entries[2].chance==.7f,"observer uses only owner-selected authored groups and preserves the stock number of RNG draws");
    s::Event audible=e;audible.origin=1;audible.surface.decal={};audible.surface.outputs=a::Sound|a::ParticleA;
    audible.surface.selected=5;audible.surface.tableHash=hash;
    Require(a::ValidFields(audible),"no-mesh world material can produce positioned sound and dust");
    fx::Observation seen{};seen.expected=&audible.surface;seen.tableHash=hash;seen.table=&table;
    auto* before=fx::active;fx::active=&seen;
    a::ObserveSound(0x11a7566,reinterpret_cast<const void*>(1));a::ObserveSound(0x11a76de,nullptr);
    Require(!seen.outputs,"attached actor sound and failed passive spawn cannot confirm wall audio");
    a::ObserveSound(0x11a76de,reinterpret_cast<const void*>(1));fx::active=before;
    Require(seen.outputs==a::Sound&&!seen.Complete(),"exact native positional sound alone cannot confirm missing outputs");
    seen.outputs|=a::ParticleA;seen.selected=5;
    Require(seen.Complete(),"all requested passive outputs confirmed");++seen.tableHash;
    Require(!seen.Complete(),"different per-material responses cannot be reported as complete");
    s::Event stamped=e;stamped.objectId=0x893419e70ULL;stamped.surface.tableHash=hash;stamped.surface.outputs|=a::Sound;
    fx::Observation pending;pending.expected=&stamped.surface;pending.mesh=stamped.objectId;pending.originalFace=&stamped.surface.face;
    auto candidate=stamped.surface.decal;
    Require(fx::MatchDecal(pending,candidate,stamped.objectId,stamped.surface.face),"native stamp has the owner's actual group, mesh, size, frame and face");
    candidate.group=0x2bfd358418f8a88bULL; // Same material, different glancing stamp.
    Require(!fx::MatchDecal(pending,candidate,stamped.objectId,stamped.surface.face),"same wood hit cannot silently stamp its locally selected glancing decal");
    candidate=stamped.surface.decal;candidate.size=.5f;Require(!fx::MatchDecal(pending,candidate,stamped.objectId,stamped.surface.face),"native footprint mismatch held");
    candidate=stamped.surface.decal;Require(!fx::MatchDecal(pending,candidate,0,stamped.surface.face),"different native mesh rejected");
    candidate.point[2]+=.01f;Require(!fx::MatchDecal(pending,candidate,stamped.objectId,stamped.surface.face),"incorrect decal position held");
    candidate=stamped.surface.decal;candidate.rotation={0,1,0,0};Require(!fx::MatchDecal(pending,candidate,stamped.objectId,stamped.surface.face),"incorrect decal projection held");
    candidate=stamped.surface.decal;candidate.rotation={0,0,0,-1};Require(fx::MatchDecal(pending,candidate,stamped.objectId,stamped.surface.face),"equivalent quaternion sign accepted");
    auto tint=stamped.surface.face;tint[0]=.9f;Require(!fx::MatchDecal(pending,candidate,stamped.objectId,tint),"different submitted per-face value rejected");
    unsigned stamps{};const auto draw=[&]{++stamps;};
    Require(!fx::BundleAllowed(pending,hash,true),"missing expected decal holds the whole bundle");
    pending.manager=1;Require(!fx::BundleAllowed(pending,hash+1,true),"mismatched authored effect table holds early decal and other outputs");
    pending.invalid=true;Require(!fx::BundleAllowed(pending,hash,true)&&!fx::Finish(pending,draw)&&!stamps,"known decal mismatch cannot release any passive output");
    pending.invalid=false;pending.tableHash=hash;
    Require(fx::BundleAllowed(pending,hash,true)&&!fx::Finish(pending,draw)&&!stamps,"partial native result cannot stamp its pending decal");
    pending.outputs=a::Sound;Require(fx::Finish(pending,draw)&&stamps==1,"fully matched passive command commits the saved decal exactly once");
    Require(!fx::Finish(pending,draw)&&stamps==1,"duplicate finalization does not stamp twice");
    fx::Observation decalOnly;decalOnly.expected=&e.surface;
    Require(!fx::Finish(decalOnly,draw),"unverified decal-only request cannot emit");
    decalOnly.manager=1;Require(fx::Finish(decalOnly,draw)&&stamps==2,"verified decal-only command is independent of a sound or particle table");
}
} // namespace shot_surface_test
