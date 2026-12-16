// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <chrono>
#include "../src/partner_post_anim_velocity.hpp"

namespace movement_warning_tests {
namespace warn=standalone::motion_warning;
namespace tr=standalone::partner_input;
namespace gate=standalone::post_anim_velocity;
namespace live=standalone::partner_collision::native;
namespace mem=native_join::native;
inline void Check(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
inline void Admission(){
    using Vec=gate::Vector;
    static std::array<mem::Handle,2> seats;
    static std::uintptr_t slots[2][2]{};
    static std::array<unsigned char,0x5100> body[2]{};
    static std::array<unsigned char,0x600> control[2]{};
    static std::array<unsigned char,0xc00> table{};
    const auto oldGame=mem::game;
    mem::game=reinterpret_cast<uintptr_t>(seats.data())-0x41227b0;
    const auto set=[](auto& bytes,size_t at,auto v){std::memcpy(bytes.data()+at,&v,sizeof(v));};
    set(table,0xb30,mem::game+0xda7960);
    for(unsigned i=0;i<2;++i){
        slots[i][1]=reinterpret_cast<uintptr_t>(body[i].data());
        seats[i]={reinterpret_cast<uintptr_t>(slots[i]),i+3,0};
        set(body[i],0,reinterpret_cast<uintptr_t>(table.data()));
        set(body[i],0x94,seats[i].generation);
        set(body[i],0x50c0,reinterpret_cast<uintptr_t>(control[i].data()));
        set(control[i],0,mem::game+live::ControllerTable);
        set(control[i],0xb0,seats[i].slot);set(control[i],0xb8,seats[i].generation);
    }
    const auto c=reinterpret_cast<uintptr_t>(control[1].data());
    struct Lease {mem::Handle local,partner;unsigned ticket;struct Place{unsigned start;}place;};
    struct Session {unsigned ticket;};
    static Lease lease{seats[0],seats[1],15,{1}};
    static Session session{15};
    static unsigned checks{},flip{},assigns{},originals{},copies{};
    static Vec velocity{1,2,3,4};
    gate::ownsPartnerController=[](uintptr_t controller){
        if(++checks==flip){
            ++seats[1].generation;lease.partner=seats[1];
            std::memcpy(body[1].data()+0x94,&seats[1].generation,4);
            std::memcpy(control[1].data()+0xb8,&seats[1].generation,4);
        }
        gate::proof={live::LiveOwner(controller,[](uintptr_t a){
            return live::ActivePartner(a,&lease,&session,[]{return true;},[]{return true;});
        }),17,23};
        return gate::proof.owner.actor!=0;
    };
    gate::assign=[](uintptr_t,const Vec* v){velocity=*v;++assigns;};
    gate::adjust=[](uintptr_t,const Vec* v){velocity=*v;++originals;};
    tr::enabled=true;
    tr::Life id{1,2,3,4,seats[1].slot,seats[1].generation,slots[1][1],c};
    tr::Bind(id);
    const float bad=std::bit_cast<float>(0xffc00000u);
    const Vec invalid{bad,bad,bad,bad},healthy{1,2,3,4};
    const auto oldCapture=tr::capturePackets;
    tr::capturePackets=[](tr::Bytes&,const tr::Sample&){
        Check(assigns&&velocity==Vec{},"history ran before setter");++copies;
    };
    tr::frameNumber=71662;
    gate::Update(c,&invalid,0xa9ab5d);
    Check(assigns==1&&copies==1&&velocity==Vec{},"ordinary identity or deferred copy");
    ++tr::frameNumber;
    gate::Update(c,&invalid,0xba859c);
    Check(assigns==2&&velocity==Vec{}&&!originals,"landing did not preserve stop");
    tr::capturePackets=oldCapture;
    const auto clears=[](){
        unsigned n=0;
        for(auto& slot:tr::history[unsigned(tr::Stage::CollisionStore)].rows)if(slot.row.field==0xde7ab9){
            ++n;std::ostringstream out;tr::JsonRow(out,tr::Stage::CollisionStore,slot.row);
            Check(out.str().find("predicted clear")!=std::string::npos,"clear mislabeled");
        }
        return n;
    };
    Check(!clears(),"ordinary or landing marked a clear");
    gate::Update(c,&healthy,0xde7ab0);
    Check(clears()==1&&velocity==healthy,"healthy jump clear");
    gate::Update(c,&invalid,0xde7ab0);
    Check(clears()==2&&velocity==Vec{},"stopped jump clear");
    const auto before=assigns;
    gate::Update(reinterpret_cast<uintptr_t>(control[0].data()),&invalid);
    ++seats[1].generation;gate::Update(c,&invalid,0xba859c);--seats[1].generation;
    set(control[1],0xb8,98u);gate::Update(c,&invalid);set(control[1],0xb8,seats[1].generation);
    set(control[1],0,uintptr_t{});gate::Update(c,&invalid);set(control[1],0,mem::game+live::ControllerTable);
    set(body[0],0x50c0,c);gate::Update(c,&invalid);set(body[0],0x50c0,reinterpret_cast<uintptr_t>(control[0].data()));
    ++session.ticket;gate::Update(c,&invalid);--session.ticket;
    flip=checks+2;gate::Update(c,&invalid,0xba859c);
    Check(assigns==before&&originals==8&&checks==flip,"physical, stale, type or reused generation admitted");
    tr::Bind({});mem::game=oldGame;
    std::cout<<"PASS r540 persistent controller, live seats, generation switch, deferred history and single predicted jump clear\n";
}
inline void Run(){
    using namespace warn;
    const auto dir=std::filesystem::temp_directory_path()/("movement-warning-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(dir);tr::prefix=dir/"partner";
    {
        // The aggregate runner may already have exercised the launch cap.
        tr::recordRequests=0;
        for(auto& cell:tr::histories)cell.store({});
        tr::Writer writer;
        Check(bool(writer.spool),"motion writer unavailable");
        Admission();
        Key k{100,4,61,71,0};
        const unsigned program[]{0x60007,0,21,0,0,0x3f000000,0x60007,0,42,0,1,0x3f800000,
                                 0x60008,0,1,0,1,0x3e800000};
        const auto row=[&](float x,bool pair=false,Id jumps=0){
            ++k.frame;Begin(k,19,31,k.frame*16);
            const auto clips=RootClips(program,18,[](const unsigned*,float&){return false;});
            Edit(k,[&](Frame& r){
                warn::Network(r,k.frame/2,r.tick-5,jumps,false,pair,false);
                ProgramSample(r,clips,1.f);
                Pose target{float(k.frame),0,0,1};Desired(r,{},target);
                Step(r,Pose{x,0,0,1});
            });
        };
        unsigned masked[]{0x60007,0,21,0,0,0x3f000000,0x60007,0,42,0,1,0x3f800000,
                          0xc0009,0,1,0,1,0,0,0,0,0,0,0};
        const auto maskedClips=RootClips(masked,24,[](const unsigned*,float& fraction){fraction=.25f;return true;});
        Check(maskedClips.count==2&&maskedClips.clip[0].weight==.25f&&
            RootClips(masked,24,[](const unsigned*,float&){return false;}).partial,"root feather or missing marker");
        constexpr unsigned iterations=20000;
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<iterations;++i)row(.05f);
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        Check(!reserved&&current.roots.count==2&&current.roots.clip[0].weight==.25f&&
            current.roots.clip[1].previousWeight==.75f&&current.previous[0]==float(k.frame-1),"ordinary trace or root phases");
        std::cout<<"r540 warning fixture us/update "<<us/iterations<<" over "<<iterations<<" updates\n";
        const auto triggerStart=std::chrono::steady_clock::now();
        row(4,true,1);
        const auto triggerUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-triggerStart).count();
        std::cout<<"r540 warning prefix us "<<triggerUs<<" frame bytes "<<sizeof(Frame)<<" reserved bytes "<<sizeof(windows)+sizeof(history)<<'\n';
        Check(reserved==1&&windows[0].count==129&&(current.flags&Teleport)&&
            (current.flags&PairChange)&&(current.flags&Repeated),"spawn prefix and markers");
        row(.14f,false,1);row(-.16f,false,1);row(.19f,false,1);row(-.21f,false,1);
        Check(reserved==2&&current.reversals==3&&current.reason==Reversing,"sustained reversal after teleport");
        for(unsigned i=0;i<35;++i)row(.01f,false,1);
        Check(windows[1].tail==33&&windows[1].completion[32].key.frame==iterations+37,"tail length");
        row(INFINITY);Check(reserved==2&&(current.reason&Invalid),"life cap");
        ++k.life;row(.18f);row(-.19f);row(.21f);++k.actor;row(-.22f);
        Check((current.flags&Relocated)&&!current.reversals&&used==128,"relocation continuity");
        k.frame+=2;row(.25f);Check((current.flags&Gap)&&!current.reversals,"gap");
        row(NAN);Check(reserved==3&&current.reason==Invalid,"first nonfinite");
        auto foreign=k;++foreign.actor;Edit(foreign,[](auto&){throw std::runtime_error("wrong actor");});
        const auto lost=dropped.load();
        {Lock lock;Edit(k,[](auto&){throw std::runtime_error("waited");});}
        Check(dropped==lost+1,"busy publication not counted");
        ++k.life;row(.75f);Check(!current.reason,"inclusive threshold");
        row(.18f);row(-.19f);++k.life;row(.20f);
        Check(!current.reversals&&(current.flags&Load)&&!(current.present&Previous),"new life inherited comparison");
        for(unsigned i=0;i<8;++i){++k.life;row(.76f);}
        Check(reserved==8,"launch limit");
    }
    Check(!errors&&windows[0].sent==34&&windows[1].sent==34,"writer did not drain");
    std::cout<<"warningDirectory "<<dir.string()<<'\n';
    std::cout<<"PASS r540 early motion, 128 before and 32 after, replay, pairing, relocation, gaps, caps and nonblocking drops\n";
}
}
