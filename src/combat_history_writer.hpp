// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "recent_file.hpp"
#include "combat_history.hpp"
#include <charconv>
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

namespace standalone::combat_history {
inline std::atomic<Id> bytes{},errors{},capped{};
inline constexpr Id fileLimit=recent_file::Combat;
inline void Number(std::string& s,Id n){
    char digits[24];auto end=std::to_chars(digits,digits+sizeof digits,n).ptr;
    s.append(digits,end);
}
inline void Encode(std::string& s,unsigned group,const Event& e){
    s+="[";
    for(auto n:{e.order,e.tick,e.counter,Id(e.thread)}){Number(s,n);s+=',';}
    for(auto text:{labels[group],e.name,e.reason,e.fields}){
        s+='"';for(auto p=text;*p;++p){if(*p=='"'||*p=='\\')s+='\\';s+=*p;}s+="\",";
    }
    s+="[";
    for(unsigned i=0;i<e.size;++i){if(i)s+=',';Number(s,e.data[i]);}
    s+="]]\n";
}
inline void Status(std::ostream& out){
    out<<"{\"enabled\":"<<On()<<",\"bytes\":"<<bytes.load()<<",\"errors\":"<<errors.load()
       <<",\"capped\":"<<capped.load()<<",\"batchFailures\":"<<failedBatch.load();
    for(unsigned i=0;i<Count;++i){
        auto& lane=lanes[i];
        out<<",\""<<labels[i]<<"\":["<<lane.claimed.load()<<','<<lane.written.load()<<','<<lane.lost.load()<<']';
    }
    out<<'}';
}
// An incomplete batch is reported, never waited for on the exit thread.
inline void CloseAdmission(){
    Id open{};
    closeDeadline.compare_exchange_strong(open,GetTickCount64()+100);
}
// Take the minimum across chunks and drains. Every producer reserves a
// cell before taking an order. Once a full scan has seen no reserved cells,
// no later publication can precede a candidate at or below the scan fence.
struct FirstFailure {
    Event earliest{};
    bool saved{};
    void Consider(unsigned group,const Event& e){
        if(saved||(earliest.order&&earliest.order<=e.order))return;
        if(*e.reason||(group==Sound&&e.size>=17&&std::string_view(e.name)=="stock spawn"&&e.data[14]&&!e.data[16]))
            earliest=e;
    }
    void Publish(unsigned group,Id fence,bool reserved,bool ending,std::string& important){
        if(saved||!earliest.order)return;
        Id unresolved=UINT64_MAX;
        if(reserved||earliest.order>fence){
            if(!ending)return;
            // Recheck after the last disk write. No producer can take a new
            // order below our candidate. Never read a reserved event.
            const auto& lane=lanes[group];
            std::vector<std::pair<Id,const Cell*>> pendingCells;
            for(unsigned j=0;j<lane.capacity;++j){
                const auto& c=lane.slots[j];
                const auto state=c.state.load(std::memory_order_acquire);
                if(state==Cell::Committed)Consider(group,c.event);
                if(state==Cell::Reserved){
                    const auto order=c.reservedOrder.load(std::memory_order_acquire);
                    if(order<earliest.order)pendingCells.emplace_back(order,&c);
                }
            }
            // Check the deciding slot last, even if it was at the start of the ring.
            std::sort(pendingCells.begin(),pendingCells.end(),[](auto a,auto b){return a.first<b.first;});
            for(auto [order,cell]:pendingCells){
                if(order>=earliest.order)break;
                if(cell->state.load(std::memory_order_acquire)!=Cell::Committed){unresolved=order;break;}
                Consider(group,cell->event);
            }
        }
        const auto& e=earliest;
        auto field=[&](unsigned index){return index<e.size?e.data[index]:0;};
        if(unresolved<e.order){
            important+="{\"firstFailure\":\"uncertain\",\"lowestUnresolvedOrder\":"+std::to_string(unresolved)+",\"candidate\":";
            Encode(important,group,e);
            important.back()='}';important+='\n';
            result_trace::Decision("combat failure uncertain",{group,e.order,unresolved,e.tick,field(0),field(1),field(2),field(3)});
        }else{
            if(group==Sound)Encode(important,group,e);
            result_trace::Decision("first combat failure",{group,e.order,e.tick,field(0),field(1),field(2),field(3)});
        }
        saved=true;
    }
};
inline std::string Summary(Id current,Id lost,Id evicted,bool ending,bool incomplete){
    std::string line="{\"evicted\":"+std::to_string(evicted)+",\"through\":"+std::to_string(current)+
        ",\"lost\":"+std::to_string(lost)+",\"ending\":"+std::to_string(ending&&!incomplete);
    if(incomplete)line+=",\"incomplete\":true";
    return line+"}\n";
}
// Called exclusively by the existing background file worker. No launch ever
// truncates a previous file. No recycled queue slot until WriteFile succeeds.
inline void Flush(const std::filesystem::path& folder,bool ending,void (*beforeRecheck)(unsigned)=nullptr){
    static std::filesystem::path path;
    static Id previous{},lastLost{};
    static bool stopped{};
    auto& stats=result_trace::Stats(result_trace::Combat);
    static recent_file::Window window(fileLimit,stats,recent_file::ClosingBytes);
    static recent_file::Events events;
    static std::array<FirstFailure,Count> firstFailure{};
    if(stopped)return;
    bool incomplete=false;
    if(ending){
        CloseAdmission();
        while(active.load()&&!result_trace::Expired()&&GetTickCount64()<closeDeadline.load())Sleep(1);
        incomplete=active.load()!=0;
    }
    try{
        Id lost=failedBatch.load();
        for(auto& lane:lanes)lost+=lane.lost.load();
        stats.lost=lost;
        const auto current=sequence.load();
        bool empty=true;
        for(auto& lane:lanes)empty&=lane.claimed.load()==lane.written.load()+lane.lost.load();
        if(!current&&!lost&&!incomplete)return;
        if(!ending&&empty&&previous==current&&lastLost==lost)return;
        if(path.empty())path=folder/(L"NoReturnCoop.combat-history.v1."+std::to_wstring(GetCurrentProcessId())+
                                     L"."+std::to_wstring(GetTickCount64())+L".jsonl");
        LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
        const auto header="{\"schema\":1,\"pid\":"+std::to_string(GetCurrentProcessId())+",\"frequency\":"+
            std::to_string(f.QuadPart)+",\"row\":\"order tick qpc thread group event reason fields values\"}\n";
        std::string text,important;text.reserve(512*1024);
        auto write=[&](unsigned units){
            if(!window.Append(path,text,units,header)){++errors;return false;}
            bytes=window.Size();text.clear();return true;
        };
        auto extra=path;extra.replace_extension(L".events.jsonl");
        for(unsigned i=0;i<Count;++i){
            auto& lane=lanes[i];
            bool reserved=false;
            std::array<Cell*,1024> chunk;
            unsigned count{};
            auto commit=[&]{
                if(!write(count))return false;
                // Keep original order, call, packet and token identities. Only
                // routine sound traffic competes for the rolling window alone.
                unsigned kept{};
                for(unsigned j=0;j<count;++j){
                    const auto& e=chunk[j]->event;
                    firstFailure[i].Consider(i,e);
                    if(i!=Sound){Encode(important,i,e);++kept;}
                    chunk[j]->Release();
                }
                if(kept){
                    events.Append(extra,important,recent_file::CombatEvents,stats,kept);
                    important.clear();
                }
                lane.written+=count;count=0;return true;
            };
            auto scan=[&]{
                reserved=false;
                for(unsigned j=0;j<lane.capacity;++j){
                    auto& c=lane.slots[j];
                    const auto state=c.state.load(std::memory_order_acquire);
                    if(state==Cell::Reserved)reserved=true;
                    if(state!=Cell::Committed)continue;
                    Encode(text,i,c.event);chunk[count++]=&c;
                    if(count==chunk.size()&&!commit())return false;
                }
                return !count||commit();
            };
            if(!scan())return;
            if(ending&&reserved){
                if(beforeRecheck)beforeRecheck(i);
                if(!scan())return;
            }
            firstFailure[i].Publish(i,current,reserved,ending,important);
            if(!important.empty()){
                events.Append(extra,important,recent_file::CombatEvents,stats,1);
                important.clear();
            }
        }
        if(ending){
            Id written{};
            for(auto& lane:lanes){
                written+=lane.written.load();
                incomplete|=lane.claimed.load()!=lane.written.load();
            }
            incomplete|=lost!=0||written!=current;
        }
        Id outstanding{};
        for(auto& lane:lanes){
            const auto done=lane.written.load()+lane.lost.load();
            const auto claimed=lane.claimed.load();
            if(claimed>done)outstanding+=claimed-done;
        }
        stats.pending=outstanding;
        incomplete|=stats.evictedUnits.load()!=0||stats.oversize.load()!=0;
        const auto line=Summary(current,lost,stats.evictedUnits.load(),ending,incomplete);
        if(!window.Summary(path,line,header,ending)){++errors;return;}
        bytes=window.Size();previous=current;lastLost=lost;stopped=ending;
    }catch(...){++errors;}
}
}
