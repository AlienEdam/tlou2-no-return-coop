// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "camera_history.hpp"
#include <filesystem>
#include <sstream>
#include <locale>

namespace standalone::camera_history {
inline constexpr Id maxBytes=512ull*1024*1024;
inline void Status(std::ostream& out){
    out<<",\"cameraHistory\":{\"enabled\":"<<On()<<",\"capacity\":"<<capacity<<",\"claimed\":"<<queue.head.load()
       <<",\"drained\":"<<queue.tail.load()<<",\"written\":"<<written.load()<<",\"idle\":"<<discarded.load()
       <<",\"overwritten\":0,\"dropped\":"<<queue.drops.load()<<",\"errors\":"<<errors.load()
       <<",\"bytes\":"<<bytes.load()<<",\"capped\":"<<capped.load()<<",\"closed\":"<<finished.load()<<'}';
}
inline void Encode(std::ostream& o,const Event& e){
    const auto& r=e.row;const auto& d=e.extra;
    o<<'['<<e.order<<','<<e.at<<','<<e.lost<<",\""<<names[unsigned(e.kind)]<<"\","<<e.trigger<<','<<e.contact<<','<<e.release<<',';
    impact::EncodeRow(o,r);
    o<<",["<<d.source<<','<<d.line<<','<<d.descriptor<<','<<d.blend<<','<<d.start<<','<<d.returned<<','<<d.controllerLife
     <<','<<d.table<<','<<d.pending<<','<<d.sourceLine<<','<<d.sourceFunction<<','<<d.director<<','<<d.managerLife
     <<','<<d.slot<<','<<d.revision<<','<<d.overrideView<<','<<d.pad<<','<<d.input<<','<<d.flags<<','<<d.arrival;
    const auto vector=[&](const auto& a){
        o<<",[";bool sep=false;
        for(auto v:a){if(sep)o<<',';sep=true;o<<std::bit_cast<unsigned>(v);}
        o<<']';
    };
    vector(d.forward);vector(d.local);vector(d.partner);vector(d.axes);vector(d.blendWords);
    o<<"]]\n";
}
// Rows are stored once. Windows may overlap, even across batch boundaries.
// The decoder indexes the original ordered stream by room, route and episode.
struct Span {
    Id through{},last{},openScope{},openEpisode{},openAt{};
    void Visit(const Event& e){
        last=(std::max)(last,e.at);
        if(e.kind==Kind::Wire){
            if(!e.release){openScope=e.row.scope;openEpisode=e.row.episode;openAt=last;}
            else if(openScope==e.row.scope&&openEpisode==e.row.episode)openEpisode=0;
        }
        if(e.kind==Kind::Handback&&e.row.scope==openScope&&e.row.episode==openEpisode)openEpisode=0;
        if(openEpisode&&e.row.scope&&e.row.scope!=openScope)openEpisode=0;
        // Missing END never closes a window as complete. Live samples
        // continue extending the tail independently of the wire timeout.
        if(openEpisode&&last-openAt>30000)openEpisode=0;
        if(e.trigger||openEpisode)through=(std::max)(through,last+1500);
    }
};
// Scan only as far as the contiguous prefix. Never infer a quiet half second
// from wall time while an earlier sample may still be under construction.
template<unsigned N,class Write>
inline bool Drain(Queue<N>& q,Span& state,bool ending,Write write){
    const auto first=q.tail.load(),head=q.head.load();
    Id stop=first;
    while(stop<head&&q.Get(stop))++stop;
    Id upcoming=first;
    auto span=state;
    auto batch=first;
    Id saved{},idle{};
    std::ostringstream out;out.imbue(std::locale::classic());
    auto commit=[&](Id end){
        if(saved&&!write(out.str(),end,span.last))return false;
        q.Commit(end);state=span;written+=saved;discarded+=idle;
        saved=idle=0;batch=end;out.str("");return true;
    };
    for(Id i=first;i<stop;++i){
        const auto& e=*q.Get(i);
        if(upcoming<i)upcoming=i;
        while(upcoming<stop&&!q.Get(upcoming)->trigger)++upcoming;
        const bool pre=upcoming<stop&&q.Get(upcoming)->at<=e.at+500;
        if(!pre&&e.at>span.through&&upcoming==stop&&!ending&&q.Get(stop-1)->at<=e.at+500)break;
        span.Visit(e);
        if(pre||e.at<=span.through){Encode(out,e);++saved;}else ++idle;
        if(i+1-batch>=512&&!commit(i+1))return false;
    }
    return commit(batch+saved+idle);
}
inline void Flush(const std::filesystem::path& folder,bool ending){
    if(!On()||finished.load()||capped.load())return;
    static std::filesystem::path path;
    static Span span;
    static bool stopped{};
    if(stopped)return;
    if(ending)Close();
    try{
        if(!queue.head.load()&&!queue.drops.load())return;
        if(path.empty())path=folder/(L"NoReturnStandalone.camera-history.v1."+std::to_wstring(GetCurrentProcessId())+
                                      L"."+std::to_wstring(GetTickCount64())+L".jsonl");
        struct File {HANDLE h=INVALID_HANDLE_VALUE;~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} file;
        const auto store=[&](std::string text,Id end,Id at,bool final){
            if(file.h==INVALID_HANDLE_VALUE){
                file.h=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,
                    bytes.load()?OPEN_EXISTING:CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
                if(file.h==INVALID_HANDLE_VALUE){++errors;return false;}
            }
            if(!bytes.load())text=std::string("{\"schema\":1,\"leadMs\":500,\"tailMs\":1500,\"row\":\"order at dropped kind trigger contact release impact detail\",\"impact\":\"")+
                impact::fields+"\",\"detail\":\"source line descriptor blend start returned controllerLife table pending sourceLine sourceFunction director managerLife slot revision overrideView pad input flags arrival forwardBits localBits partnerBits axesBits blendWords\"}\n"+text;
            const bool closed=final&&!queue.active.load()&&queue.head.load()==end;
            text+="{\"through\":"+std::to_string(end)+",\"at\":"+std::to_string(at)+",\"lost\":"+std::to_string(queue.drops.load())+
                ",\"overwritten\":0,\"errors\":"+std::to_string(errors.load())+",\"ending\":"+std::to_string(closed)+
                ",\"incomplete\":"+std::to_string(final&&(!closed||queue.drops.load()!=0||errors.load()!=0))+"}\n";
            const bool full=bytes.load()+text.size()+64>maxBytes;
            if(full){++capped;text="{\"capped\":true,\"ending\":0,\"incomplete\":1}\n";}
            DWORD n{};
            if(!WriteFile(file.h,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)||n!=text.size()){
                ++errors;stopped=true;return false;
            }
            bytes+=n;if(closed&&!full)finished=1;return !full;
        };
        if(!Drain(queue,span,ending,[&](const auto& text,Id end,Id at){return store(text,end,at,false);}))return;
        if(ending&&(bytes.load()||queue.drops.load()||queue.active.load()||queue.head.load()!=queue.tail.load()))
            store("",queue.tail.load(),span.last,true);
    }catch(...){++errors;}
}
}
