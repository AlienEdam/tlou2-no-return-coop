// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "recent_file.hpp"
#include "trace_text.hpp"
#include "camera_history.hpp"
#include <cmath>
#include <deque>
#include <filesystem>
#include <ostream>

namespace standalone::camera_history {
inline constexpr Id maxBytes=recent_file::Camera;
inline void Status(std::ostream& out){
    out<<",\"cameraHistory\":{\"enabled\":"<<On()<<",\"capacity\":"<<capacity<<",\"claimed\":"<<queue.head.load()
       <<",\"drained\":"<<queue.tail.load()<<",\"written\":"<<written.load()<<",\"idle\":"<<discarded.load()
       <<",\"overwritten\":"<<result_trace::Stats(result_trace::Camera).evictedUnits<<",\"dropped\":"<<queue.drops.load()<<",\"errors\":"<<errors.load()
       <<",\"bytes\":"<<bytes.load()<<",\"capped\":"<<capped.load()<<",\"closed\":"<<finished.load()<<'}';
}
inline void Encode(auto& o,const Event& e){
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
// The rolling window can lose a whole encounter. Keep the rows around a sudden
// view change in a file that never rotates. Runs on the file worker only.
struct Jumps {
    static constexpr Id nearMs=250,gapMs=250;
    static constexpr float cutMetres=2.5f,awayMetres=8.f;
    std::deque<Event> recent;
    Event prior{};
    bool known{};
    Id seen{},until{};
    unsigned rows{},count{};
    std::string text;
    static float Distance(const std::array<float,3>& a,const std::array<float,3>& b){
        return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
    }
    static float FromLocal(const Event& e){return e.extra.flags&2?Distance(e.row.after.position,e.extra.local):-1.f;}
    static float FromPartner(const Event& e){return e.extra.flags&4?Distance(e.row.after.position,e.extra.partner):-1.f;}
    // Whole centimetres. -1 means the player was not located.
    static long long Cm(float metres){return metres<0?-1:std::isfinite(metres)&&metres<1e6f?std::llround(metres*100.f):-2;}
    static bool Changed(const Event& a,const Event& b){
        if(!a.row.scope||a.row.scope!=b.row.scope||b.row.tick<a.row.tick||b.row.tick-a.row.tick>gapMs)return false;
        if(Distance(a.row.after.position,b.row.after.position)>cutMetres)return true;
        const auto was=FromLocal(a),now=FromLocal(b);
        return was>=0&&was<=awayMetres&&now>awayMetres;
    }
    void Put(const Event& e){TraceText o;Encode(o,e);text+=o.text;++rows;}
    void Visit(const Event& e){
        // A failed window write offers the same rows again.
        if(e.order<=seen)return;
        seen=e.order;
        while(!recent.empty()&&recent.front().at+nearMs<e.at)recent.pop_front();
        if(e.kind==Kind::Shown&&e.row.known){
            if(known&&Changed(prior,e)){
                ++count;++rows;
                TraceText o;
                o<<"{\"jump\":"<<e.order<<",\"at\":"<<e.at<<",\"previousAt\":"<<prior.at<<",\"cm\":"
                 <<Cm(Distance(prior.row.after.position,e.row.after.position))<<",\"fromLocalBeforeCm\":"<<Cm(FromLocal(prior))
                 <<",\"fromLocalCm\":"<<Cm(FromLocal(e))<<",\"fromPartnerCm\":"<<Cm(FromPartner(e))
                 <<",\"copiedView\":"<<(e.extra.flags&1)<<"}\n";
                text+=o.text;
                for(const auto& row:recent)Put(row);
                recent.clear();until=e.at+nearMs;
            }
            prior=e;known=true;
        }
        if(until&&e.at<=until)Put(e);else recent.push_back(e);
    }
};
// Scan only as far as the contiguous prefix. Never infer a quiet half second
// from wall time while an earlier sample may still be under construction.
template<unsigned N,class Write>
inline bool Drain(Queue<N>& q,Span& state,bool ending,Write write,Jumps* jumps=nullptr){
    const auto first=q.tail.load(),head=q.head.load();
    Id stop=first;
    while(stop<head&&q.Get(stop))++stop;
    Id upcoming=first;
    auto span=state;
    auto batch=first;
    Id saved{},idle{};
    TraceText out;
    auto commit=[&](Id end){
        if(saved&&!write(out.text,end,span.last))return false;
        q.Commit(end);state=span;written+=saved;discarded+=idle;
        saved=idle=0;batch=end;out.text.clear();return true;
    };
    for(Id i=first;i<stop;++i){
        const auto& e=*q.Get(i);
        if(upcoming<i)upcoming=i;
        while(upcoming<stop&&!q.Get(upcoming)->trigger)++upcoming;
        const bool pre=upcoming<stop&&q.Get(upcoming)->at<=e.at+500;
        if(!pre&&e.at>span.through&&upcoming==stop&&!ending&&q.Get(stop-1)->at<=e.at+500)break;
        span.Visit(e);
        if(jumps)jumps->Visit(e);
        if(pre||e.at<=span.through){Encode(out,e);++saved;}else ++idle;
        if(i+1-batch>=512&&!commit(i+1))return false;
    }
    return commit(batch+saved+idle);
}
inline std::string Summary(Id end,Id at,Id lost,Id overwritten,Id failures,bool closed,bool incomplete){
    return "{\"through\":"+std::to_string(end)+",\"at\":"+std::to_string(at)+",\"lost\":"+std::to_string(lost)+
        ",\"overwritten\":"+std::to_string(overwritten)+",\"errors\":"+std::to_string(failures)+
        ",\"ending\":"+std::to_string(closed)+",\"incomplete\":"+std::to_string(incomplete)+"}\n";
}
inline void Flush(const std::filesystem::path& folder,bool ending){
    if(!On()||finished.load()||capped.load())return;
    static std::filesystem::path path;
    static Span span;
    if(ending)Close();
    try{
        if(!queue.head.load()&&!queue.drops.load())return;
        if(path.empty())path=folder/(L"NoReturnCoop.camera-history.v1."+std::to_wstring(GetCurrentProcessId())+
                                      L"."+std::to_wstring(GetTickCount64())+L".jsonl");
        auto& stats=result_trace::Stats(result_trace::Camera);
        static recent_file::Window window(maxBytes,stats,recent_file::ClosingBytes);
        stats.lost=queue.drops.load();
        const auto store=[&](std::string& text,Id end,Id at,bool final){
            const auto header=std::string("{\"schema\":1,\"leadMs\":500,\"tailMs\":1500,\"row\":\"order at dropped kind trigger contact release impact detail\",\"impact\":\"")+
                impact::fields+"\",\"detail\":\"source line descriptor blend start returned controllerLife table pending sourceLine sourceFunction director managerLife slot revision overrideView pad input flags arrival forwardBits localBits partnerBits axesBits blendWords\"}\n";
            const bool closed=final&&!queue.active.load()&&queue.head.load()==end;
            const auto lost=queue.drops.load(),evicted=stats.evictedUnits.load(),failures=errors.load();
            const auto line=Summary(end,at,lost,evicted,failures,closed,
                final&&(!closed||lost||failures||evicted||stats.oversize.load()));
            if(final){
                stats.lost=lost;
                if(!window.Summary(path,line,header,true)){++errors;return false;}
            }else{
                const auto units=std::count(text.begin(),text.end(),'\n');
                text+=line;
                if(!window.Append(path,text,static_cast<Id>(units),header)){++errors;return false;}
            }
            stats.pending=queue.head.load()-end;
            bytes=window.Size();if(closed)finished=1;return true;
        };
        static Jumps jumps;
        static recent_file::Events events;
        const bool drained=Drain(queue,span,ending,[&](auto& text,Id end,Id at){return store(text,end,at,false);},&jumps);
        if(!jumps.text.empty()){
            auto extra=path;extra.replace_extension(L".events.jsonl");
            events.Append(extra,jumps.text,recent_file::CameraEvents,stats,jumps.rows);
            jumps.text.clear();jumps.rows=0;
        }
        if(!drained)return;
        if(ending&&(bytes.load()||queue.drops.load()||queue.active.load()||queue.head.load()!=queue.tail.load())){
            std::string tail;
            store(tail,queue.tail.load(),span.last,true);
        }
    }catch(...){++errors;}
}
}
