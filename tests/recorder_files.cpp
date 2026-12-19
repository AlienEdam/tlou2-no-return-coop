// Standalone file fixture. Run in an empty scratch directory, then read the
// products with tools/evidence/test_recorder_files.py.
#include "../src/status_requests.hpp"
#include "status_quit.hpp"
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
    assert(j.overrun==13&&j.full==1);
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
static void Exit(unsigned delay,bool slowRecorder){
    q::reported=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    q::drained=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    q::requested=false;
    const auto path="score-"+to_string(delay)+".txt";
    jthread worker([&]{
        q::Completion done;
        standalone::status_writer::Requests<unsigned> reports;
        assert(reports.Start([&](unsigned score){
            Sleep(delay);
            ofstream(path+".tmp")<<score;
            filesystem::rename(path+".tmp",path);
        },[]{},[]{assert(false);}));
        while(!q::requested)Sleep(1);
        reports.Next()=42;reports.Publish();reports.Stop();reports.Stop();
        q::Completion::Reported();
        if(slowRecorder)Sleep(1200);
    });
    const auto begin=GetTickCount64();q::Drain();const auto elapsed=GetTickCount64()-begin;
    int saved{};ifstream(path)>>saved;
    assert(saved==42&&elapsed>=delay&&elapsed<delay+1100);
    if(slowRecorder)assert(WaitForSingleObject(q::drained,0)==WAIT_TIMEOUT&&elapsed>=delay+480);
    worker.join();CloseHandle(q::reported);CloseHandle(q::drained);
    cout<<"PASS r654 report delay "<<delay<<" ms recorder slow "<<slowRecorder<<" wait "<<elapsed<<" ms\n";
}
int main(){
    Files();Exit(999,false);Exit(2233,true);
}
