#pragma once
#include "../src/rescue_alignment_file.hpp"
#include "../src/enemy_motion_writers.hpp"
namespace rescue_alignment_tests {
namespace a=standalone::rescue_alignment;
namespace g=standalone::grapple_rescue;
inline void Run(){
    auto& j=a::journal;
    const g::Attempt id{{{18,35,71,2},6,g::Variant::Open,true},19};
    const g::Pose pose{{2,3,4,1},{0,0,0,1}};
    const auto now=GetTickCount64();
    const a::Scene scene{g::AlignmentKey(17,id.grab),{11,22,(3ull<<32)|4},now,true,true,{1,2,3},{4,5,6}};
    j.Bind(scene);
    a::Value("body",2,pose);
    auto run=[&](bool on){
        a::enabled=on;
        nr_enemy::Link link{11,22,3,4,1000,true,true,true};
        g::Channel channel;
        g::RescueDraws draws{};
        for(unsigned i=0;i<3;++i)draws[i]={id.grab.Stock().clips[i],.35f,pose};
        channel.Publish(17,1000,id,g::Step::Started,draws,true);
        channel.Publish(17,1020,id,g::Step::Phase,draws);
        auto packet=g::Encode(link,channel.Published(17,3),15);
        auto plan=g::PlanCopies(draws,draws,true);
        Check(!plan.refusal&&plan.proposed[0]==pose&&plan.proposed[1]==pose,"same pair placement");
        grapple_rescue_tests::PhysicalHelperLayer();
        channel.Publish(17,1040,id,g::Step::Released,draws,true);
        Check(channel.Published(17,3).step==g::Step::Released,"release lane unchanged");
        return packet;
    };
    const auto off=run(false);
    Check(!j.Take(),"no capture while off");
    Check(off==run(true),"identical packet and placement with capture");
    auto* b=j.Take();
    Check(b&&b->prior->size==1&&b->press==19&&b->prior->rows[0].role==1,"constant time handoff");
    for(unsigned i=0;i<b->size;++i)Check(b->rows[i].press==19,"full attempt on all rows");
    const auto tail=j.until;
    a::Row late("receive");late.press=19;late.key=scene.key;late.detail=5;
    j.Add(late,0,false,true,2200);
    Check(j.until==tail&&j.closed==19,"release fences older lane");
    j.Take();j.Reset();
    {a::Journal::Guard guard(j.lock);j.Add(late,0,false,true,2200);}
    j.Bind(scene);
    Check(j.active==19&&j.Take(),"prebinding contended start retained");
    j.Reset();j.Bind(scene);
    {
        a::Journal::Guard guard(j.lock);
        j.Add(a::Row("busy"));
        g::AlignmentEdge(id,"press",17);
        j.Add(a::Row("permission"),2,false,true);
    }
    b=j.Take();
    Check(b&&b->size==2&&b->rows[0].Is("press")&&b->rows[1].press==19&&j.busy==1,"independent critical queue");
    for(unsigned i=0;i<j.Capacity;++i)j.Add(a::Row("fill"));
    j.Add(a::Row("overflow"));
    Check(off==run(true)&&j.full>=1,"full trace preserves signed packet");
    b=j.Take();Check(b&&b->size>j.Capacity&&b->size<=j.Capacity+j.Reserved,"reserved edges survive normal saturation");
    std::puts("PASS r639 off/on/full bytes, placement and layers, prebinding start, contended press, permission and release fence");
    namespace mw=standalone::motion_writes;
    SYSTEM_INFO info{};GetSystemInfo(&info);
    const auto page=info.dwPageSize;
    auto* pages=static_cast<char*>(VirtualAlloc(nullptr,2*page,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    DWORD old{};
    Check(pages&&VirtualProtect(pages+page,page,PAGE_NOACCESS,&old),"guarded page");
    const auto end=reinterpret_cast<a::U>(pages+page);
    std::memcpy(pages+page-12,pose.position.data(),12);
    auto xyz=mw::Argument<5>(end-12);
    Check(xyz.flags==a::Position&&xyz.xyzq[2]==4&&mw::Argument<6>(end-12).flags==(a::Local|a::Position),"exact xyz");
    std::memcpy(pages+page-16,pose.rotation.data(),16);
    Check(mw::Argument<3>(end-16).flags==a::Rotation&&mw::Argument<4>(end-16).flags==(a::Rotation|a::Local),"rotation only");
    VirtualFree(pages,0,MEM_RELEASE);
    using Frame=standalone::tw_player_root_commit::Frame;
    alignas(16) std::array<char,0x100+sizeof(Frame)> memory{};
    auto actor=reinterpret_cast<a::U>(memory.data());
    Frame frame{};frame.parent.pose.v[7]=1;frame.local.v={8,3,4,1,0,0,0,1};
    auto current=scene;current.body[0]=actor;j.Bind(current);
    auto actual=pose;actual.position[0]=8;
    SetLastError(121);
    auto returned=mw::TraceSetter<1>("host override",actor,123,reinterpret_cast<a::U>(&pose),reinterpret_cast<a::U>(&actual),[&]{
        Check(GetLastError()==121,"incoming error");std::memcpy(memory.data()+0x100,&frame,sizeof frame);
        SetLastError(122);return 77ull;
    });
    Check(GetLastError()==122&&returned==77,"outgoing error and stock return");
    b=j.Take();
    Check(b&&b->size==4&&b->rows[0].xyzq[0]==2&&b->rows[1].xyzq[0]==8&&b->rows[2].Is("finished")&&
        b->rows[3].Is("readback")&&b->rows[3].xyzq[0]==8&&b->rows[0].op==b->rows[3].op,"actual argument and measured result");
    j.Reset();Check(!j.Match(actor)&&!j.active&&!j.history->size,"reset clears binding and press");
    std::printf("PASS r639 guarded XYZ, rotation, host override and readback, journal %zu bytes\n",sizeof(j));
}
}
