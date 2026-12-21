// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "bench_backpack.hpp"
#include <chrono>
#include <fstream>
#include <sstream>

namespace backpack_orientation_tests {
using namespace backpack_drawn_tests;
using backpack_drawn_tests::Check;
namespace rec=bp::orientation;
namespace job=standalone::backpack_job;
namespace pub=backpack_publication_tests;
namespace bench=bench_backpack_tests;
using Id=std::uint64_t;
constexpr Id Exit=inv::Sid("ellie-workbench-exit-overhead-lamp-pistol--backpack");
static_assert(Exit==0xffd9689d10797767ull);
struct Commands {
    std::array<std::byte,0x60> art{},data{};
    std::array<unsigned,10> words{0x20003,3,0x60007,0,0,0,1,0,0x20004,0};
    struct List {Ptr start;unsigned capacity,end;} list{Addr(words),10,10};
    Ptr skeleton{};
    unsigned calls{};
    Commands(SkinJob& model,bool benchClip){
        skeleton=Addr(model.asset);
        const auto at=std::lower_bound(std::begin(nr_clip_packages::Clips),std::end(nr_clip_packages::Clips),Exit);
        Check(at!=std::end(nr_clip_packages::Clips)&&*at==Exit,"workbench exit in catalog");
        const unsigned source=nr_clip_packages::Namespaces[at-std::begin(nr_clip_packages::Clips)];
        Check(rec::BenchClip(Exit,source),"catalog identifies bag workbench bank");
        Put(Addr(art)+0x18,benchClip?Exit:track::Clips[0].prop);Put(Addr(art)+0x38,Addr(data));
        Put(Addr(art)+0x50,source);Put(Addr(data)+4,23u);Put(Addr(data)+0x22,std::uint16_t{31});
        Put(Addr(words)+16,Addr(art));
    }
    void Run(float frame){
        const auto result=job::Observe(Addr(*this),Addr(skeleton),Addr(list),[&]{
            ++calls;words[7]=std::bit_cast<unsigned>(frame);SetLastError(721);return Addr(words)+4;
        });
        Check(GetLastError()==721&&result==Addr(words)+4,"bag builder return and last error");
    }
};
inline bool ReadBound(Ptr body,native_join::Body& value){return bp::mem::Read(body+0x130,value);}
inline void Init(const bp::Binding& b,SkinJob& body,SkinJob& prop,Commands& cmd,float yaw){
    rec::Frame attachment{{{41,42},0x2200000001ULL,backpack_drawn_tests::Body({.2f,.1f,0})},backpack_drawn_tests::Body({1,2,3})};
    attachment.local.v[5]=std::sin(.3f);attachment.local.v[7]=std::cos(.3f);
    auto actor=backpack_drawn_tests::Body({0,0,0});actor.v[4]=.6f;actor.v[7]=.8f;
    Put(b.actor+0x130,actor);Put(b.prop+0x100,attachment);Put(b.prop+0x1b8,Addr(cmd));
    Put(body.group.Address()+0x40,pub::World(4,5,6,0));
    Put(prop.group.Address()+0x40,pub::World(4,5,6,yaw));
    pub::StockSwap swap{b,prop.draw,body.draw};swap.Show(true,0);
}
inline void Draw(unsigned seat,const bp::Binding& b,SkinJob& prop){
    track::Sample expected{};expected.enabled=true;expected.loose=true;expected.stage=track::Stage::Holding;
    const auto t=d::Watch(seat,bp::Bound(b.owner),true,track::Stage::Holding,expected,GetTickCount64(),Costume);
    Check(t.object==b.prop,"watched matching bag");
    Put(Addr(prop.ctx)+0xc8,0u);SkinJob::running=&prop;const unsigned before=prop.calls;
    const auto answer=bp::CopyDrawnSegment(prop.ctx.data(),nullptr,prop.src.data(),0,8);
    Check(GetLastError()==423&&answer==73&&prop.calls==before+1,"one stock skin and unchanged result");
}
inline std::string Pickups(bool on){
    rec::enabled=on;
    std::ostringstream data;
    for(auto sub:{native_join::TheaterTask,native_join::AquariumTask})
        for(bool guest:{false,true})for(auto mode:{bench::NormalSpeed,bench::Cancelled,bench::FlagCleared})
            bench::Pickup(guest,{native_join::HubNode,sub,0},mode,&data);
    rec::Close();
    return data.str();
}
inline void Save(const char* path,const char* suffix,const std::string& data){
    if(!path)return;
    std::ofstream f(std::string(path)+suffix,std::ios::binary);f<<data;
    Check(f.good(),"recorder fixture output");
}
inline rec::Row Last(unsigned seat){
    rec::Row row{};
    Check(rec::history[seat].Copy(job::active[seat].load(),row),"published bag row");return row;
}
inline void Run(const char* path=nullptr){
    const bool previous=bp::drawTrackPeer.exchange(true),wasEnabled=rec::enabled.load();
    const auto original=bp::stockSkinCopy;bp::stockSkinCopy=SkinJob::Stock;
    const auto before=rec::history[0].count.load();
    const auto off=Pickups(false);
    Check(before==rec::history[0].count,"off stores no rows");
    const auto on=Pickups(true);
    Check(!on.empty()&&on==off,"identical signed bytes, placement, reveal and close decisions");
    Save(path,".off",off);Save(path,".on",on);
    std::printf("Backpack decision bytes %zu, history %zu bytes, cap %u per seat\n",on.size(),sizeof(rec::history),rec::Capacity);
    ControllerImage image;TestSeats seats(image.base);
    const auto art=inv::Sid("backpack-ellie-16");
    Player player(image.base,771,art),copy(image.base,881,art);
    const auto a=player.Bind(image.base),b=copy.Bind(image.base);seats.Set(a.owner,b.owner);
    std::array<std::byte,0xb0> collection{};Put(a.actor+0x2c00,Addr(collection));image.Bind(b);
    SkinJob body(a.actor,Worn),prop(a.prop,art),peerBody(b.actor,Worn),peerProp(b.prop,art);
    Commands first(prop,true),second(peerProp,false);
    Init(a,body,prop,first,0);Init(b,peerBody,peerProp,second,3.14159265f);
    inv::Inventory v{};v.phase=inv::InventoryPhase::Holding;v.bag={art,true,false,true,{0,0,0},{0,0,0,1}};
    const auto frame=[&](unsigned seq){
        rec::Pending pending;
        const auto us=seq*16000ull;
        pending.seats[0].Stage(a.owner,a.actor,{57,seq,0,0,0,us},v);
        pending.seats[1].Stage(b.owner,b.actor,{57,seq,seq,seq+1,.375f,us},v);
        for(unsigned i=0;i<2;++i)rec::Sample(i,pending.seats[i],GetTickCount64(),ReadBound,Costume);
        first.Run(float(seq%30));second.Run(float(seq%30));
        Draw(0,a,prop);Draw(1,b,peerProp);
    };
    frame(11);frame(12);
    auto local=Last(0),peer=Last(1);
    Check(local.request.source.seq==peer.request.source.seq&&local.request.source.us==peer.request.source.us&&
          peer.request.source.upper==13&&peer.request.source.fraction==.375f&&local.player==peer.player&&local.prop==peer.prop&&
          local.playerKnown&&local.propKnown&&local.frameKnown&&local.attachment.parent.handle==0x2200000001ULL&&
          local.attachment.local.v[1]==2&&peer.loose==bp::DrawState::Visible&&peer.worn==bp::DrawState::Hidden,"paired bound rotations, local parent and masks");
    Check(local.drawn&&peer.drawn&&local.basis[0][1]>.999f&&local.basis[1][0]<-.999f&&local.basis[2][2]>.999f&&
          peer.basis[1][0]>.999f&&peer.basis[2][2]<-.999f,"independent half turn after equal bound rotations");
    Check(local.program.complete&&local.program.count==1&&local.program.clips[0].bench&&local.program.clips[0].advanced&&
          local.program.clips[0].frame==12&&peer.program.complete&&!peer.program.clips[0].bench,"actual prop program distinguishes workbench from craft");
    std::uint64_t selected{};bp::ObserveInventory(a.owner,v,&selected);
    Check(selected==local.id&&v.track.drawn,"sender identifies the completed draw it selected");
    const auto ticket=job::Begin(Addr(first));frame(13);
    first.words[7]=std::bit_cast<unsigned>(22.f);
    rec::AfterProgram(ticket,Addr(first),Addr(first.skeleton),Addr(first.list),Addr(first.words)+4);
    Check(Last(0).program.clips[0].frame==13,"old job cannot populate a newer interval");
    Put(a.prop+0x94,a.propHandle.generation+1);first.Run(19);
    Check(Last(0).program.clips[0].frame==13,"replaced prop rejected");Put(a.prop+0x94,a.propHandle.generation);
    first.words[8]=0;first.Run(19);
    Check(!Last(0).program.complete,"missing terminator remains unknown");first.words[8]=0x20004;
    rec::Axes axes{};Check(!rec::Basis({},axes),"singular basis rejected");
    // The worn model can be visible without a loose job. Its own completed
    // joint must replace the old facing, even with no command list available.
    pub::StockSwap stow{b,peerProp.draw,peerBody.draw};stow.Show(false,0);
    rec::Pending worn;
    inv::Inventory closed{};closed.phase=inv::InventoryPhase::Worn;closed.bag.art=art;
    worn.seats[1].Stage(b.owner,b.actor,{57,18,14,15,.375f,288000},closed);
    rec::Sample(1,worn.seats[1],GetTickCount64(),ReadBound,Costume);
    track::Sample wornTrack{};wornTrack.enabled=true;
    const auto watch=d::Watch(1,bp::Bound(b.owner),false,track::Stage::Worn,wornTrack,GetTickCount64(),Costume);
    Check(watch.object==b.actor,"worn body selected");
    SkinJob::running=&peerBody;
    bp::CopyDrawnSegment(peerBody.ctx.data(),nullptr,peerBody.src.data(),0,8);
    const auto stowed=Last(1);
    Check(stowed.drawn&&!stowed.drawLoose&&stowed.basis[2][2]>.999f&&!stowed.program.complete&&
        stowed.worn==bp::DrawState::Visible&&stowed.loose==bp::DrawState::Hidden,"visible worn basis without borrowed loose animation");
    stow.Show(true,0);
    std::ostringstream out;bp::WriteReceipt(out);Save(path,".json",out.str());
    Check(out.str().find("\"stockWorkbenchRunning\":true")!=std::string::npos&&
          out.str().find("\"stockWorkbenchRunning\":false")!=std::string::npos,"both stock verdicts in status");
    const auto start=rec::history[0].count.load();
    for(bool recording:{false,true}){
        rec::enabled=recording;
        const auto t=std::chrono::steady_clock::now();
        constexpr unsigned frames=4096;
        for(unsigned n=0;n<frames;++n)frame(100+n);
        const auto dt=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count();
        std::printf("Backpack two seats on=%u ns/frame %.2f\n",unsigned(recording),dt/frames);
        Check(rec::history[0].count==start+(recording?frames:0),"recorder size test");
    }
    Check(!rec::history[0].Copy(start,local)&&Last(0).request.source.seq==4195,"ring replaces oldest");
    Check(first.calls==8197&&second.calls==8195&&prop.calls==8195&&peerProp.calls==8195,"one builder and skin per job");
    const auto total=rec::history[1].count.load();
    for(unsigned i=0;i<32;++i){
        rec::Close();
        rec::Sample(1,worn.seats[1],GetTickCount64(),ReadBound,Costume);
    }
    Check(rec::history[1].count==total+16&&!job::active[1],"ordinary worn frames stop after the fixed tail");
    rec::Close();rec::enabled=wasEnabled;bp::stockSkinCopy=original;bp::drawTrackPeer=previous;
    for(unsigned seat=0;seat<2;++seat){d::watched[seat]=0;d::latest[seat].store({});}
    std::puts("PASS r730 paired backpack rotations, attachment, stock program, final basis, masks and bounded byte-identical pickups");
}
}
