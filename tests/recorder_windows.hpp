// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/result_trace_file.hpp"
#include "../src/combat_history_writer.hpp"
#include "../src/impact_trace.hpp"
#include "../src/camera_history_writer.hpp"
#include "../src/player_traversal_file.hpp"
#include <fstream>
#include <thread>
#include <future>

namespace standalone::player_traversal {
struct JournalFixture {
    static void Miss(Journal& source){
        std::unique_lock guard(source.mutex_);
        std::thread callback([&]{source.Attachment(0,7);});
        callback.join();
    }
};
}

namespace recorder_windows_tests {
namespace rt=standalone::result_trace;
namespace rf=standalone::recent_file;
namespace h=standalone::combat_history;
namespace c=standalone::camera_history;
namespace t=standalone::player_traversal;
namespace fs=std::filesystem;
using rt::Word;
inline fs::path Find(const fs::path& root,const char* prefix,bool events=false){
    for(const auto& file:fs::directory_iterator(root)){
        const auto name=file.path().filename().string();
        if(name.starts_with(prefix)&&name.ends_with(".events.jsonl")==events)return file.path();
    }
    throw std::runtime_error("recorder output missing");
}
inline void CheckRows(const fs::path& path,Word through,const rt::Counters& stats,bool camera){
    std::ifstream input(path,std::ios::binary);
    std::string line,last;
    Word rows{};
    while(std::getline(input,line)){
        if(line.starts_with("["))++rows;
        else last=line;
    }
    const auto removed=stats.evictedUnits.load();
    const auto key=camera?"\"overwritten\":" : "\"evicted\":";
    Check(input.eof()&&rows+removed==through&&fs::file_size(path)==stats.retained&&
        last.find(key+std::to_string(removed)+",")!=last.npos&&
        last.find("\"through\":"+std::to_string(through)+",")!=last.npos&&
        last.find("\"lost\":0,")!=last.npos,"saved totals disagree with retained rows");
    Check(camera?(last.find(removed?"\"incomplete\":1":"\"incomplete\":0")!=last.npos&&
        last.find("\"ending\":1")!=last.npos):
        (last.find("\"incomplete\":true")!=last.npos)==bool(removed)&&
        last.find(removed?"\"ending\":0":"\"ending\":1")!=last.npos,"false final completeness");
}
inline void Wrap(const fs::path& root,bool delayed){
    auto& lane=h::lanes[h::Sound];
    const std::string padding(340,'p');
    const auto good=[&]{lane.Stage("stock spawn",padding.c_str(),{},"");};
    for(unsigned i=1;i<lane.capacity;++i)good();
    h::Flush(root,false);
    const auto fail=[&](Word id){
        lane.Stage("stock spawn","id",{id,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0},"");
    };
    fail(171);fail(172);
    auto& first=lane.slots[lane.capacity-1];
    Check(first.event.order==32768&&lane.slots[0].event.order==32769,"sound queue did not wrap");
    std::string expected;
    h::Encode(expected,h::Sound,first.event);
    if(delayed){
        first.state=h::Cell::Reserved;
        h::Flush(root,false);
        Check(!rt::Stats(rt::Combat).eventBytes,"published a provisional failure");
        first.state=h::Cell::Committed;
    }
    h::Flush(root,false);
    for(unsigned n=32770;n<=97000;++n){
        good();
        if(n%16000==0)h::Flush(root,false);
    }
    h::Flush(root,true);
    const auto& stats=rt::Stats(rt::Combat);
    auto main=Find(root,"NoReturnCoop.combat-history.");
    CheckRows(main,97000,stats,false);
    std::ifstream recent(main,std::ios::binary);
    std::string line;
    while(std::getline(recent,line))Check(!line.starts_with("[32768,")&&!line.starts_with("[32769,"),"raw failure retained");
    std::ifstream side(Find(root,"NoReturnCoop.combat-history.",true),std::ios::binary);
    const std::string saved((std::istreambuf_iterator<char>(side)),{});
    const auto& decisions=rt::current.load()->decisions;
    Check(saved==expected&&decisions.issued==1&&decisions.rows[0].data[1]==32768&&decisions.rows[0].data[3]==171&&
        !stats.eventLoss&&!stats.lost,"first failure lost or incorrect identity");
    std::cout<<"PASS r810 sound wrap delayed="<<delayed<<" first=32768 identity=171 raw failures rotated out\n";
}
inline void ClosingOrder(const fs::path& root,std::string_view mode){
    auto& lane=h::lanes[h::Sound];
    for(unsigned n=1;n<lane.capacity;++n)lane.Stage("stock spawn","",{},"");
    h::Flush(root,false);
    const auto fail=[&](Word id){
        lane.Stage("stock spawn","id",{id,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0},"");
    };
    const bool late=mode=="closing-late",higher=mode=="closing-higher";
    static std::unique_ptr<h::Batch> batch;
    if(higher)fail(171);
    batch=std::make_unique<h::Batch>();
    if(higher)fail(172);
    else{
        fail(171);
        if(mode=="closing-multiple")fail(173);
        std::thread other([&]{fail(172);});
        other.join();
    }
    auto& first=lane.slots[lane.capacity-1];
    const bool multiple=mode=="closing-multiple";
    auto& second=lane.slots[multiple?1:0];
    Check(first.reservedOrder==32768&&second.reservedOrder==32769u+unsigned(multiple)&&
        first.state==(higher?h::Cell::Committed:h::Cell::Reserved)&&
        second.state==(higher?h::Cell::Reserved:h::Cell::Committed),"wrong closing setup");
    std::string expected;
    const bool uncertain=!late&&!higher;
    h::Encode(expected,h::Sound,uncertain?second.event:first.event);
    if(uncertain){
        expected.pop_back();
        expected="{\"firstFailure\":\"uncertain\",\"lowestUnresolvedOrder\":32768,\"candidate\":"+expected+"}\n";
    }
    static_assert(rt::BudgetMs==250);
    rt::Begin(GetTickCount64());
    h::CloseAdmission();
    const auto until=h::closeDeadline.load();
    if(late){
        h::Flush(root,true,[](unsigned group){
            // Model t=101 ms after the 100 ms cutoff, with slot zero already drained.
            const auto publishAt=h::closeDeadline.load()+1;
            while(GetTickCount64()<publishAt)Sleep(1);
            if(group==h::Sound&&
               h::lanes[group].written==32768&&h::sounds[32767].state==h::Cell::Reserved)
                batch.reset();
        });
    }else h::Flush(root,true);
    Check(bool(batch)==!late&&until==h::closeDeadline.load(),"closing publication missed its scan boundary");
    const auto& stats=rt::Stats(rt::Combat);
    std::ifstream side(Find(root,"NoReturnCoop.combat-history.",true),std::ios::binary);
    const std::string saved((std::istreambuf_iterator<char>(side)),{});
    Check(saved==expected&&!stats.eventLoss&&!stats.lost&&stats.pending==Word(!late)+Word(multiple),"closing companion or pending count");
    const auto& book=*rt::current.load();
    const auto text=rt::Encode(book,7,8,9,10);
    const auto decision=multiple?"\"event\":\"combat failure uncertain\",\"data\":[1,32770,32768,":
        uncertain?"\"event\":\"combat failure uncertain\",\"data\":[1,32769,32768,":
        "\"event\":\"first combat failure\",\"data\":[1,32768,";
    Check(book.decisions.issued==1&&text.find(decision)!=text.npos&&
        (text.find("first combat failure")==text.npos)==uncertain&&
        book.decisions.rows[0].data[uncertain?4:3]==(uncertain?172u:171u),"closing helper identity");
    Check(rt::Save(root/"helper.jsonl",book,7,8,9,10),"save closing helper");
    batch.reset();
    std::cout<<"PASS r810 "<<mode<<" companion and helper "<<(multiple?"candidate=32770 uncertain lowest=32768":
            uncertain?"candidate=32769 uncertain lowest=32768":"first=32768")
        <<" pending="<<stats.pending.load()<<"\n";
}
inline void Boundaries(const fs::path& root,Word excess){
    // Fill the actual data budgets. The next write either fits exactly or
    // crosses by one byte. No producer runs while the closing line is saved.
    auto& combat=rt::Stats(rt::Combat);
    auto& camera=rt::Stats(rt::Camera);
    Check(h::Summary(UINT64_MAX,UINT64_MAX,UINT64_MAX,false,true).size()<=rf::ClosingBytes&&
        c::Summary(UINT64_MAX,UINT64_MAX,UINT64_MAX,UINT64_MAX,UINT64_MAX,true,true).size()<=rf::ClosingBytes,
        "maximum closing line exceeds reservation");
    auto& lane=h::lanes[h::Sound];
    const std::string pad(2048,'a');
    lane.Stage("sound",pad.c_str(),{},"");
    h::Flush(root,false);
    lane.Stage("sound","",{},"");
    auto& e=lane.slots[1].event;
    std::string base;
    h::Encode(base,h::Sound,e);
    const auto goal=rf::Combat-rf::ClosingBytes+excess;
    const std::string fill(goal-combat.retained.load()-base.size(),'b');
    e.fields=fill.c_str();
    h::Flush(root,false);
    const auto gone=combat.evictedUnits.load();
    Check(gone==excess&&(excess||combat.retained==goal),"combat rotation at wrong byte");
    h::Flush(root,true);
    Check(combat.evictedUnits==gone&&combat.retained<=rf::Combat&&!combat.oversize&&!combat.errors,
        "combat close evicted history");
    CheckRows(Find(root,"NoReturnCoop.combat-history."),2,combat,false);

    c::enabled=true;standalone::impact::ring.enabled=true;
    const auto budget=rf::Camera-rf::ClosingBytes+excess;
    c::Event frame{};frame.trigger=true;
    auto push=[&](Word source){
        frame.extra.source=source;
        Check(c::queue.Push(frame,1000),"camera admission");
    };
    do{
        for(unsigned n=0;n<128;++n)push(0);
        c::Flush(root,false);
        Check(camera.retained&&!camera.errors&&camera.retained<budget,"camera fill");
    }while(budget-camera.retained.load()>100000);
    // Use decimal widths in the final partial batch to reach an exact byte.
    const auto remaining=budget-camera.retained.load();
    standalone::TraceText buffer;
    Word n{},extra{};
    for(;;){
        ++n;frame.order=c::queue.head.load()+n;
        c::Encode(buffer,frame);
        const auto length=buffer.text.size()+c::Summary(frame.order,1000,0,0,0,false,false).size();
        Check(length<=remaining&&n<=512,"camera size calculation");
        extra=remaining-length;
        if(extra<=19*n)break;
    }
    for(;n;--n){
        Word value=1;
        for(unsigned k=0;k<19&&extra;++k){value*=10;--extra;}
        push(value);
    }
    c::Flush(root,false);
    const auto removed=camera.evictedUnits.load();
    Check((excess?removed>0:camera.retained==budget&&!removed)&&!extra,"camera rotation at wrong byte");
    c::Flush(root,true);
    Check(camera.evictedUnits==removed&&camera.retained<=rf::Camera&&c::finished&&!camera.errors&&!camera.oversize,
        "camera close evicted history");
    CheckRows(Find(root,"NoReturnCoop.camera-history."),c::queue.head.load(),camera,true);
    std::cout<<"PASS r810 closing reservation excess="<<excess<<" combat evicted="<<gone
        <<" camera evicted="<<removed<<" no closing evictions\n";
}
inline void Traversal(const fs::path& root){
    t::Journal source;
    t::File file;
    auto& stats=rt::Stats(rt::Traversal);
    auto check=[&](Word expected){
        std::ostringstream status;
        const auto& b=*rt::current.load();
        rt::WriteCounters(status,b);
        const auto header=rt::Encode(b,7,8,9,10);
        const auto text=status.str();
        const auto start=text.find("\"traversal\":{");
        const auto lost=text.find("\"lost\":"+std::to_string(expected)+",",start);
        Check(start!=text.npos&&lost<text.find('}',start)&&header.find("\"files\":"+text)!=header.npos&&
            stats.lost==expected&&stats.evictedUnits==0,"traversal status or helper loss");
    };
    source.Session(1,2);
    t::JournalFixture::Miss(source);
    check(1);
    source.Drain([&](Word batch,const auto& data){
        Check(batch==1&&data.missed==1,"missed callback not in journal");
        return false;
    });
    check(1);
    source.NativeEntry(7,9,100);
    source.Session(1,3);
    t::JournalFixture::Miss(source);
    source.Session(1,2);
    t::JournalFixture::Miss(source);
    check(4);
    Word emitted{};
    const auto drain=[&](Word batch,const auto& data){
        Check(batch==++emitted&&data.missed==1&&data.missedEntries==(batch==2)&&data.guest==(batch==3?3u:2u),
            "retry or sealed session changed drops");
        return file.Append(root,7,8,batch,data);
    };
    source.Drain(drain);source.Drain(drain);source.Drain(drain);
    Check(emitted==4&&source.WriteErrors()==1&&source.Batches()==4,"lost traversal batches");
    check(4);
    std::cout<<"PASS r810 traversal missed callbacks, entry, retry and partner changes, journal/status/helper lost=4 evicted=0\n";
}
inline void Run(const fs::path& root,std::string_view mode){
    fs::create_directories(root);
    if(mode=="wrap"||mode=="delayed")Wrap(root,mode=="delayed");
    else if(mode=="closing-late"||mode=="closing-reserved"||mode=="closing-higher"||mode=="closing-multiple")ClosingOrder(root,mode);
    else if(mode=="fit"||mode=="over")Boundaries(root,mode=="over");
    else if(mode=="traversal")Traversal(root);
    else throw std::runtime_error("unknown recorder check");
}
}
