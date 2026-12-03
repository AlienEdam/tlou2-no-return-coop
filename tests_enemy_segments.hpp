#pragma once
#include "src/enemy_segments.hpp"
#include "src/world-sync/native-enemy-candidate-v15/wire.hpp"

namespace enemy_segment_fixture {
namespace seg=standalone::enemy_segments;
namespace a=standalone::enemy_animation;
namespace p=nr_enemy::pose;
using Tick=std::uint64_t;
inline seg::Geometry Geometry(){
    seg::Geometry g;g.look=120;g.skeleton=8;g.topology=5;g.core=69;g.count=181;
    g.spans={{{0,181,69},{181,172,124},{353,50,50},{403,97,95},{500,304,131},{804,24,0},{828,31,0}}};return g;
}
template<class Buffer> std::uintptr_t At(Buffer& b){return reinterpret_cast<std::uintptr_t>(b.data());}
template<class Buffer,class T> void Put(Buffer& b,unsigned offset,T value){std::memcpy(reinterpret_cast<std::uint8_t*>(b.data())+offset,&value,sizeof(value));}
struct Native {
    alignas(16) std::array<std::uint8_t,0x4800> actor{};
    alignas(16) std::array<std::uint8_t,0x180> instance{};
    alignas(16) std::array<std::uint8_t,0x90> resource{};
    alignas(16) std::array<std::uint8_t,0x1300> hierarchy{};
    alignas(16) std::array<std::uint64_t,362> names{};
    alignas(16) std::array<p::LocalJoint,seg::MaxCore> core{},scratchCore{};
    alignas(16) std::array<seg::Row,seg::MaxRows+2> model{},scratch{};
    std::array<std::uintptr_t,2> handle{},behaviors{},index{},entries{};
    std::array<std::uint8_t,0x90> behavior{};std::array<std::uint8_t,0x40> perception{};
    alignas(16) std::array<std::uint8_t,0xd0> ctx{};
    alignas(16) std::array<std::uint8_t,0x80> source{},header{};
    a::Map m{};
    void Setup(bool host){
        const auto g=Geometry();
        m={At(actor),host?18ULL:111ULL,g.look,seg::RunnerSpawner,178,host?19u:25u,2,host?111ULL:18ULL};
        handle[1]=m.actor;index[0]=At(behavior);behaviors[1]=At(index);behavior[0x84]=5;perception[0x38]=1;actor[0x4560]=4;
        Put(actor,0,a::game+0x2b9e658);Put(actor,0x80,At(handle));Put(actor,0x94,m.generation);Put(actor,0xc0,m.id);
        Put(actor,0x180,m.look);Put(actor,0x1c0,At(instance));Put(actor,0x3008,At(behaviors));Put(actor,0x3038,At(perception));
        Put(actor,0x31a0,At(instance));Put(instance,0x28,At(resource));Put(instance,0xe0,At(core));Put(instance,0xf0,At(model));
        Put(resource,0x34,g.skeleton);Put(resource,0x48,unsigned(g.count));Put(resource,0x50,At(hierarchy));Put(resource,0x68,At(names));
        Put(hierarchy,0x16,std::uint8_t{7});Put(hierarchy,0x2c,0x80u);Put(hierarchy,0x3c,0x180u);Put(hierarchy,0x194,0x80u);
        for(unsigned i=0;i<seg::Parts;++i){const auto k=0x80u+i*32u;Put(hierarchy,k,g.spans[i][0]);Put(hierarchy,k+0x10,g.spans[i][1]);Put(hierarchy,k+0x12,g.spans[i][2]);}
        for(unsigned i=0;i<g.count;++i){names[2*i]=26+i;Put(hierarchy,0x204u+16u*i,static_cast<int>(i)-1);}
        entries={At(core),At(model)};Put(ctx,0x10,At(resource));Put(ctx,0x40,At(entries));Put(source,0x38,At(header));
        Put(source,0x50,At(scratchCore));Put(source,0x58,At(scratch));Put(header,0x10,static_cast<std::uint16_t>(seg::MaxRows));
    }
    void MakeRows(float x){
        for(unsigned i=0;i<scratch.size();++i){
            // Native three transposed affine rows followed by four independent scale lanes.
            scratch[i]={1,0,0,x+.13f*i,0,1,0,.12f*i,0,0,1,.17f*i,1,1,1,.5f};
        }
        for(unsigned i=0;i<scratchCore.size();++i)scratchCore[i].position[0]=x+.19f*i;
    }
    void Job(unsigned part){seg::Hook(ctx.data(),nullptr,source.data(),part,8);}
    void Own(bool host){
        std::array<a::Map,a::Slots> maps{};maps[host?0:1]=m;a::MapActors(maps,host?1u:2u,host);a::activeScope=m.scope;a::active=true;
    }
};
inline unsigned calls{};inline bool disturb{};
inline std::uint64_t __fastcall Stock(void*,void*,void* source,unsigned,unsigned){
    ++calls;if(disturb){std::uintptr_t out{};nr_enemy::Read(reinterpret_cast<std::uintptr_t>(source)+0x58,out);
        reinterpret_cast<seg::Row*>(out)[1][0]=12;}
    SetLastError(155);return 23;
}
inline p::NativePose* __fastcall Root(void*,p::NativePose* out){*out={};return out;}
inline void NativeAndWire(){
    auto& hs=seg::slots[0];auto& gs=seg::slots[1];
    static Native h,q;h.Setup(true);q.Setup(false);h.Own(true);
    const auto oldRoot=a::readNativeRoot;const auto oldCopy=seg::original;a::readNativeRoot=&Root;seg::original=&Stock;
    seg::Binding hb,gb;Check(seg::Bind(h.m,hb),"retail-shaped runner host binds its complete native geometry and live handle");
    q.Own(false);Check(seg::Bind(q.m,gb)&&hb.g==gb.g,"same look and full seven-segment rig on independent processes");
    auto foreign=q.m;++foreign.spawner;Check(!seg::Bind(foreign,gb),"other spawners retain stock even with identical scratch");
    Check(seg::Bind(q.m,gb),"exact geometry rebound after declined lookalike");
    const auto base=GetTickCount64()-180;
    seg::Worker(0);hs.Reset(hb,true,18);gs.Reset(gb,false,77);
    nr_enemy::Link guest{25,32,7,9,base,true,false,true};auto host=guest;host.host=true;
    encounter_join::Digest secret{};secret[0]=148;nr_enemy::Signer signer(secret);
    const auto sign=[&](auto input){return signer.Mac(input);};
    const auto verify=[&](auto input,auto expected){const auto mac=sign(input);return std::equal(mac.begin(),mac.end(),expected.begin());};
    std::vector<std::vector<std::uint8_t>> wire;
    const auto send=[&](auto bytes){wire.emplace_back(bytes.begin(),bytes.end());return true;};
    seg::Send(guest,q.m.scope,base,sign,send);Check(wire.size()==1,"guest offers geometry only for its currently paired physical actor");
    const auto offer=wire.front();seg::Packet header;Check(seg::ReadPacket(offer,header)&&header.kind==1&&header.ticket==77,"signed receiver nonce and geometry advertisement");
    h.Own(true);std::vector<std::uint8_t> wrong=offer;wrong[seg::Header]^=16;
    seg::Receive(wrong,host,h.m.scope,base,verify);Check(!seg::ActivePair(hs,base),"bad MAC cannot activate host capture");
    auto other=hb.g;++other.look;p::Out geom;seg::PutGeometry(geom,other);wrong=seg::PacketBytes(header,geom.bytes,sign);
    seg::Receive(wrong,host,h.m.scope,base,verify);Check(!seg::ActivePair(hs,base),"signed wrong look cannot stream raw desired rows");
    seg::Receive(offer,host,h.m.scope,base,verify);Check(seg::ActivePair(hs,base)&&hs.peerTicket==gs.ticket,"matching exact rig is accepted");
    seg::Job j;Check(seg::Plan(hb,At(h.ctx),At(h.source),4,8,j)&&j.first==500&&j.length==304,"face job points to its own 304-row draw output");
    Put(h.ctx,0xc8,16u);Check(!seg::Plan(hb,At(h.ctx),At(h.source),4,8,j),"already copied native face cannot be written");Put(h.ctx,0xc8,0u);
    Put(h.header,0x10,std::uint16_t{502});Check(!seg::Plan(hb,At(h.ctx),At(h.source),4,8,j),"short native output excludes whole face");
    Put(h.header,0x10,static_cast<std::uint16_t>(seg::MaxRows));Check(!seg::Plan(hb,At(h.ctx),At(h.source),5,8,j),"unanimated tail is untouched");
    const auto entries=h.entries;h.entries={1,2};Check(!seg::Plan(hb,At(h.ctx),At(h.source),0,8,j),"unrelated skeleton sharing the same topology has no buffer ownership");
    h.entries={At(h.core),At(q.model)};Check(!seg::Plan(hb,At(h.ctx),At(h.source),0,8,j),"conflicting actor-model hint rejects a matching core hint");h.entries=entries;
    // The native copy writes P1's scratch. Complete one real captured cycle before a packet exists.
    h.MakeRows(0);for(unsigned i=0;i<5;++i)h.Job(i);h.Job(0);
    Check(hs.ready.mask==31&&hs.ready.serial&&hs.ready.rows[500]==h.scratch[501],"native host frame contains the independently rendered face and arm segments");
    static seg::Frame first;first=hs.ready;
    for(unsigned pass=0;pass<2;++pass){
        const Tick publish=base+10+pass*65;h.Own(true);hs.ready=first;
        hs.ready.sampled=50000+pass*65000;hs.ready.serial=100+pass;hs.ready.rows[500][3]+=float(pass)*4;hs.published=publish;
        wire.clear();for(unsigned i=0;i<15&&seg::sentFrame[0]!=hs.ready.serial;++i)seg::Send(host,h.m.scope,publish,sign,send);
        for(unsigned i=1;i<18&&!seg::tx.payload.empty();++i)seg::Send(host,h.m.scope,publish+i*4,sign,send);
        Check(wire.size()>1&&seg::tx.payload.empty(),"native capture traverses complete bounded signed fragment transport");
        q.Own(false);
        // Reordering and duplicates coexist with scope, IDs and per-guest generation nonce.
        auto late=guest;++late.joinBoot;
        auto corrupt=wire.back();corrupt.back()^=1;seg::Receive(corrupt,guest,q.m.scope,publish,verify);
        for(const auto& packet:wire)seg::Receive(packet,late,q.m.scope,publish,verify);
        const auto prior=seg::received.load();
        for(auto it=wire.rbegin();it!=wire.rend();++it)seg::Receive(*it,guest,q.m.scope,publish+2,verify);
        for(const auto& pkt:wire)seg::Receive(pkt,guest,q.m.scope,publish+3,verify);
        Check(seg::received.load()==prior+1&&gs.incoming[gs.latest].f.rows[500]==hs.ready.rows[500],"out-of-order parts complete once with the host's exact face output");
    }
    // At 100ms after the last receive, presentation reaches the second captured frame.
    q.MakeRows(-300);const auto tail=q.scratch[805],prefix=q.scratch[0];auto nativeFace=q.scratch[501];
    const auto before=seg::verifiedBase.load();q.Job(4);Check(q.scratch[501]==nativeFace,"extension without matched base cycle remains stock");
    q.Job(0);q.Job(4);Check(q.scratch[501]==hs.ready.rows[500]&&q.scratchCore[18].position==hs.ready.locals[18].position&&
        q.scratch[805]==tail&&q.scratch[0]==prefix&&seg::verifiedBase.load()==before+1&&seg::Presenting(q.m,GetTickCount64())&&GetLastError()==155,
        "same-rig post-native base readback and face rows match host while shoulders, scales and untouched tail retain their own spans");
    q.actor[0x4560]=0;q.MakeRows(-45);const auto untouched=q.scratch[1];q.Job(0);
    Check(q.scratch[1]==untouched&&!seg::Presenting(q.m,GetTickCount64()),"released guest control cannot keep segment presentation");q.actor[0x4560]=4;
    disturb=true;q.Job(0);disturb=false;Check(!seg::Presenting(q.m,GetTickCount64()),"stock job mutation invalidates successful final-presentation receipt");
    Put(q.actor,0x94,q.m.generation+1);q.MakeRows(-57);const auto recycled=q.scratch[1];q.Job(0);
    Check(q.scratch[1]==recycled&&!seg::Live(gb),"reused actor generation fails open to native output");Put(q.actor,0x94,q.m.generation);
    gs.Reset(gb,false,78);const auto delivered=seg::received.load();for(const auto& packet:wire)seg::Receive(packet,guest,q.m.scope,base+130,verify);
    Check(seg::received.load()==delivered,"an old authenticated assembly cannot cross the guest's replacement binding ticket");
    a::active=false;a::MapActors({},0,false);a::activeScope=0;hs.Reset({},false,0);gs.Reset({},false,0);seg::Worker(0);seg::original=oldCopy;a::readNativeRoot=oldRoot;
}
inline void Bounds(){
    auto g=Geometry();Check(seg::Valid(g)&&seg::SupportedSpawner(seg::RunnerSpawner)&&seg::SupportedSpawner(seg::StalkerSpawner),"only measured spawn recipes and segment dimensions qualify");
    auto wrong=g;--wrong.spans[3][0];Check(!seg::Valid(wrong),"overlapping native segment geometry is refused");
    static seg::Prepared left,right;static seg::Frame source,dest;
    source.mask=31;source.sampled=100;for(auto& row:source.rows)row={1,0,0,0,0,1,0,0,0,0,1,0,1,2,3,4};
    seg::Prepare(source,g,left);source.mask=seg::Required;source.rows[500][7]=10;source.rows[500][15]=8;source.locals[3].position[1]=6;
    seg::Prepare(source,g,right);seg::Blend(g,left,right,.5f,dest);
    Check(dest.mask==seg::Required&&std::fabs(dest.rows[500][7]-5)<.001f&&dest.rows[500][15]==6&&
        dest.locals[3].position[1]==3,"glide solves the source matrix and four native scale lanes; missing optional sections remain stock");
    auto raw=seg::Encode(g,source);Check(seg::Decode(raw,g,dest),"required segments alone form a checked lossless frame");
    wrong=g;++wrong.topology;Check(!seg::Decode(raw,wrong,dest),"identical counts cannot substitute a different named topology");
    raw.pop_back();Check(!seg::Decode(raw,g,dest),"truncated face output cannot partially change the rendered body");
    source.locals[0].rotation={};raw=seg::Encode(g,source);Check(!seg::Decode(raw,g,dest),"invalid rotation prevents native writes");
    seg::ByteBudget b;b.Tick(17);b.left=0;for(unsigned i=0;i<200;++i)b.Tick(17);Check(!b.left,"one busy socket tick cannot regenerate burst credit");
    b.Tick(18);Check(b.left==b.PerMs,"byte ceiling recovers at measured wall-clock rate");b.Tick(300);Check(b.left==b.Burst,"long idle cannot create a catch-up burst");
}
}
static void EnemySegmentUnits(){enemy_segment_fixture::Bounds();enemy_segment_fixture::NativeAndWire();}
