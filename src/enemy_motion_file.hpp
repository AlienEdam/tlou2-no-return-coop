#pragma once
#include "recent_file.hpp"
#include "enemy_motion_journal.hpp"
#include "human_playback_file.hpp"
#include "infected_continuity.hpp"
#include <windows.h>
#include <filesystem>

namespace standalone::enemy_motion {
// The background status writer is the sole file owner. A short/failed write retries
// at the same committed offset. A crash can leave one incomplete final JSON line.
class File {
    HANDLE file_=INVALID_HANDLE_VALUE;
    LARGE_INTEGER end_{};
public:
    ~File(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    bool Append(const std::filesystem::path& folder,std::string_view bytes,
                const wchar_t* stem=L"NoReturnCoop.enemy-motion.",const wchar_t* suffix=L".jsonl"){

        if(file_==INVALID_HANDLE_VALUE){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            const auto name=stem+std::to_wstring(GetCurrentProcessId())+
                            L"."+std::to_wstring(stamp)+suffix;
            file_=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file_==INVALID_HANDLE_VALUE)return false;
        }
        if(bytes.size()>MAXDWORD||!SetFilePointerEx(file_,end_,nullptr,FILE_BEGIN))return false;
        DWORD written{};
        if(!WriteFile(file_,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)||written!=bytes.size())return false;
        end_.QuadPart+=written;
        return true;
    }
};
// Same batch and zero-based draw index as enemy-motion. Only the report
// writer touches this extension. A short write permanently seals its prefix.
struct ContinuityFile {
    struct Row {
        unsigned batch,index;
        Id us,control,reset;
        unsigned epoch;
        unsigned char check,gap;
        unsigned short format;
        unsigned stream;
        unsigned char receiver;
        continuity::Commands commands;
        unsigned short seal;
    };
    static_assert(sizeof(Row)==48);
    static constexpr Id cap=3*recent_file::MiB;
    Id bytes{};
    bool failed{};
    template<class Sink> void Save(Id batch,std::span<const Draw> draws,Sink sink){
        if(!continuity::enabled)return;
        std::array<Row,256> rows;
        unsigned count{};
        const auto flush=[&]{
            if(!count)return;
            const auto length=count*sizeof(Row);
            if(sink(std::string_view(reinterpret_cast<const char*>(rows.data()),length)))bytes+=length;
            else{failed=true;continuity::drops+=count;}
            count=0;
        };
        for(unsigned i=0;i<draws.size();++i){
            const auto& d=draws[i];
            if(d.actor.kind!=Human||d.actor.host||!d.alive)continue;
            if(failed||batch>UINT32_MAX||bytes+(count+1)*sizeof(Row)>cap){++continuity::drops;continue;}
            const auto& p=d.layers.decision;
            rows[count++]={static_cast<unsigned>(batch),i,d.us,p.control,p.reset,p.epoch,
                static_cast<unsigned char>(p.check),p.gap,0x4844,p.stream,p.receiver,p.commands,0x4843};
            if(count==rows.size())flush();
        }
        flush();
    }
};
inline void Flush(const std::filesystem::path& folder){
    static std::filesystem::path path;
    auto& stats=result_trace::Stats(result_trace::Motion);
    static recent_file::Window window(recent_file::Motion,stats);
    static recent_file::Events events,moves;
    static File extension;
    static ContinuityFile history;
    static File playback;
    static HumanPlaybackFile windows;
    static File infected;
    static infected_history::Writer recorder;
    recorder.Drain([&](auto bytes){return infected.Append(folder,bytes,L"NoReturnCoop.infected-continuity.v2.",L".bin");});
    journal.Drain([&](const auto& bytes){
        if(path.empty()){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            path=folder/(L"NoReturnCoop.enemy-motion."+std::to_wstring(GetCurrentProcessId())+
                         L"."+std::to_wstring(stamp)+L".jsonl");
        }
        return window.Append(path,bytes);
    },[&](Id batch,const auto& draws){
        history.Save(batch,draws,[&](auto bytes){
            return extension.Append(folder,bytes,L"NoReturnCoop.human-continuity.v1.",L".bin");
        });
        windows.Save(batch,draws,[&](auto bytes){
            return playback.Append(folder,bytes,L"NoReturnCoop.human-continuity.v2.",L".bin");
        });
    },[&](Id batch,const Batch& data){
        // Keep identities and failures even when their draw batches age out.
        enemy_command_trace::Batch failures;
        failures.drops=data.commands.drops;
        for(const auto& r:data.commands.rows)
            if(r.stage==enemy_command_trace::Stage::SendFailed||r.stage==enemy_command_trace::Stage::Retired)
                failures.rows.push_back(r);
        // Paired kill rows can fill the events file within minutes. Movement
        // rows have their own file and limit so they last the whole session.
        if(!data.pairMotion.empty()){
            std::ostringstream rows;rows.imbue(std::locale::classic());
            WriteMoves(rows,batch,data.pairMotion);
            auto extra=path;extra.replace_extension(L".moves.jsonl");
            moves.Append(extra,rows.str(),recent_file::MotionMoves,stats,1);
        }
        if(data.boundaries.empty()&&data.kills.Empty()&&failures.Empty()&&
           data.humanTrace.losses.empty())return;
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"batch\":"<<batch<<",\"rooms\":[";
        bool comma=false;
        for(const auto& e:data.boundaries){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,e.room);
            out<<','<<e.opened<<','<<e.draws<<','<<e.drops<<','<<e.segment<<']';
        }
        out<<']';failures.Write(out);
        if(!data.kills.Empty())data.kills.Write(out);
        if(!data.humanTrace.losses.empty())data.humanTrace.WriteTo(out);
        out<<"}\n";
        auto extra=path;extra.replace_extension(L".events.jsonl");
        events.Append(extra,out.str(),recent_file::MotionEvents,stats,1);
    });
}
}
