// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_history.hpp"
#include <charconv>
#include <filesystem>
#include <ostream>
#include <string>

namespace standalone::combat_history {
inline std::atomic<Id> bytes{},errors{},capped{};
inline constexpr Id fileLimit=512ull*1024*1024;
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
// Reserve at most 100 ms of the existing 500 ms quit budget for producers.
inline void CloseAdmission(){
    Id open{};
    closeDeadline.compare_exchange_strong(open,GetTickCount64()+100);
}
// Called exclusively by the existing background file worker. No launch ever
// truncates a previous file. No recycled queue slot until WriteFile succeeds.
inline void Flush(const std::filesystem::path& folder,bool ending){
    static std::filesystem::path path;
    static Id previous{},lastLost{};
    static bool stopped{};
    if(stopped)return;
    bool incomplete=false;
    if(ending){
        CloseAdmission();
        while(active.load()&&GetTickCount64()<closeDeadline.load())Sleep(1);
        incomplete=active.load()!=0;
    }
    try{
        Id lost=failedBatch.load();
        for(auto& lane:lanes)lost+=lane.lost.load();
        const auto current=sequence.load();
        bool empty=true;
        for(auto& lane:lanes)empty&=lane.claimed.load()==lane.written.load()+lane.lost.load();
        if(!current&&!lost&&!incomplete)return;
        if(!ending&&empty&&previous==current&&lastLost==lost)return;
        if(path.empty())path=folder/(L"NoReturnStandalone.combat-history.v1."+std::to_wstring(GetCurrentProcessId())+
                                     L"."+std::to_wstring(GetTickCount64())+L".jsonl");
        const bool begin=!bytes.load();
        struct File {
            HANDLE h;
            ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
        } file{CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,begin?CREATE_NEW:OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
        if(file.h==INVALID_HANDLE_VALUE){++errors;return;}
        std::string text;text.reserve(1024*1024);
        auto write=[&]{
            DWORD n{};
            if(!WriteFile(file.h,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)||n!=text.size()){
                ++errors;stopped=true;return false;
            }
            bytes+=n;text.clear();return true;
        };
        if(begin){
            LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
            text="{\"schema\":1,\"pid\":"+std::to_string(GetCurrentProcessId())+",\"frequency\":"+std::to_string(f.QuadPart)+
                ",\"row\":\"order tick qpc thread group event reason fields values\"}\n";
        }
        for(unsigned i=0;i<Count;++i){
            auto& lane=lanes[i];
            std::array<Cell*,1024> chunk;
            unsigned count{};
            auto commit=[&]{
                if(!write())return false;
                for(unsigned j=0;j<count;++j)chunk[j]->state.store(Cell::Free,std::memory_order_release);
                lane.written+=count;count=0;return true;
            };
            for(unsigned j=0;j<lane.capacity;++j){
                auto& c=lane.slots[j];
                if(c.state.load(std::memory_order_acquire)!=Cell::Committed)continue;
                if(bytes.load()+text.size()+4096>=fileLimit){
                    ++capped;stopped=true;text+="{\"capped\":true}\n";commit();return;
                }
                Encode(text,i,c.event);chunk[count++]=&c;
                if(count==chunk.size()&&!commit())return;
            }
            if(count&&!commit())return;
        }
        if(ending){
            Id written{};
            for(auto& lane:lanes){
                written+=lane.written.load();
                incomplete|=lane.claimed.load()!=lane.written.load();
            }
            incomplete|=lost!=0||written!=current;
        }
        text+="{\"through\":"+std::to_string(current)+",\"lost\":"+std::to_string(lost)+
            ",\"ending\":"+std::to_string(ending&&!incomplete);
        if(incomplete)text+=",\"incomplete\":true";
        text+="}\n";
        if(write()){previous=current;lastLost=lost;stopped=ending;}
    }catch(...){++errors;}
}
}
