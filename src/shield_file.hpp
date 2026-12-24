#pragma once
#include "shield_trace.hpp"
#include <deque>
#include <cstring>
#include <filesystem>
#include <map>
#include <thread>

namespace standalone::shield_trace {
constexpr U Limit=12*1024*1024,Magic=0x32444c45494853ULL;
struct Sink {
    HANDLE file=INVALID_HANDLE_VALUE;
    std::deque<Row> history;
    std::map<std::pair<unsigned,U>,Row> last;
    Row seats[2]{},batch[128]{};
    U version{},through{},count{},bytes{},limit=Limit;
    ~Sink(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    void Flush(){
        const auto size=DWORD(count*sizeof(Row));DWORD n{};
        if(count&&(!WriteFile(file,batch,size,&n,nullptr)||n!=size)){
            ioError=ERROR_WRITE_FAULT;
            for(U i=0;i<count;++i)if(batch[i].kind!=Commit&&batch[i].kind!=LossTable){
                Lose(batch[i]);++diskLost;
            }
        }
        bytes+=size;count=0;
    }
    bool closed{},capped{};
    void Append(const Row& r){
        batch[count++]=r;
        if(count==128||r.kind==Commit)Flush();
    }
    bool Space(){
        if(bytes+(count+3)*sizeof(Row)>limit)capped=true;
        return !capped;
    }
    void Checkpoint(bool final){
        if(closed||ioError||(!final&&!Space()))return;
        if(final){
            closed=true;
            if(bytes+(count+2)*sizeof(Row)>limit){ioError=ERROR_DISK_FULL;return;}
            // Two contiguous spans leave kind and scope identifiable by older readers.
            Row table{};table.kind=LossTable;table.scope=Magic;
            U lost[LossTable]{};
            for(unsigned i=1;i<LossTable;++i)lost[i]=lostByKind[i];
            static_assert(sizeof(lost)==10*sizeof(U)+sizeof(table.positions));
            std::memcpy(&table.frame,lost,10*sizeof(U));
            std::memcpy(&table.positions,lost+10,sizeof(table.positions));
            Append(table);
            if(ioError)return;
        }
        Row r{};r.kind=Commit;r.tick=GetTickCount64();r.scope=Magic;r.frame=written;r.actor=dropped;r.peer=invalid;
        r.a=filtered;r.b=gaps;r.c=truncated;r.d=diskLost;r.e=contention;r.f=full;r.g=overflow;
        r.generation=final?2:1;r.flags=final;r.present=capped;Append(r);
        if(capped&&!ioError)ioError=ERROR_DISK_FULL;
    }
    void Save(const Row& r){
        if(ioError||closed||!Space()){Lose(r);++diskLost;return;}
        Append(r);++written;
    }
    void Feed(const Row& r){
        if(ioError||capped){Lose(r);++diskLost;return;}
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
        if(bytes<Limit*9/10&&through&&r.tick<=through){
            for(const auto& prior:history)Save(prior);
            history.clear();Save(r);
        }else if(keep)Save(r);
        else if(bytes>=Limit*9/10)++filtered;
        else if(history.size()<(Detail(r)?12288u:16384u))history.push_back(r);
        else {Lose(r);++overflow;}
    }
};
inline void Serve(std::stop_token stop,const std::filesystem::path& folder,U birth){
    try {
        Sink sink;
        if(!birth){ioError=ERROR_INVALID_DATA;return;}
        const auto path=folder/(L"NoReturnCoop.shield.v2."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(birth)+L".bin");
        sink.file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(sink.file==INVALID_HANDLE_VALUE){ioError=GetLastError();return;}
        sink.Checkpoint(false);enabled=!ioError;
        Row rows[8];U last{};
        for(;;){
            auto& stats=result_trace::Stats(result_trace::Shield);
            stats.retained=sink.bytes;
            stats.lost=dropped.load()+diskLost.load();
            if(result_trace::Expired())return;
            const bool done=stop.stop_requested()||result_trace::Closing()||ioError||sink.capped;
            if(done){enabled=false;while(producers.load()&&!result_trace::Expired())Sleep(1);}
            while(const auto n=queue.Take(rows,8)){
                if(result_trace::Expired())return;
                for(size_t i=0;i<n;++i)sink.Feed(rows[i]);
            }
            if(done){filtered+=sink.history.size();if(!ioError)sink.Checkpoint(true);
                if(!result_trace::Closing()&&!FlushFileBuffers(sink.file))ioError=GetLastError();
                stats.retained=sink.bytes;stats.lost=dropped.load()+diskLost.load();
                if(ioError)stats.Error(ioError.load());
                return;}
            const auto now=GetTickCount64();
            if(now>=last+500){sink.Checkpoint(false);last=now;}
            Sleep(20);
        }
    }catch(...){enabled=false;ioError=ERROR_NOT_ENOUGH_MEMORY;}
}
}
