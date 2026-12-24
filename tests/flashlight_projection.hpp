#pragma once
#include "../src/lib/join-run/control.hpp"
#include "../src/partner_flashlight_native.hpp"
#include <cstdio>
#include <stdexcept>

namespace r263_flashlight_tests {
namespace light=standalone::partner_flashlight;
using light::Axis;using light::Handle;using light::Id;using Ptr=std::uintptr_t;
inline void Require(bool ok,const char* label){if(!ok)throw std::runtime_error(label);}
template<class T> inline void Set(Ptr p,const T& v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(v));}
struct Process {
    std::array<Id,0x250/8> bytes{};std::array<Ptr,2> weak{};Handle handle{};Ptr p{};
    explicit Process(unsigned generation){
        p=reinterpret_cast<Ptr>(bytes.data());weak[1]=p;handle={reinterpret_cast<Ptr>(weak.data()),generation,0};
        Set(p+0x80,handle.slot);Set(p+0x94,generation);
    }
};
struct Image {
    Ptr base{},previous=light::mem::game;bool previousReady=light::frameReady.load();
    Image(){
        base=reinterpret_cast<Ptr>(VirtualAlloc(nullptr,0x4124000,MEM_RESERVE,PAGE_NOACCESS));Require(base!=0,"fixture image");
        for(const auto range:std::array<std::pair<Ptr,std::size_t>,3>{{
            {light::Pool&~Ptr{0xfff},0x3000},{light::PlayerLamp&~Ptr{0xfff},0x1000},{0x4122000,0x1000}}})
            Require(VirtualAlloc(reinterpret_cast<void*>(base+range.first),range.second,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture page");
        light::mem::game=base;light::frameReady=true;
    }
    ~Image(){light::frameRequest.Clear();light::frameReady=previousReady;light::mem::game=previous;VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE);}
};
inline void Run(){
    Image image;Process viewer(1),partner(2),local(3),owned(4),ownJob(6),job(7),npc(9),npcJob(10);
    const Ptr me=image.base+light::Pool,peer=me+0xd0,other=peer+0xd0;
    Set(image.base+0x41227b0,viewer.handle);Set(image.base+0x41227c0,partner.handle);Set(image.base+light::PlayerLamp,local.handle);
    Set(me,ownJob.handle);Set(peer,job.handle);Set(other,npcJob.handle);Set(ownJob.p+0x190,local.handle);Set(ownJob.p+0x1a0,0u);
    Set(job.p+0x190,owned.handle);Set(job.p+0x1a0,1u);Set(npcJob.p+0x190,npc.handle);Set(npcJob.p+0x1a0,2u);
    const Axis east{1,0,0,0},north{0,0,1,0},up{0,1,0,0};Set(me-0x40,east);Set(other-0x40,up);
    const auto switched=[&](Ptr row,bool on){Set(row+0x10,std::uint8_t(on?2:0));};
    switched(me,true);switched(peer,true);switched(other,true);
    const auto localSolved=light::DrawnOwnerAim(viewer.handle);
    Require(localSolved==light::Aim{32767,0,0}&&light::DrawnOwnerAim(partner.handle)==light::Aim{},"the actual rendered owner direction remains independent of the partner");
    Set(me+0x60,up);Set(me+0x10,std::uint8_t{0x22});
    Require(light::DrawnOwnerAim(viewer.handle)==light::Aim{0,32767,0},"a pending actual owner direction wins before stock consumes it");
    switched(me,true);
    light::frameRequest.Update(partner.handle,8,2,{true,true,{0,0,32767}},4000);
    light::frameRequest.Bound(partner.handle,owned.handle);
    unsigned nativeFrames{},frameInputs{},foreignWrites{},oldGood{},stops{};
    const auto post=[&](Ptr process,auto& resolved){
        ++nativeFrames;const Ptr row=process==job.p?peer:process==ownJob.p?me:other;
        if(row!=peer)return;
        std::uint8_t flags{};light::mem::Read(row+0x10,flags);if(!(flags&2))return;
        Axis pos{},dir=east;light::mem::Read(owned.p+0x130,pos);
        // Stock's actual input is a strap in a rotated, translated parent. Its raw translation
        // is not the light's world origin. Only this original stock call solves that pose.
        const auto x=pos[0];pos[0]=30.f+pos[2];pos[2]=7.f-x;
        native_join::Body body{{pos[0],pos[1],pos[2],1.f,0,0,0,1.f}};
        resolved(viewer.p+0x100,body);resolved(owned.p+0x100,body);resolved(owned.p+0x100,body);
        light::mem::Read(row+0x10,flags);
        if(flags&0x40)light::mem::Read(row+0x70,pos);
        if(flags&0x20)light::mem::Read(row+0x60,dir);
        Set(row-0x50,pos);Set(row-0x40,dir);Set(row+0x10,static_cast<std::uint8_t>(flags&~0x60));
    };
    const auto write=[&](const light::FrameInput& f){
        if(f.object!=owned.p||f.pool!=peer){++foreignWrites;return false;}
        ++frameInputs;Set(f.pool+0x70,f.source);Set(f.pool+0x60,f.direction);Set(f.pool+0x10,std::uint8_t{0x62});
        return light::Armed(f);
    };
    const auto stop=[&](Handle h){Require(h==owned.handle,"never disable the viewer's or an NPC's beam");++stops;switched(peer,false);};
    const auto run=[&](Ptr process,Id t){light::ProcessFrame(process,t,write,post,stop);};
    const auto baselineFrames=light::frameCounts.frames.load(),baselineMatched=light::frameCounts.solved.load();
    const auto baselineShared=light::frameCounts.bothOn.load();
    for(unsigned i=0;i<60;++i){
        const auto now=1000+12ull*i;Axis root{3.f+i*.02f,1,2,1};Set(owned.p+0x130,root);
        run(ownJob.p,now);run(npcJob.p,now);run(job.p,now);
        Axis result{},source{};light::mem::Read(peer-0x40,result);light::mem::Read(peer-0x50,source);
        Require(light::CloseVector(result,north,.001f)&&std::abs(source[0]-(30.f+root[2]))<.001f&&
                std::abs(source[2]-(7.f-root[0]+.15f))<.001f,"one stable signed beam from every parent-resolved moving strap frame");
        if(i%4==0)++oldGood; // 12-ms frame clock, earliest next r261 VM write after 40 ms is frame four.
    }
    Require(nativeFrames==180&&frameInputs==60&&!foreignWrites&&oldGood==15&&
            light::frameCounts.frames-baselineFrames==60&&light::frameCounts.solved-baselineMatched==60&&
            light::frameCounts.bothOn-baselineShared==60&&light::LitRows(owned.handle)==1,"both lamps can remain independently on for 60 consecutive frames");
    light::frameRequest.Update(partner.handle,8,2,{true,true,{0,0,-32767}},4000);
    for(unsigned i=0;i<21;++i){const auto now=1720+12ull*i;run(job.p,now);Axis result{};light::mem::Read(peer-0x40,result);
        Require(std::abs(light::Dot(result,result)-1)<.002f,"180-degree interpolation keeps a valid unit direction");}
    Axis last{};light::mem::Read(peer-0x40,last);Require(last[2]<-.99f,"observer settles to the new owner direction");
    switched(me,false);run(job.p,1980);Require(light::DrawnOwnerAim(viewer.handle)==light::Aim{}&&light::LitRows(owned.handle)==1,"local off leaves the partner on");
    switched(me,true);light::frameRequest.Update(partner.handle,8,2,{true,false,{}},4000);run(job.p,1990);
    Require(stops==1&&light::LitRows(owned.handle)==0&&light::DrawnOwnerAim(viewer.handle)==localSolved,"partner off leaves the local lamp on");
    switched(peer,true);light::frameRequest.Update(partner.handle,8,2,{true,true,{0,0,32767}},2010);run(job.p,2012);
    Require(stops==2,"expired network state cannot illuminate another stock frame");
    switched(peer,true);light::frameRequest.Unbound(owned.handle);light::retiringLights.Remember(owned.handle,2030);run(job.p,2031);
    Require(stops==3&&!light::LitRows(owned.handle),"a deferred old private light cannot overlap its replacement");
    Handle reused=owned.handle;++reused.generation;Require(!light::retiringLights.Has(reused,2031),"retired handles exclude recycled generations");
    light::frameRequest.Update(partner.handle,9,3,{true,true,{0,0,32767}},9000);light::frameRequest.Bound(partner.handle,owned.handle);
    switched(peer,true);Set(job.p+0x1a0,0u);const auto before=frameInputs;run(job.p,5000);Set(job.p+0x1a0,1u);
    Set(image.base+light::PlayerLamp,owned.handle);run(job.p,5012);Set(image.base+light::PlayerLamp,local.handle);
    Set(job.p+0x190,reused);run(job.p,5024);Require(before==frameInputs,"reserved player row, singleton and wrong generation are excluded");
    std::puts("PASS r263 remote flashlight delivers one aimed projection per native lighting frame while both players toggle and move independently");
}
} // namespace r263_flashlight_tests
