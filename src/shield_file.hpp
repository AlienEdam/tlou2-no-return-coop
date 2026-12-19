#pragma once
#include "shield_trace.hpp"
#include <deque>
#include <cstring>
#include <filesystem>
#include <map>
#include <thread>

namespace standalone::shield_trace {
constexpr U Limit=64000000,Magic=0x32444c45494853ULL;
struct Sink {
    HANDLE file=INVALID_HANDLE_VALUE;
    std::deque<Row> history;
    std::map<std::pair<unsigned,U>,Row> last;
    Row seats[2]{},batch[128]{};
    U version{},through{},count{},bytes{},limit=Limit;
    ~Sink(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    void Flush(){
        const auto size=DWORD(count*sizeof(Row));DWORD n{};
        if(count&&(!WriteFile(file,batch,size,&n,nullptr)||n!=size)){ioError=ERROR_WRITE_FAULT;diskLost+=count;}
        bytes+=size;count=0;
    }
    bool closed{};
    bool Append(const Row& r){
        const bool checkpoint=r.kind==Commit,final=checkpoint&&r.flags;
        if(ioError||closed){if(!checkpoint)++diskLost;return false;}
        // Every nonfinal row reserves one complete final checkpoint, even on idle timers.
        if(bytes+(count+(final?1:2))*sizeof(Row)>limit){
            if(!checkpoint)++diskLost;
            if(!final)Checkpoint(true);
            if(!ioError)ioError=ERROR_DISK_FULL;
            return false;
        }
        closed=final;
        batch[count++]=r;
        if(count==128||checkpoint)Flush();
        return true;
    }
    void Checkpoint(bool final){
        Row r{};r.kind=Commit;r.tick=GetTickCount64();r.scope=Magic;r.frame=written;r.actor=dropped;r.peer=invalid;
        r.a=filtered;r.b=gaps;r.c=truncated;r.d=diskLost;r.e=contention;r.f=full;r.g=overflow;r.generation=1;r.flags=final;Append(r);
    }
    void Save(const Row& r){
        if(Append(r))++written;
    }
    void Feed(const Row& r){
        if(ioError){++diskLost;return;}
        if(version!=r.scope){version=r.scope;through=0;last.clear();seats[0]=seats[1]={};filtered+=history.size();history.clear();}
        while(!history.empty()&&history.front().tick+2000<r.tick){history.pop_front();++filtered;}
        if(r.kind==Player)seats[r.flags&1]=r;
        bool trigger=r.kind==Stage||(r.kind==Physical&&(r.flags&3)==Yes);
        if(r.kind==Victim){
            trigger=(r.flags&256)||(r.flags&3)==Yes||((r.flags>>2)&3)==Yes;
            for(const auto& seat:seats)if(seat.tick+250>=r.tick)
                for(unsigned i:{0u,1u})for(unsigned j:{0u,1u})if((seat.present>>i&1)&&(r.present>>j&1)){
                    const auto& p=seat.positions[i];const auto& q=r.positions[j];
                    const float x=p[0]-q[0],y=p[1]-q[1],z=p[2]-q[2];
                    if(x*x+y*y+z*z<=4)trigger=true;
                }
        }
        if(trigger)through=r.tick+8000;
        // Keep edges immediately. Backfill only rows not already on disk.
        bool keep=r.kind>=Contact||r.kind==Stage||r.kind==Gun||(r.kind==Returned&&r.c);
        if(r.kind<=Player||r.kind==Owner||r.kind==Received){
            if(last.size()>512)last.clear();
            auto& old=last[{r.kind,r.kind==Victim?r.actor:r.kind==Player?r.flags&1:0}];
            keep=!old.tick||r.tick>=old.tick+1000||old.flags!=r.flags||old.generation!=r.generation||
                (r.kind<=Player&&(r.a!=old.a||r.b!=old.b||r.actor!=old.actor))||
                (r.kind==Physical&&(r.c!=old.c||r.d!=old.d||r.e!=old.e||r.f!=old.f||r.g!=old.g||
                    std::memcmp(&r.positions,&old.positions,sizeof r.positions)))||
                (r.kind==Room&&(r.e!=old.e||r.f!=old.f||r.g!=old.g||r.peer!=old.peer))||
                (r.kind>=Owner&&r.a!=old.a&&r.a%16==0);
            if(keep)old=r;
        }
        if(bytes<60000000&&through&&r.tick<=through){
            for(const auto& prior:history)Save(prior);
            history.clear();Save(r);
        }else if(keep)Save(r);
        else if(bytes>=60000000)++filtered;
        else if(history.size()<(Detail(r)?12288u:16384u))history.push_back(r);
        else ++overflow;
    }
};
inline void Serve(std::stop_token stop,const std::filesystem::path& folder,U birth){
    try {
        Sink sink;
        if(!birth){ioError=ERROR_INVALID_DATA;return;}
        const auto path=folder/(L"NoReturnStandalone.shield.v2."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(birth)+L".bin");
        sink.file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(sink.file==INVALID_HANDLE_VALUE){ioError=GetLastError();return;}
        sink.Checkpoint(false);enabled=!ioError;
        Row rows[8];U last{};
        for(;;){
            const bool done=stop.stop_requested()||ioError;
            if(done){enabled=false;while(producers.load())Sleep(1);}
            while(const auto n=queue.Take(rows,8))for(size_t i=0;i<n;++i)sink.Feed(rows[i]);
            if(done){filtered+=sink.history.size();if(!ioError)sink.Checkpoint(true);
                if(!FlushFileBuffers(sink.file))ioError=GetLastError();
                return;}
            const auto now=GetTickCount64();
            if(now>=last+500){sink.Checkpoint(false);last=now;}
            Sleep(20);
        }
    }catch(...){enabled=false;ioError=ERROR_NOT_ENOUGH_MEMORY;}
}
}
