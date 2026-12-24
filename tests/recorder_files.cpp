// Standalone file fixture. Run in an empty scratch directory, then read the
// products with tools/evidence/test_recorder_files.py.
#include "../src/status_requests.hpp"
#include "status_quit.hpp"
#include "result_trace_file.hpp"
#include "recent_file.hpp"
#include "combat_history_writer.hpp"
#include "shield_file.hpp"
#include "rescue_alignment_file.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
namespace a=standalone::rescue_alignment;
namespace s=standalone::shield_trace;
namespace q=standalone::status_quit;
using namespace std;
static void Files(){
    auto& j=a::journal;
    j.scene.key={1,2,3,4,5,6};j.scene.link={11,22,33};j.scene.seen=5000;
    a::File f;
    unsigned order{};
    auto put=[&](const char* name,unsigned tick,bool press=false){
        a::Row r(name,1);r.utc=1;r.tick=tick;r.order=++order;
        if(r.Is("asked"))r.op=13;
        if(press){r.key=j.scene.key;r.press=order;r.flags=a::Critical;}
        j.Process({r,j.Stamp(),0,press?2000u:0u});
    };
    put("draw",100);
    for(unsigned i=1;i<6144;++i)put("draw",1800);
    put("asked",1801);put("body",1802);
    assert(j.history->head==1&&j.history->size==6145);
    put("press",1803,true);
    f.Drain(j,".");
    assert(f.rows==6146);
    j.active=0;j.scene.seen=5000;
    for(unsigned i=0;i<8192+13;++i)put("body",5000);
    put("press",5001,true);
    for(unsigned i=1;i<14884;++i)put("draw",5002);
    put("draw",5002);
    j.Append(a::Row("helper root",0));
    for(int i=0;i<2;++i)j.Append(a::Row("helper begin",0));
    for(int i=0;i<3;++i)j.Append(a::Row("helper dispatch",0));
    j.Append(a::Row("unknown",0));
    assert(j.overrun==13&&j.full==8);
    f.Drain(j,".");
    assert(f.rows==6146+23076);
    put("body",5003);
    j.Stop();f.Drain(j,".");
    const auto pos=f.at;f.Drain(j,".");
    assert(f.closed&&pos==f.at&&f.rows==6146+23076+1&&!a::File::headerErrors);
    cout<<"PASS r654 real file with head 1, wrap, 23076 rows, subsequent commit and one final footer\n";
    s::Sink sink;
    sink.file=CreateFileW(L"shield.bin",GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
    assert(sink.file!=INVALID_HANDLE_VALUE);
    sink.limit=4*sizeof(s::Row);
    sink.Checkpoint(false);s::enabled=true;s::scope=7;
    s::Row row{};row.tick=1;
    s::queue.busy.test_and_set();
    s::Put(row,s::Physical);s::Put(row,s::Victim);s::Put(row,s::Victim);
    s::queue.busy.clear();
    struct Target { unsigned hostId=62,guestId=51,spawner=8,occurrence=1; };
    s::Death(Target{},0,4,1,7);s::Death(Target{},7,4,1,8);s::Death(Target{},7,4,1,7);
    assert(s::queue.Take(&row,1)==1&&row.kind==s::ConfirmedDeath&&row.a==7&&row.generation==4);
    sink.Feed(row);row.kind=s::Stage;sink.Save(row);sink.Checkpoint(true);sink.Checkpoint(true);
    assert(sink.bytes==sink.limit&&s::diskLost==1&&s::dropped==3);
    cout<<"PASS r654 shield contention, cap, numbered death and one final footer\n";
}
// Arm the same path as NetworkLoop on private slots. The exit target only
// records a return, so the fixture can inspect the wait and join its writer.
static void WINAPI StubExit(UINT){}
static void Exit(unsigned delay,bool slowRecorder,bool periodic,bool alignment,bool shield){
    void* exitSlot=reinterpret_cast<void*>(&ExitProcess);
    void* terminateSlot=reinterpret_cast<void*>(&TerminateProcess);
    q::requested=false;
    standalone::result_trace::deadline=0;
    const auto path="score-"+to_string(delay)+".txt";
    atomic<bool> ready{},finish{},entered{};
    jthread worker([&]{
        assert(q::Arm(&exitSlot,&terminateSlot,periodic,alignment,shield));
        q::originalExit=&StubExit;
        q::Completion done;
        standalone::status_writer::Requests<unsigned> reports;
        assert(reports.Start([&](unsigned score){
            entered=true;
            while(!finish)Sleep(1);
            Sleep(delay);
            ofstream(path+".tmp")<<score;
            filesystem::rename(path+".tmp",path);
        },[]{},[]{assert(false);}));
        if(periodic){
            reports.Next()=42;reports.Publish();
            while(!entered)Sleep(1);
        }
        ready=true;
        while(!finish)Sleep(1);
        if(!periodic){
            // A consumer that first wakes after expiry must skip the build.
            while(!standalone::result_trace::Expired())Sleep(1);
            reports.Next()=42;reports.Publish();
        }
        reports.Stop();reports.Stop();
        q::Completion::Reported();
        if(slowRecorder)Sleep(1200);
    });
    while(!ready)Sleep(1);
    assert(exitSlot==reinterpret_cast<void*>(&q::BeforeExit)&&q::originalExit==&StubExit);
    const auto begin=GetTickCount64();
    q::BeforeExit(0);
    const auto elapsed=GetTickCount64()-begin;
    assert(q::requested&&elapsed<100&&WaitForSingleObject(q::drained,0)==WAIT_TIMEOUT);
    finish=true;
    worker.join();CloseHandle(q::reported);CloseHandle(q::drained);
    if(periodic){
        int saved{};ifstream(path)>>saved;
        assert(entered&&saved==42);
    }else assert(!entered&&!filesystem::exists(path));
    cout<<"PASS exit periodic "<<periodic<<" alignment "<<alignment<<" shield "<<shield
        <<" report delay "<<delay<<" ms recorder slow "<<slowRecorder<<" wait "<<elapsed<<" ms\n";
}
static void Bounded(){
    namespace rt=standalone::result_trace;
    rt::deadline=0;
    auto book=make_unique<rt::Book>();
    auto* previous=rt::current.exchange(book.get());
    auto& stats=rt::Stats(rt::Motion);
    standalone::recent_file::Window file(64,stats);
    const string header="header\n";
    for(unsigned i=1;i<=200;++i){
        string line="batch "+to_string(i)+"\n";
        assert(file.Append(L"recent.jsonl",line,1,header));
        assert(file.Size()==filesystem::file_size("recent.jsonl")&&file.Size()<=64);
    }
    assert(file.Append(L"recent.jsonl",string(65,'x'),1,header)&&stats.oversize==1);
    assert(file.Append(L"recent.jsonl","batch 201\n",1,header));
    {
        ifstream input("recent.jsonl");
        string tag;input>>tag;
        assert(tag=="header");
        unsigned n{},last=static_cast<unsigned>(stats.evictedUnits.load());
        while(input>>tag>>n){assert(tag=="batch"&&n==last+1);last=n;}
        assert(last==201&&stats.evictedBytes>1000);
    }
    // A blocked replacement must leave the old window and its counters intact.
    const auto size=file.Size(),discarded=stats.evictedUnits.load();
    {ofstream temp("recent.jsonl.rotate");temp<<"older";}
    assert(!file.Append(L"recent.jsonl",string(55,'x'),1,header)&&file.Size()==size&&
           discarded==stats.evictedUnits&&filesystem::file_size("recent.jsonl.rotate")==5);
    rt::Decision("first refusal",{6,3,6});
    for(unsigned n=0;n<1024;++n)rt::Result("page",{6,n});
    rt::Exit("forward TerminateProcess",{1});
    book->results.rows[4].order=(rt::Word{1}<<63)|1025;
    const auto text=rt::Encode(*book,123,456,789,790);
    assert(text.find("first refusal")!=string::npos&&text.find("forward TerminateProcess")!=string::npos&&
        text.find("\"saved\":511,\"lost\":513")!=string::npos);
    assert(rt::Save("results.jsonl",*book,123,456,789,790));
    cout<<"PASS r810 whole batches, oversize, failed replacement, persistent first refusal, interrupted row and independent exit lane\n";
    struct Owner {atomic<bool> entered{},release{},finished{};};
    auto state=make_shared<Owner>();
    {
        standalone::status_writer::Requests<unsigned> reports;
        assert(reports.Start([state](unsigned){
            state->entered=true;
            while(!state->release)Sleep(1);
            state->finished=true;
        },[]{},[]{assert(false);}));
        reports.Publish();
        while(!state->entered)Sleep(1);
        auto start=GetTickCount64();q::Request();
        auto until=rt::deadline.load();
        q::Request();
        assert(until==rt::deadline&&rt::Closing()&&!standalone::combat_history::On());
        assert(!reports.Stop(true));
        const auto elapsed=GetTickCount64()-start;
        assert(rt::Expired()&&elapsed<750&&!state->finished);
        cout<<"PASS r810 stalled writer bounded to one deadline, elapsed "<<elapsed<<" ms\n";
    }
    state->release=true;
    while(!state->finished)Sleep(1);
    rt::current=previous;rt::deadline=0;q::requested=false;
}
int main(){
    Bounded();
    Files();
    Exit(999,false,false,false,false);
    Exit(2233,true,false,true,true);
    Exit(900,false,true,false,false);
    Exit(2234,false,true,true,false);
    Exit(250,true,true,false,true);
    Exit(300,true,true,true,true);
}
