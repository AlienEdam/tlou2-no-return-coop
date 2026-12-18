#pragma once
#include "backpack.hpp"
#include "../src/partner_backpack_clips.hpp"
#include "../src/lib/action-follow/appearance_assets_catalog.hpp"

namespace backpack_handoff_tests {
using r263_body_bag_tests::Check;
using r263_body_bag_tests::Player;
using r263_body_bag_tests::Put;
using r263_body_bag_tests::Raised;
using r263_body_bag_tests::Rig;
using Ptr=std::uintptr_t;
namespace h=standalone::partner_hideout;
namespace bag=standalone::partner_backpack;
using r267_backpack_tests::DrawFixture;
namespace clips=standalone::backpack_clips;
namespace state=standalone::tw_state;
namespace math=standalone::player_math;
using Phase=h::InventoryPhase;

struct BankFixture {const char* bank;std::uint32_t source;std::array<std::uint64_t,3> clips;};
constexpr BankFixture banks[]{
    {"anim-ellie-player-backpack",0xaa644c88,{h::Sid("stand^craft-intro"),h::Sid("crouch-craft-idle"),h::Sid("stand^craft-outro")}},
    {"anim-abby-player-backpack",0x4f0cc758,{h::Sid("abby-stand^craft-intro"),h::Sid("abby-crouch-craft-idle"),h::Sid("abby-stand^craft-outro")}}
};
inline void Clips(const nr::AppearanceAssetPlan& plan){
    std::array<bool,std::size(nr::AppearancePackages)> resident{};
    for(unsigned i=0;i<plan.count;++i)resident[plan.packages[i]]=true;
    unsigned wants=0;
    Check(clips::RetainBanks(nr::AppearancePackages,[&](unsigned index){resident[index]=true;++wants;return 1;})&&wants==2,
          "both stock inventory namespaces requested for the actual look");
    for(const auto& bank:banks){
        const auto entry=std::find_if(std::begin(nr::AppearancePackages),std::end(nr::AppearancePackages),
            [&](const char* name){return std::string_view(name)==bank.bank;});
        Check(entry!=std::end(nr::AppearancePackages)&&resident[entry-nr::AppearancePackages],"registered stock package");
        const bool baseline=std::find(plan.packages.begin(),plan.packages.begin()+plan.count,entry-nr::AppearancePackages)!=plan.packages.begin()+plan.count;
        if(plan.look==h::Sid("joel-player-t1-hospital"))Check(baseline==(&bank==&banks[0]),"Joel hospital's real plan omits the Abby inventory bank");
        for(const auto clip:bank.clips){
            Check(clips::InBodyBank(clip,bank.source)&&!clips::InBodyBank(clip,bank.source^1),"retail open/idle/close pair belongs to the source namespace");
            bool fallback=false;
            const auto byName=[&]{fallback=true;return Ptr{2};};
            const auto other=[&](Ptr,std::uint64_t name,unsigned src){return name==clip && src==(bank.source^1);};
            Check(clips::ResolveBody(clip,bank.source,0,byName,other)==0&&fallback,"foreign same-name pose cannot enter replay");
            fallback=false;
            Check(clips::ResolveBody(clip,bank.source,1,byName,other)==1&&!fallback,"owner's exact stock clip and phase survive");
        }
    }
}

struct Collection {
    std::array<std::byte,0xc0> storage{};std::array<std::array<std::byte,0x28>,2> rows{};
    explicit Collection(Ptr actor){
        const Ptr at=reinterpret_cast<Ptr>(storage.data());
        Put(actor+0x2c00,at);Put(at+0xa0,2u);Put(at+0xa8,reinterpret_cast<Ptr>(rows.data()));
    }
    void Link(unsigned index,bag::Handle h){Put(reinterpret_cast<Ptr>(rows[index].data())+8,h);}
};
struct Group {
    std::array<std::byte,0x220> bytes{};
    Ptr Address()const{return reinterpret_cast<Ptr>(bytes.data());}
    explicit Group(Ptr object){
        Put(object+0x1c0,Address());Put(Address()+0x28,Address());
        Put(Address()+0x40,math::IdentityMatrix);Put(Address()+0x1d0,math::IdentityMatrix);
    }
};
// The rendering callbacks resolve the two seat handles from the ordinary seat table.
struct TestSeats {
    std::array<bag::Handle,2> seats{};
    const Ptr base;
    const Ptr previous=bag::mem::game;
    const bool wasReady=bag::ready.exchange(true),wasPeer=bag::inventoryPeer.exchange(true),wasNegotiated=bag::negotiated.exchange(true);
    explicit TestSeats(Ptr mapped=0):base(mapped?mapped:reinterpret_cast<Ptr>(seats.data())-0x41227b0){bag::mem::game=base;}
    void Set(bag::Handle local,bag::Handle remote){Put(base+0x41227b0,local);Put(base+0x41227c0,remote);}
    ~TestSeats(){
        bag::ReleaseAuthority();bag::meshToRender={};bag::presented={};bag::mem::game=previous;
        bag::ready=wasReady;bag::inventoryPeer=wasPeer;bag::negotiated=wasNegotiated;
    }
};
inline bool CommitFixtureGroup(Ptr group){
    math::Matrix matrix{};
    return bag::mem::Read(group+0x1d0,matrix)&&bag::mem::Write(group+0x40,matrix);
}
// The selector's return literals in the pinned retail image. Intersect with
// the actual costume packages, including costumes with no separate child.
// This is fixture data; the plugin asks the installed game's own selector.
inline auto WornSamples(const nr::AppearanceAssetPlan& plan){
    constexpr std::uint64_t stock[]{
        0x1da7258c43279e68,0xe749f971df292fe2,0xa61ef3f796003679,0x91eb37e4608cfc8c,0xc8499f16600738ed,
        0x89b0cb829be824cb,0x089d664ff5b68e00,0x54597b53e2f22e59,0x057165c454801f42,0xf8f3522ca29b756e,
        0x1bf924907a8e8fbf,0x017c04164f5cdc11,0xf11744691683cfc8,0xc0b3729d8e71c55b,0xc614e977151ee905
    };
    std::array<std::uint64_t,2> names{};unsigned count=0;
    for(unsigned i=0;i<plan.count&&count<names.size();++i){
        const auto name=h::Sid(nr::AppearancePackages[plan.packages[i]]);
        if(std::find(std::begin(stock),std::end(stock),name)!=std::end(stock))names[count++]=name;
    }
    if(plan.look==h::Sid("joel-player-t1-hospital"))
        Check(std::find(names.begin(),names.end(),0x017c04164f5cdc11ULL)!=names.end(),"Joel hospital selects the actual stock straps child missing from the old primary-row check");
    return names;
}
inline void Handoff(const nr::AppearanceAssetPlan& plan,const BankFixture& bank){
    TestSeats image;const Ptr base=image.base;
    const bool ellie=&bank==&banks[0];
    const auto look=plan.look,propArt=ellie?h::Sid("backpack-ellie-16"):h::Sid("backpack-abby");
    Player physical(base,44,h::Sid("backpack-ellie")),copy(base,75,propArt),accessory(base,86,propArt),otherAccessory(base,91,propArt);
    const auto local=physical.Bind(base),peer=copy.Bind(base),child=accessory.Bind(base),other=otherAccessory.Bind(base);
    image.Set(local.owner,peer.owner);
    Put(peer.actor+0x180,look);Put(local.actor+0x180,h::Sid("different-viewer-look"));
    const auto names=WornSamples(plan);
    const unsigned childCount=static_cast<unsigned>(std::count_if(names.begin(),names.end(),[](auto id){return id!=0;}));
    Collection worn(peer.actor),viewer(local.actor);worn.Link(1,child.owner);worn.Link(0,child.propHandle);viewer.Link(0,other.owner);
    DrawFixture body(peer.actor,h::Sid("body")),bagDraw(peer.prop,propArt),straps(child.actor,names[0]),second(child.prop,names[1]),
                viewerBag(local.prop,local.art),viewerStrap(other.actor,h::Sid("viewer-strap"));
    bag::DrawParts bd{},pd{};
    Check(bag::Parts(peer.actor,bd)&&bag::Parts(peer.prop,pd),"prepared body and prop draws");
    const auto find=[&](Ptr actor,const bag::Children&,unsigned which,unsigned& idx,std::uint64_t& name){
        std::uint64_t currentLook{};
        if(!bag::mem::Read(actor+0x180,currentLook)||currentLook!=plan.look)return false;
        idx=1-which;name=names[which];return true;
    };
    unsigned writes=0;
    const auto set=[&](Ptr controller,bool wear){
        auto* draw=controller==straps.At()?&straps:controller==second.At()?&second:nullptr;
        if(!draw)return false;
        ++writes;for(auto& row:draw->rows)row[0x384]=wear?(row[0x384]|std::byte{1}):(row[0x384]&~std::byte{1});return true;
    };
    bag::WornParts known{};
    const auto children=[&](bool wear,bool current=true){
        return bag::PresentChildren(local,peer,bd,pd,wear,[&]{return current;},find,[&](Ptr draw,bool show){
            const unsigned which=draw==straps.At()?0:1;
            Check(known.child[which]==names[which],"save each resolved accessory before its setter");
            return set(draw,show);
        },known);
    };
    Group actor(peer.actor),ground(peer.prop),viewerActor(local.actor),viewerProp(local.prop);
    math::Matrix initial=math::IdentityMatrix;initial[0]=1.5f;initial[5]=.8f;initial[12]=.4f;initial[13]=1.3f;
    Put(ground.Address()+0x40,initial);
    native_join::Body ownerRoot{{0,0,0,1,0,0,0,1}},floor{{.6f,.04f,-.65f,1,0,0,0,1}};
    h::Bag down{propArt,true};Check(bag::Relative(ownerRoot,floor,down),"sample owner's actual floor offset");
    const auto commit=CommitFixtureGroup;
    auto opened=peer;opened.active=opened.visible=true;
    Check(bag::Transition(local,peer,down)==bag::Change::Open&&children(false)&&writes==childCount,"detach the costume's selected accessories on the observer");
    Check(children(false)&&writes==childCount&&straps.rows[0][0x384]==(names[0]?std::byte{2}:std::byte{3})&&
          second.rows[0][0x384]==(names[1]?std::byte{2}:std::byte{3})&&viewerStrap.rows[0][0x384]==std::byte{3},
          "held inventory preserves other views and local straps");
    const bag::FinalMesh offer{opened,{},down};
    const auto floorAt=[&](bag::FloorPass pass){return bag::PresentMesh(local,offer,pass,[]{return true;},commit);};
    const auto early=bag::presentationRoots.load(),late=bag::publicationRoots.load();
    Check(floorAt(bag::FloorPass::Presentation) && bag::presentationRoots.load()==early+1 && bag::publicationRoots.load()==late,
          "ordinary inventory draw places the backpack without reporting a native publication");
    // The backpack-specific worker can replace the early world, then publish
    // job[1]'s prop without passing through the general attachment callback.
    std::array<Ptr,3> job{0,peer.prop,local.prop};
    const auto address=reinterpret_cast<Ptr>(job.data());
    Put(peer.control+0x190,std::uint8_t{1});Put(peer.prop+0x611,std::uint8_t{1});
    bag::remoteBound.store({peer.owner,peer.propHandle,peer.control,GetTickCount64()+180});
    bag::meshToRender={opened,{},down,Phase::Holding,1};
    bag::wantedActor=peer.actor;bag::wantedProp=peer.prop;
    unsigned publications{};
    const auto publish=[&](Ptr record){
        native_join::Body seen{};
        Check(record==address && bag::RenderWorld(peer.prop,seen) && bag::NearFrame(seen,floor),
              "stock publication consumes the corrected floor in the same call");
        ++publications;return Ptr{123};
    };
    Put(ground.Address()+0x40,initial);
    Check(bag::PublishPropJob(address,commit,publish)==123 && bag::publicationRoots.load()==late+1 && publications==1,
          "forward the original job and return value exactly once");
    for(Ptr foreign:{local.prop,peer.actor,Ptr{0}}){
        job[1]=foreign;
        bag::PublishPropJob(address,commit,publish);
    }
    Check(bag::publicationRoots.load()==late+1 && publications==4,"physical, actor and empty jobs keep stock publication");
    native_join::Body seen{};math::Matrix corrected{};
    Check(bag::RenderWorld(peer.prop,seen)&&bag::NearFrame(seen,floor)&&bag::mem::Read(ground.Address()+0x40,corrected)&&
          std::abs(corrected[0]-1.5f)<.001f&&std::abs(corrected[5]-.8f)<.001f,"submitted private floor root and original affine scale");
    Put(ground.Address()+0x40,initial);Put(ground.Address()+0xa0,ground.Address());Put(ground.Address()+0xb8,1u);
    Put(viewerActor.Address()+0xa0,ground.Address());
    Check(!bag::SubmitFloor(local,opened,down,[]{return true;},commit),"shared world-cache mask cannot invalidate the physical actor");
    if(childCount){
        // The loose primary bit came on, but the submitted rows stayed suppressed.
        for(auto& row:bagDraw.rows)row[0x386]=std::byte{2};
        Check(!bag::VisibleOpenSwap(peer)&&known.child[0]==names[0],"failed reveal cannot forget hidden straps");
        Put(peer.control+0x190,std::uint8_t{});Put(peer.prop+0x611,std::uint8_t{});
        const auto hide=bag::stockModelHide;
        bag::stockModelHide=[](Ptr,int,bool){};
        Check(!bag::HideLooseDraw(local,peer,bd,pd,[]{return true;}),"ignored loose hide blocks the worn check");
        bag::stockModelHide=hide;
        Put(bagDraw.At()+0x48,std::uint8_t{2});
        Check(bag::HideLooseDraw(local,peer,bd,pd,[]{return true;}),"ordinary hide now confirmed");
        worn.Link(1,{});
        Check(!children(true),"a previously observed accessory cannot disappear from cleanup");
        worn.Link(1,child.owner);
    }
    Check(bag::Transition(local,opened,{propArt,false})==bag::Change::Close&&children(true)&&writes==2*childCount,"reattach the same outfit accessories");
    Check(children(true)&&writes==2*childCount&&!bag::SubmitFloor(local,peer,{propArt,false},[]{return true;},commit),"stowed bag relinquishes floor ownership");
    if(!childCount){
        Check(!known.child[0]&&!known.child[1],"never-present accessories stay optional");
        return;
    }
    // The selected handle first resolves on leave. An ignored show must survive a gap in streaming.
    bag::WornParts lateParts{};
    worn.Link(1,{});
    const auto retry=[&](bool wear,auto show){
        return bag::PresentChildren(local,peer,bd,pd,wear,[]{return true;},find,show,lateParts);
    };
    for(auto& row:second.rows)row[0x384]=std::byte{2};
    Check(retry(false,set)&&!lateParts.child[0],"an unresolved accessory is optional at open");
    worn.Link(1,child.owner);
    for(auto& row:straps.rows)row[0x384]=std::byte{2};
    unsigned attempts=0;
    Check(!retry(true,[&](Ptr draw,bool wear){
        Check(draw==straps.At()&&wear&&lateParts.child[0]==names[0],"remember the selected part before showing it");
        ++attempts;return true;
    })&&attempts==1,"an ineffective show leaves cleanup pending");
    worn.Link(1,{});
    Check(!retry(true,set),"a part seen during cleanup cannot disappear from the retry");
    worn.Link(1,child.owner);
    Check(retry(true,set)&&writes==3*childCount&&straps.rows[0][0x384]==std::byte{3},
          "the returned accessory is visible again");
    viewer.Link(1,child.owner);
    Check(!children(false)&&writes==3*childCount,"child shared with physical player is never hidden");
    viewer.Link(1,{});Put(viewerStrap.At()+8,reinterpret_cast<Ptr>(straps.rows.data()));
    Check(!children(false)&&!children(false,false)&&writes==3*childCount,"shared render rows and revoked handoff keep the local presentation");
}

inline void Kneel(bool ellie){
    const unsigned rig=ellie?2583792150u:3262582432u;
    const auto look=h::Sid(ellie?"ellie-16-patrol-no-backpack":"joel-player-t1-hospital");
    Rig owner(rig,8,10,look),shown(rig,9,20,look);
    if(!ellie){owner.names[1][0]=shown.names[1][0]=0;owner.names[6][0]=shown.names[6][0]=0;}
    const unsigned ankle=13;
    for(auto phase:{Phase::Opening,Phase::Holding,Phase::Returning}){
        const float y=phase==Phase::Opening?.24f:phase==Phase::Holding?-.41f:.06f;
        owner.rows[10+ankle][9]=y;shown.rows[20+ankle][9]=ellie?y:1.4f;
        auto theta=Raised(phase==Phase::Holding?.8f:.21f);std::copy(theta.begin(),theta.end(),owner.rows[10+11].begin()+4);
        auto body=h::Capture(owner.Actor(),true);
        Check(h::ValidLegs(body.legs),"body capture independent of unrelated costume joints");
        state::Frame frame{};frame.ownerAlive=true;frame.locator.rotation[3]=1;frame.details.inventory={phase,body};
        const auto legacy=state::Encode(frame,true,true,true),modern=state::Encode(frame,true,true,true,true);
        state::Frame old{},rx{};Check(state::Decode(legacy,old)&&state::Decode(modern,rx)&&!old.details.inventory.body.legs.present&&
            modern.size()==legacy.size()+h::LegBytes&&modern.size()+state::HeaderBytes+state::TagBytes<1200,"capability gates the eight signed leg offsets");
        Check(h::Apply(shown.Actor(),rx.details.inventory.body,[]{return true;})&&std::abs(shown.rows[20+ankle][9]-y)<.0006f&&
              std::abs(shown.rows[20+11][6]-theta[2])<.002f&&shown.rows[20+ankle][0]==1,"owner's knee rotation and ankle position follow all three phases");
        if(ellie){
            Rig control(rig,12,20,look);control.rows[20+ankle][9]=y;
            Check(h::Apply(control.Actor(),old.details.inventory.body,[]{return true;}),"legacy Ellie stock pose");
            for(unsigned i=0;i<shown.rows.size();++i)for(unsigned k=0;k<12;++k)
                Check(std::abs(control.rows[i][k]-shown.rows[i][k])<.0006f,"Ellie control preserves already correct stock pose");
        }
        auto invalid=modern;invalid.pop_back();Check(!state::Decode(invalid,rx),"truncated inventory rejected");
    }
    state::PingClock clock;auto ping=state::ClockHeader(state::Kind::Ping);clock.ObserveHeader(ping);
    Check(clock.InventoryLegsSupported(),"new peer advertises inventory leg data");
    ping.owner.place.start=0;clock.ObserveHeader(ping);Check(clock.InventorySupported()&&!clock.InventoryLegsSupported(),"old peer keeps its existing inventory format");
}
inline void Run(){
    constexpr std::array<std::string_view,12> roster{"abby","bill","dina","ellie","jesse","joel","lev","manny","marlene","mel","tommy","yara"};
    std::array<unsigned,roster.size()> covered{};unsigned youngEllie=0;
    for(const auto& plan:nr::AppearanceAssetPlans){
        const std::string_view look=nr::LookName(plan.look),family=look.substr(0,look.find('-'));
        const auto found=std::find(roster.begin(),roster.end(),family);
        Check(found!=roster.end(),"each retail appearance plan belongs to a tested character");
        ++covered[found-roster.begin()];if(look.starts_with("ellie-16-"))++youngEllie;
        Clips(plan);for(const auto& bank:banks)Handoff(plan,bank);
    }
    Check(youngEllie&&std::all_of(covered.begin(),covered.end(),[](auto n){return n!=0;}),"entire playable roster and young Ellie exercised");
    Kneel(false);Kneel(true);
    std::puts("PASS r608 failed loose reveal retains hidden worn accessories through a missing handle");
    std::puts("PASS r608 cleanup remembers late backpack accessories across an ineffective show and a missing handle");
    std::puts("PASS r301 backpack floor readback at the inventory draw and the stock prop job publication");
    std::puts("PASS r292 retail backpack open idle close, private floor and worn handoff across 206 looks, Joel kneel and Ellie control");
}
}
