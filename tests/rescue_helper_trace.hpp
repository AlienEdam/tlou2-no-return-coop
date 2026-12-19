#pragma once
#include "../src/rescue_helper_trace.hpp"

namespace rescue_alignment_tests {
inline void TestPhysicalHelper(){
    namespace log=standalone::rescue_alignment;
    namespace h=log::helper;
    namespace gr=standalone::grapple_rescue;
    using log::U;
    auto& journal=log::journal;
    journal.Reset();journal.Take();
    const gr::Attempt id{{{18,35,71,2},6,gr::Variant::Open,true},19};
    const auto& move=id.grab.Stock();
    alignas(16) std::array<unsigned char,0x3300> b{};
    std::array<unsigned char,0x1200> act{};
    std::array<unsigned char,0x680> layer{};
    std::array<unsigned char,0x200> ctrl{},row{},def{},intro{},main{},resource{};
    std::array<U,8> registry{},container{},tracks{},track{},items{},playerSlot{},actionSlot{};
    auto address=[](auto& value){return reinterpret_cast<U>(value.data());};
    auto put=[](auto& data,unsigned off,auto value){
        Check(off+sizeof(value)<=sizeof(data),"bounded fixture write");
        std::memcpy(reinterpret_cast<unsigned char*>(data.data())+off,&value,sizeof(value));
    };
    const auto actor=address(b);
    const auto base=h::mem::game;
    std::array<h::mem::Handle,2> seats{{{address(playerSlot),17,0},{}}};
    h::mem::game=address(seats)-0x41227b0;
    playerSlot[1]=actor;actionSlot[1]=address(act);
    put(b,0,h::mem::game+standalone::tw_player_locator::PlayerVtable);
    put(b,0x94,17u);put(b,0xc0,U{504});
    put(b,0x3108,address(ctrl));put(ctrl,0,h::mem::game+standalone::tw_player_paired::ControllerTable);
    put(ctrl,0x118,actor);put(ctrl,0x130,h::mem::Handle{address(actionSlot),8,0});
    put(act,0x94,8u);put(act,0x10e8,address(row));put(act,0x1108,seats[0]);
    put(row,0,h::mem::game+standalone::tw_player_paired::PlayerRow);
    put(row,0x10,address(act));put(row,0x40,U{504});put(row,0xd0,seats[0]);
    put(act,0xe90,address(def));put(act,0xe98,address(resource));put(act,0xea0,U{1});
    put(def,0,move.entry);put(def,0x20,move.intro);
    h::Frame ref{};ref.tags=0x7fcccccc7fccccccULL;ref.parent.position[3]=0;
    ref.local.position[0]=8;put(act,0x240,ref);
    put(b,0x1b8,address(container));put(container,0x20,1u);put(container,0x28,address(registry));
    put(registry,8,address(layer));put(registry,0x14,1u);put(layer,8,2u);put(layer,0x640,1u);
    put(layer,0x638,address(tracks));tracks[0]=address(track);track[0]=address(items);
    put(track,0x12,static_cast<unsigned short>(2));items[0]=address(main);items[1]=address(intro);
    put(main,0x108,move.clips[0]);put(main,0x18c,.25f);put(main,0x19c,.1f);
    put(intro,0x108,move.intro);put(intro,0x18c,.75f);put(intro,0x19c,.9f);
    auto sample=h::Sample(actor);
    Check(sample.sequence==move.entry&&(sample.age&UINT32_MAX)==8&&sample.xyzq[0]==8&&
        (sample.flags&log::Full)&&!(sample.flags&log::Local),"live physical action and confirmed reference");
    Check(sample.phase==.9f&&sample.clip==move.intro&&sample.caller==move.clips[0]&&
        sample.age>>32==h::Bits(.1f)&&sample.detail==(h::Bits(.75f)|(h::Bits(.25f)<<32)),"two overlapping instances");
    ref.parent.rotation[3]=0;put(act,0x240,ref);
    sample=h::Sample(actor);
    Check(!sample.parent&&(sample.flags&log::Ambiguous)&&(sample.flags&log::Full)&&sample.xyzq[0]==8,
          "invalid parent quaternion keeps the unverified raw pose");
    ref.parent.rotation[3]=1;
    ref.binding=71;ref.local.position[0]=9;put(act,0x240,ref);
    sample=h::Sample(actor);
    Check(sample.parent==71&&(sample.flags&log::Local)&&sample.xyzq[0]==9&&(sample.flags&log::Ambiguous),"binding alone cannot verify space");
    put(act,0x94,9u);Check(!(h::Sample(actor).flags&log::Full),"stale allocation");
    put(act,0x94,8u);put(main,0x108,move.intro);
    Check(!h::Sample(actor).clip,"duplicate not counted twice");
    put(main,0x108,move.clips[0]);put(container,0x20,33u);Check(!h::Sample(actor).clip,"bounded registry");
    put(container,0x20,1u);put(act,0x240,U{});Check(h::Sample(actor).flags&log::Ambiguous,"unverified frame");
    log::Row missing;h::Reference(missing,1);Check(!(missing.flags&log::Full),"unavailable reference");
    std::puts("PASS r663 live action, two clip fades and phases, parent renewal, stale and ambiguous reads");
    for(bool host:{false,true}){
        auto attempt=id;attempt.grab.victimHost=!host;
        log::Scene scene{gr::AlignmentKey(17,attempt.grab),{11,22,(3ull<<32)|4},GetTickCount64(),false,host,
            {actor,2,3},{504,5,6}};
        journal.Reset();journal.Bind(scene);journal.Add(sample,actor);
        Check(!journal.history->size&&!journal.Take(),"no helper prelude");
        gr::AlignmentEdge(attempt,"reserved",17);
        auto ticket=journal.Stamp();journal.Take();
        journal.Add(sample,actor);journal.Add(sample,2);
        auto begin=[&]{h::Begin(address(row),actor,address(def),address(def),reinterpret_cast<U>(&ref),.08f);};
        SetLastError(123);begin();h::Dispatch(address(act),1,.94f,.93f,.05f);
        Check(GetLastError()==123,"observer preserves last error");
        auto* batch=journal.Take();
        Check(batch&&batch->size==3&&batch->rows[1].parent==71&&batch->rows[1].detail==h::Bits(.08f)&&
            batch->rows[2].sequence==5&&batch->rows[2].detail>>32==h::Bits(.93f),"matching actor, begin and dispatch");
        {
            log::Journal::Guard guard(journal.lock);journal.Add(sample,actor);
        }
        batch=journal.Take();Check(batch&&batch->size==1,"deferred nonblocking sample");
        gr::Message release{};release.step=gr::Step::Released;release.id=attempt;
        gr::AlignmentPacket(release,17,host?"publish":"receive",0,true);
        batch=journal.Take();const auto end=journal.until;
        Check(batch&&end==batch->rows[0].tick+1000,"one second tail");
        sample.tick=end;journal.Process({sample,ticket,actor});
        ++sample.tick;journal.Process({sample,ticket,actor});
        batch=journal.Take();Check(batch&&batch->size==1&&batch->rows[0].tick==end,"exact expiry");
        journal.Reset();scene.victim=true;journal.Bind(scene);
        gr::AlignmentEdge(attempt,"reserved",17);journal.Take();begin();journal.Add(sample,actor);
        Check(!journal.Take()&&!journal.helper,"no copy or victim samples");
        journal.Reset();scene.victim=false;journal.Bind(scene);gr::AlignmentEdge(attempt,"reserved",17);
        journal.Take();journal.Add(sample,actor,false,false,0,ticket);Check(!journal.Take(),"old binding refused");
        journal.Reset();
    }
    h::mem::game=base;
    std::puts("PASS r663 both physical seats, call inputs, contention, victim and reset exclusion, exact 1000 ms tail");
}
}
