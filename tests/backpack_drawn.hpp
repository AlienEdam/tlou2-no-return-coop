// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_publication.hpp"
#include "../src/partner_backpack_service.hpp"

namespace backpack_drawn_tests {
namespace bp=standalone::partner_backpack;
namespace track=standalone::backpack_track;
namespace inv=standalone::partner_hideout;
namespace d=bp::drawing;
namespace state=standalone::tw_state;
using r263_body_bag_tests::Check;
using r263_body_bag_tests::Player;
using r263_body_bag_tests::Put;
using backpack_handoff_tests::Group;
using backpack_handoff_tests::TestSeats;
using backpack_publication_tests::ControllerImage;
using backpack_publication_tests::World;
using r267_backpack_tests::DrawFixture;
using track::Point;
using track::Stage;
using Row=bp::measure::Rows;
using Ptr=bp::Ptr;
template<class T> Ptr Addr(T& v){return reinterpret_cast<Ptr>(&v);}
constexpr std::uint64_t Worn=inv::Sid("fixture worn bag");
inline std::uint64_t Costume(Ptr){return Worn;}

// The job double owns a bind transform, animated model joint and destination.
// Its scalar reference evaluates the joint directly in world space. The plugin
// can see only a weighted mesh's packed output and the retail inverse bind.
struct SkinJob {
    std::array<std::byte,0x110> ctx{},src{},asset{},hier{};
    std::array<std::byte,0x190> skeleton{};
    std::array<Ptr,4> entries{};
    std::array<Row,3> palette{};
    std::array<std::array<std::uint64_t,2>,3> names{{{inv::Sid("root"),0},{inv::Sid("spinec"),0},{inv::Sid("lid_a"),0}}};
    Group group;DrawFixture draw;
    std::array<float,36> locals{};std::array<float,48> models{};
    static constexpr Row inverse{0,1,0,-.30f,-1,0,0,.10f,0,0,1,.20f};
    explicit SkinJob(Ptr obj,std::uint64_t part):group(obj),draw(obj,part){
        const auto g=group.Address();
        Put(g+0x28,Addr(asset));Put(g+0xd8,Addr(hier));Put(g+0xe0,Addr(locals));Put(g+0xf0,Addr(models));
        Put(Addr(asset)+0x34,31u);Put(Addr(asset)+0x44,3u);Put(Addr(asset)+0x50,Addr(hier));Put(Addr(asset)+0x68,Addr(names));
        Put(Addr(hier)+4,23u);Put(Addr(hier)+0x10,std::uint16_t{3});Put(Addr(hier)+0x16,std::uint8_t{1});
        Put(Addr(hier)+0x2c,0x60u);Put(Addr(hier)+0x70,std::uint16_t{3});
        entries={Addr(locals),Addr(models),Addr(palette),0};Put(Addr(ctx)+0x10,Addr(asset));Put(Addr(ctx)+0x40,Addr(entries));
        Put(Addr(src)+0x28,Addr(skeleton));Put(Addr(src)+0x38,Addr(hier)+0x60);Put(Addr(skeleton)+0x28,0x80u);
        Put(Addr(skeleton)+0x80+48,inverse);
    }
    Point model{};unsigned calls{};
    static inline SkinJob* running{};
    static std::uint64_t __fastcall Stock(void* ctx,void*,void*,unsigned,unsigned){
        auto& j=*running;
        // Animated model is a translation and a quarter turn about Z. This
        // multiply is the stock-side simulator. It has no dependency on the plugin.
        Row pose{0,-1,0,j.model[0],1,0,0,j.model[1],0,0,1,j.model[2]};
        for(unsigned r=0;r<3;++r)for(unsigned c=0;c<4;++c){
            float out=c==3?pose[4*r+3]:0;
            for(unsigned k=0;k<3;++k)out+=pose[4*r+k]*inverse[4*k+c];
            j.palette[1][4*r+c]=out;
        }
        Put(reinterpret_cast<Ptr>(ctx)+0xc8,1u);++j.calls;SetLastError(423);return 73;
    }
};
struct Key {Stage stage;bool loose;float phase;Point root,model,golden;};
// Object locators (BPTR_H) and independent world spinec recordings (BPT_H)
// from Twelve Weeks bp_track.h, standing rows 1:16, 2:40 and 3:30 at 25 ms.
// Model values are coarse, separately specified animation-fixture inputs.
constexpr Key keys[]{
    {Stage::Opening,false,.02f,{},{.00f,1.29f,-.08f},{0,1.29f,-.08f}},
    {Stage::Opening,true,.255f,{.29946f,.0016532f,.22588f},{-.04f,.92f,-.02f},{.25925f,.91955f,.20995f}},
    {Stage::Holding,true,.135f,{-.024374f,.0015974f,.44422f},{.01f,.22f,-.15f},{-.016407f,.22244f,.2936f}},
    {Stage::Returning,true,.417f,{.41651f,.057896f,.20348f},{0,.65f,-.04f},{.41958f,.70751f,.15944f}},
    {Stage::Worn,false,0,{},{0,1.27f,-.08f},{0,1.27f,-.08f}}
};
inline native_join::Body Body(Point p){return {{p[0],p[1],p[2],1,0,0,0,1}};}
inline Point Reference(Point origin,const Key& k,bool facing){
    // Independent forward evaluation of actor * locator * model joint (bind
    // cancels in a skinned joint origin). The two actor headings are +/-90.
    Point p{};for(unsigned i=0;i<3;++i)p[i]=k.root[i]+k.model[i];
    return {origin[0]+(facing?p[2]:-p[2]),origin[1]+p[1],origin[2]+(facing?-p[0]:p[0])};
}
inline track::Sample Signed(track::Sample s,const inv::Bag& prop,bool guest,bool supported=true){
    state::Frame f{};f.ownerAlive=true;f.locator.rotation[3]=1;
    f.details.inventory.phase=prop.off?inv::InventoryPhase::Holding:inv::InventoryPhase::Worn;
    f.details.inventory.bag=prop;f.details.inventory.track=s;
    auto bytes=state::Encode(f,true,true,true,true,supported);join_flow::Bytes32 key{};key[6]=71;
    state::Header header{state::Kind::State,f.owner,3,41},opened{};state::Span payload{};state::Frame remote{};
    const auto packet=state::Wrap(header,guest,key,bytes);
    Check(state::Open(packet,!guest,key,opened,payload)&&state::Decode(payload,remote),"signed bag draw packet accepted");
    return remote.details.inventory.track;
}
// A horizontal collision plane is independent of the palette or locator math.
struct FloorPlane {
    using Position=standalone::encounter_spawn::Point;
    using Ticket=standalone::enemy_ping_hud::CastTicket;
    Position top{},bottom{};float floorY{};std::uint64_t ignored{},hit{};unsigned casts{};
    bool CastGround(Position from,Position to,std::uint64_t ignore,Ticket&){
        top=from;bottom=to;ignored=ignore;++casts;return from.y>floorY&&to.y<floorY;
    }
    auto GroundHit(const Ticket&,float& fraction,std::uint64_t& entity){
        fraction=(top.y-floorY)/(top.y-bottom.y);entity=hit;
        return standalone::enemy_ping_hud::PhysicsPhase::Previous;
    }
};
inline void CheckFloor(unsigned seat,float floorY,std::uint64_t id){
    FloorPlane ground{};ground.floorY=floorY;
    const auto sample=d::latest[seat].load();const auto now=sample.tick;
    Put(sample.target.binding.actor+0xc0,id);d::floors[seat].store({});
    bp::MeasureGround(seat,now,ground);bp::MeasureGround(seat,now+1,ground);
    const auto floor=d::floors[seat].load();
    Check(ground.casts==1&&ground.ignored==id&&ground.top.x==sample.sample.world[0]&&ground.bottom.z==sample.sample.world[2]&&
        floor.object==sample.target.object&&std::abs(floor.position[1]-floorY)<.0001f,"ground service casts through the drawn joint and resolves the independent collision plane");
    d::floors[seat].store({});ground.hit=id;
    bp::MeasureGround(seat,now+60,ground);bp::MeasureGround(seat,now+61,ground);
    Check(ground.casts==2&&!d::floors[seat].load().tick,"a hit on the player cannot become the floor");
}
inline void Replay(bool guest){
    ControllerImage image;TestSeats seats(image.base);
    const auto old=bp::drawTrackPeer.exchange(true);
    const auto stock=bp::stockSkinCopy;bp::stockSkinCopy=SkinJob::Stock;
    const std::uint64_t art=guest?17827133528458102741ULL:16040498924694527984ULL;
    Player physical(image.base,guest?70:20,art),partner(image.base,guest?81:31,art);
    const auto local=physical.Bind(image.base),copy=partner.Bind(image.base);seats.Set(local.owner,copy.owner);
    SkinJob ownBody(local.actor,Worn),ownProp(local.prop,art),otherBody(copy.actor,Worn),otherProp(copy.prop,art);
    const Point origin{7.f,3.5f,-2.f};image.Bind(copy);const float yaw=guest?1.57079632679f:-1.57079632679f;
    const auto clear=[&]{for(unsigned i=0;i<2;++i){d::watched[i]=0;d::latest[i].store({});}};
    clear();
    auto capture=[&](unsigned seat,const Key& k,track::Sample expected,bool floated){
        const auto& binding=seat?copy:local;auto& body=seat?otherBody:ownBody;
        auto& job=k.loose?(seat?otherProp:ownProp):body;
        Put(binding.control+0x190,static_cast<std::uint8_t>(k.loose));Put(binding.prop+0x611,static_cast<std::uint8_t>(k.loose));
        Put(body.group.Address()+0x40,World(origin[0],origin[1],origin[2],yaw));
        Point shift=Reference(origin,{k.stage,k.loose,k.phase,k.root,{},{}},guest);
        Put(job.group.Address()+0x40,World(shift[0],shift[1],shift[2],yaw));job.model=k.model;
        if(floated)job.model[1]+=1.10f;
        else if(seat)job.model[0]+=.003f;
        const auto now=GetTickCount64();
        d::Target t{};
        if(seat&&k.loose){
            inv::Inventory incoming{};incoming.phase=k.stage==Stage::Returning?inv::InventoryPhase::Returning:inv::InventoryPhase::Holding;
            incoming.bag={art,true,false,true,k.root,{0,0,0,1}};incoming.track=expected;
            constexpr std::uint64_t lease=847;
            bp::clipProof.store({copy.owner,copy.propHandle,lease,now+180,expected.clip,bp::openingEpoch.load()});
            bp::DrawInventory(local.owner,copy.owner,lease,incoming,{},[]{return true;});
            t=d::targets[1].load();
        }else t=d::Watch(seat,bp::Bound(binding.owner),k.loose,k.stage,expected,now,Costume);
        Check(t.joint==1&&t.object==(k.loose?binding.prop:binding.actor),"selected visible articulated spinec");
        auto truth=Reference(origin,k,guest);
        if(seat&&!floated)truth[2]+=guest?-.003f:.003f;
        d::floors[seat].store({binding.actor,t.object,binding.owner.generation,now,{truth[0],origin[1]-.02f,truth[2]}});
        Put(Addr(job.ctx)+0xc8,0u);job.palette[1].fill(99);SkinJob::running=&job;
        const auto calls=job.calls;
        const auto reads=bp::measure::paletteReads[seat].load();
        const auto result=bp::CopyDrawnSegment(job.ctx.data(),nullptr,job.src.data(),0,8);
        Check(result==73&&GetLastError()==423&&job.calls==calls+1&&bp::measure::paletteReads[seat]==reads+1,
              "registered callback observes one completed stock palette and preserves its return");
        auto got=d::latest[seat].load().sample;
        Check(got.drawn&&got.floor&&got.loose==k.loose,"visible palette and independent floor sample");
        if(!floated){
            Check(bp::measure::Distance(got.world,truth)<.0001f&&bp::measure::Distance(got.relative,k.golden)<.05f,
                "final skin agrees with independent reference and recorded joint");
            Check(std::abs(got.height-(truth[1]-origin[1]+.02f))<.0001f,"floor height is distinct from the player origin");
        }
        return got;
    };
    for(const auto& k:keys){
        track::Sample authored{};authored.enabled=true;authored.stage=k.stage;authored.loose=k.loose;
        authored.clip=k.stage==Stage::Worn?0:static_cast<std::uint8_t>((guest?0:track::BankSize)+static_cast<unsigned>(k.stage));
        authored.phase=k.phase;authored.seconds=authored.clip?2.f:0.f;
        inv::Bag bag{art,k.loose,false,k.loose,k.root,{0,0,0,1}};
        auto owner=capture(0,k,authored,false);
        if(k.loose){
            inv::Inventory sampled{};sampled.phase=k.stage==Stage::Returning?inv::InventoryPhase::Returning:inv::InventoryPhase::Holding;
            sampled.bag=bag;
            d::craft.store({local.actor,local.owner.generation,GetTickCount64(),authored.clip,authored.phase,authored.seconds});
            bp::ObserveInventory(local.owner,sampled);
            Check(sampled.track.drawn&&sampled.track.stage==k.stage&&!sampled.mesh.count,"normal owner inventory takes its prior final draw and craft phase");
            owner=sampled.track;
        }
        const auto expected=Signed(owner,bag,guest);
        Check(expected.drawn&&!Signed(owner,bag,guest,false).enabled,"older clock offer omits extension");
        const auto observed=capture(1,k,expected,false);
        const auto delta=bp::measure::Distance(observed.relative,expected.relative);
        Check(std::abs(delta-.003f)<.0001f&&delta<.05f,"two independent drawn joints within five centimetres");
        std::printf("Backpack skin %s stage=%u loose=%u ownerHeight=%.5f observerHeight=%.5f relativeError=%.6f recordedError=%.6f m\n",
            guest?"guest-owner":"host-owner",static_cast<unsigned>(k.stage),k.loose,owner.height,observed.height,delta,bp::measure::Distance(observed.relative,k.golden));
        if(k.stage==Stage::Holding){
            if(!guest){CheckFloor(0,origin[1]-.02f,7101);CheckFloor(1,origin[1]-.02f,7102);}
            // Leave both world roots bit-identical and move only the skin drawn by stock.
            auto floating=capture(1,k,expected,true);
            std::ostringstream pair;
            pair<<"{\"signedOwner\":";bp::measure::SampleJson(pair,expected);
            pair<<",\"observer\":";bp::measure::SampleJson(pair,observed);
            pair<<",\"floatedObserver\":";bp::measure::SampleJson(pair,floating);pair<<'}';
            std::printf("Backpack holding samples %s %s\n",guest?"guest":"host",pair.str().c_str());
            Check(bp::measure::Distance(floating.relative,expected.relative)>1.09f,"matching publication with a floating skin must fail");
            std::printf("Backpack float control %s matchedRoots=1 measuredError=%.5f m\n",guest?"guest-owner":"host-owner",bp::measure::Distance(floating.relative,expected.relative));
            d::watched[1]=0;std::uint64_t result{};
            Check(!bp::ObserveBagPalette(SkinJob::Stock,otherProp.ctx.data(),nullptr,otherProp.src.data(),0,8,result),"retired draw cannot become a measured match");
            native_join::Body applied{};bool written=false,staged=false;
            bp::TrackedRoot receipt{};
            Check(bp::PlaceLocator(copy.actor,copy.prop,bag,[&](Ptr o,auto& out){out=o==copy.actor?Body(origin):applied;return true;},
                [&](const auto& to){applied=to;written=true;return true;},[&](const auto& to,auto&){staged=to.v==applied.v;return true;},receipt,[]{return true;})&&written&&staged&&
                std::abs(applied.v[1]-origin[1]-k.root[1])<.00001f,"object setter receives the owner's independent bound root track");
            bp::PropLayer layer{};bp::PlayRequest request{copy,expected,1900,54};unsigned plays{};std::uint64_t clip{};float phase{};
            float blend{};auto play=[&](auto id,float t,float b){++plays;clip=id;phase=t;blend=b;return true;};Point lid{};
            auto read=[&](auto& sample){sample.position=lid;return true;};
            Check(!bp::DriveClip(layer,request,1000,play,read)&&phase==.5f&&!bp::DriveClip(layer,request,1030,play,read)&&plays==1&&
                !bp::DriveClip(layer,request,1068,play,read)&&plays==2,
                "unmoving hidden prop cannot take the worn mesh");
            lid[0]=.013f;
            Check(bp::DriveClip(layer,request,1140,play,read)&&clip==track::Clips[expected.clip-1].prop&&std::abs(phase-expected.phase)<.0001f&&plays==3,
                "proved prop plays the matching body clip twin at the signed owner phase");
            Check(bp::DriveClip(layer,request,1150,play,read)&&plays==3,"held clip continues without a restart");
            request.sample.clip=track::ClipId(track::Sid("abby-lg-crouch-craft-outro"));
            Check(request.sample.clip&&track::IntroSlot(request.sample.clip-1)==3&&bp::DriveClip(layer,request,1170,play,read)&&
                clip==track::Sid("abby-crouch-craft-outro--backpack")&&blend==.20f,"crouched large-weapon outro uses its own stance twin and stock transition blend");
        }
    }
    std::ostringstream status;bp::measure::Write(status);
    Check(status.str().find("\"p90\":")!=std::string::npos&&status.str().find("\"ownerObserverDrawnDistanceM\"")!=std::string::npos,"status retains both outcomes");
    std::printf("Backpack draw distributions %s %s\n",guest?"guest-owner":"host-owner",status.str().c_str());
    clear();bp::drawTrackPeer=old;bp::stockSkinCopy=stock;
}
inline void Run(){
    state::PingClock clock;auto offer=state::ClockHeader(state::Kind::Ping);
    const auto oldCollision=state::frames.collisionPeer.load(),oldShape=state::frames.collisionShapePeer.load();
    clock.ObserveHeader(offer);
    Check(clock.BagTrackSupported()&&clock.InventoryLegsSupported(),"r313 clock advertises drawn backpack and leg tracks");
    offer.sourceUs=0;clock.ObserveHeader(offer);
    Check(!clock.BagTrackSupported()&&clock.InventoryLegsSupported(),"r312 clock retains legs and legacy bag rows");
    state::frames.collisionPeer=oldCollision;state::frames.collisionShapePeer=oldShape;
    Replay(false);Replay(true);
    std::puts("PASS r313 backpack follows the stock prop clip and both seats measure its final skin independently of the locator");
}
}
