#pragma once
// Method6 r24: passive finisher-alignment recorder (both PCs; it reads and writes a file, it never changes the game).
// P1's finisher placement is wrong because the frame we pass to start-melee-action (P2's character on P1's PC) is not the
// frame P2's game aligned on. To find where the game keeps that frame, each shot dumps, for attacker and defender: the
// 0x50-byte BoundFrame at actor+0x100, the melee controller (actor vtable+0xe90, as get-current-melee-action-name 0xe7c350)
// and the current action (0xede220(controller), whose first qword is the move name).
// role 1: this PC's own player entered a finisher sync on an enemy (P2 on P2's PC = the reference; P1 on P1's PC = native).
// role 2: P1 replayed P2's move. Phases: at the start, +200 ms, +700 ms. One JSON line per shot in NoReturnFinisherFrames.jsonl.
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "combat_observer.hpp"
#include "sync_moves.hpp"
#include "../../action-follow/async_files.hpp"

namespace nr_enemy::interaction::frames {
inline constexpr std::uintptr_t ControllerSlot=0xe90,CurrentActionRva=0xede220,FrameOffset=0x100;
inline constexpr unsigned FrameBytes=0x50,ControllerBytes=0x800,ActionBytes=0x400,Chunk=0x80,MaxShots=150;
inline constexpr std::array<std::uint64_t,3> PhaseMs{0,200,700};
using Getter=void*(__fastcall*)(void*);
// Chunked copy: an unreadable chunk stays zero and is counted, the rest is kept.
inline unsigned CopyChunks(std::uintptr_t at,unsigned char* out,unsigned n){
    unsigned bad{};
    for(unsigned o=0;o<n;o+=Chunk){const unsigned len=(std::min)(Chunk,n-o);
        if(at<0x10000){++bad;continue;}
        __try{std::memcpy(out+o,reinterpret_cast<const void*>(at+o),len);}__except(NR_FREEZE_FILTER(20, EXCEPTION_EXECUTE_HANDLER)){std::memset(out+o,0,len);++bad;}}
    return bad;
}
inline std::uintptr_t Controller(std::uintptr_t actor){
    __try{const auto vtable=*reinterpret_cast<const std::uintptr_t*>(actor);
        return reinterpret_cast<std::uintptr_t>((*reinterpret_cast<const Getter*>(vtable+ControllerSlot))(reinterpret_cast<void*>(actor)));}
    __except(NR_FREEZE_FILTER(21, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline std::uintptr_t Action(std::uintptr_t game,std::uintptr_t controller){
    __try{return reinterpret_cast<std::uintptr_t>(reinterpret_cast<Getter>(game+CurrentActionRva)(reinterpret_cast<void*>(controller)));}
    __except(NR_FREEZE_FILTER(22, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline std::uintptr_t PlayerActor(std::uintptr_t game,unsigned slot){
    std::uintptr_t handle{},actor{};
    if(!nr_combat_capture::Read(game+nr_combat_capture::PlayerSlots+slot*16,handle)||!handle||!nr_combat_capture::Read(handle+8,actor))return 0;
    return actor;
}
inline std::string Hex(const unsigned char* p,unsigned n){
    static constexpr char digits[]="0123456789abcdef";std::string s(n*2,'0');
    for(unsigned i=0;i<n;++i){s[2*i]=digits[p[i]>>4];s[2*i+1]=digits[p[i]&15];}return s;
}
inline std::string Hex64(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"\"0x%llx\"",static_cast<unsigned long long>(v));return b;}
struct Side {std::uint64_t id{};std::uintptr_t actor{},controller{},action{};unsigned badChunks{};
    std::array<unsigned char,FrameBytes> frame{};std::array<unsigned char,ControllerBytes> ctrl{};std::array<unsigned char,ActionBytes> act{};};
inline void Fill(std::uintptr_t game,std::uintptr_t actor,std::uint64_t id,Side& s){
    s=Side{};s.id=id;if(!actor||nr_combat_capture::Body(actor).id!=id)return;s.actor=actor;
    s.badChunks+=CopyChunks(actor+FrameOffset,s.frame.data(),FrameBytes);
    s.controller=Controller(actor);
    if(s.controller){s.badChunks+=CopyChunks(s.controller,s.ctrl.data(),ControllerBytes);s.action=Action(game,s.controller);
        if(s.action)s.badChunks+=CopyChunks(s.action,s.act.data(),ActionBytes);}
}
inline std::string SideJson(const Side& s){
    return "{\"id\":"+Hex64(s.id)+",\"actor\":"+Hex64(s.actor)+",\"controller\":"+Hex64(s.controller)+",\"action\":"+Hex64(s.action)
        +",\"badChunks\":"+std::to_string(s.badChunks)+",\"frame\":\""+Hex(s.frame.data(),FrameBytes)+"\",\"controllerBytes\":\""+Hex(s.ctrl.data(),ControllerBytes)
        +"\",\"actionBytes\":\""+Hex(s.act.data(),ActionBytes)+"\"}";
}
class Recorder {
    struct Pending {std::uint64_t start{},name{},attackerId{},defenderId{},reason{};std::uintptr_t attacker{},defender{};std::uint8_t role{},next{},how{};};
    std::array<Pending,6> pending_{};std::wstring path_;bool created_{};Side a_{},d_{};
    void Write(const std::string& line){
        const auto error=GetLastError();
        if(path_.empty()){wchar_t b[MAX_PATH]{};const auto len=GetModuleFileNameW(nullptr,b,MAX_PATH);std::wstring p(b,len);
            const auto cut=p.find_last_of(L"\\/");path_=(cut==std::wstring::npos?std::wstring():p.substr(0,cut+1))+L"NoReturnFinisherFrames.jsonl";}
        // r27: background writer (these writes ran on the script thread); the first line of this process replaces an older file.
        if(!created_){nr::Files().Replace(path_,line);created_=true;}else nr::Files().Append(path_,line);
        SetLastError(error);
    }
    void Shot(std::uintptr_t game,std::uint64_t now,const Pending& p,std::uint8_t phase){
        if(shots>=MaxShots){++dropped;return;}
        Fill(game,p.attacker,p.attackerId,a_);Fill(game,p.defender,p.defenderId,d_);++shots;
        Write("{\"at\":"+std::to_string(now)+",\"start\":"+std::to_string(p.start)+",\"role\":"+std::to_string(p.role)+",\"phase\":"+std::to_string(phase)
            +",\"name\":"+Hex64(p.name)+",\"reason\":"+Hex64(p.reason)+",\"how\":"+std::to_string(p.how)+",\"attacker\":"+SideJson(a_)+",\"defender\":"+SideJson(d_)+"}\n");
    }
public:
    std::atomic<std::uint64_t> shots{},dropped{},writeFailed{},started{};
    // Script thread only. Takes the first shot now and schedules the later phases.
    // r25: reason = the packed alignment frame (sent or received), how = Adapter::Aligned used by the replay.
    void Record(std::uintptr_t game,std::uint64_t now,std::uint8_t role,std::uint64_t name,std::uintptr_t attacker,std::uint64_t attackerId,std::uintptr_t defender,std::uint64_t defenderId,
        std::uint64_t reason=0,std::uint8_t how=0){
        if(shots>=MaxShots){++dropped;return;}++started;
        Pending p{now,name,attackerId,defenderId,reason,attacker,defender,role,1,how};Shot(game,now,p,0);
        for(auto& slot:pending_)if(!slot.next){slot=p;return;}++dropped;
    }
    void Due(std::uintptr_t game,std::uint64_t now){
        for(auto& p:pending_){if(!p.next)continue;
            if(now<p.start){p.next=0;continue;}
            if(now-p.start>=PhaseMs[p.next]){Shot(game,now,p,p.next);p.next=static_cast<std::size_t>(p.next)+1<PhaseMs.size()?static_cast<std::uint8_t>(p.next+1):std::uint8_t{0};}}
    }
    std::string Json()const{return "{\"shots\":"+std::to_string(shots.load())+",\"started\":"+std::to_string(started.load())
        +",\"dropped\":"+std::to_string(dropped.load())+",\"writeFailed\":"+std::to_string(writeFailed.load())+"}";}
};
inline Recorder recorder;
// r27 client: every local-player move with the two nearest copies (local x right / z forward, metres) and whether P1's
// stream was driving each copy or the copy was locally owned. r26: P2's strikes never reached a zombie (no -hit moves).
class Strikes {
    std::wstring path_;bool created_{};
public:
    static constexpr std::uint64_t Max=800;std::atomic<std::uint64_t> lines{},dropped{};
    void Write(const std::string& line){
        if(lines>=Max){++dropped;return;}
        if(path_.empty()){wchar_t b[MAX_PATH]{};const auto len=GetModuleFileNameW(nullptr,b,MAX_PATH);std::wstring p(b,len);
            const auto cut=p.find_last_of(L"\\/");path_=(cut==std::wstring::npos?std::wstring():p.substr(0,cut+1))+L"NoReturnPlayerStrikes.jsonl";}
        if(!created_){nr::Files().Replace(path_,line);created_=true;}else nr::Files().Append(path_,line);++lines;
    }
    std::string Json()const{return "{\"lines\":"+std::to_string(lines.load())+",\"dropped\":"+std::to_string(dropped.load())+"}";}
};
inline Strikes strikes;
// r28 client: copy slide episodes (stream moved the copy > 1.2 m/s while P1's zombie was in an action), with the last host
// melee move for that copy and what this PC decided for it (0 start, 1 not mine, 2 busy, 3 held stage, 4 not controlled).
class Slides {
    std::wstring path_;bool created_{};
public:
    static constexpr std::uint64_t Max=1500;std::atomic<std::uint64_t> lines{},dropped{},totalMs{};
    void Write(const std::string& line,std::uint32_t ms){
        totalMs+=ms;if(lines>=Max){++dropped;return;}
        if(path_.empty()){wchar_t b[MAX_PATH]{};const auto len=GetModuleFileNameW(nullptr,b,MAX_PATH);std::wstring p(b,len);
            const auto cut=p.find_last_of(L"\\/");path_=(cut==std::wstring::npos?std::wstring():p.substr(0,cut+1))+L"NoReturnCopySlides.jsonl";}
        if(!created_){nr::Files().Replace(path_,line);created_=true;}else nr::Files().Append(path_,line);++lines;
    }
    std::string Json()const{return "{\"lines\":"+std::to_string(lines.load())+",\"dropped\":"+std::to_string(dropped.load())+",\"totalMs\":"+std::to_string(totalMs.load())+"}";}
};
inline Slides slides;
// r29 host: one line per replayed P2 move: the zombie's current melee move before the replay and its AI target (0 none,
// 1 P1, 2 P2, 3 other), to judge P2's stealth/grab kills on zombies that were fighting (r28: full-health stealth kills).
class ReplayContext {
    std::wstring path_;bool created_{};
public:
    static constexpr std::uint64_t Max=1000;std::atomic<std::uint64_t> lines{},dropped{};
    void Write(const std::string& line){
        if(lines>=Max){++dropped;return;}
        if(path_.empty()){wchar_t b[MAX_PATH]{};const auto len=GetModuleFileNameW(nullptr,b,MAX_PATH);std::wstring p(b,len);
            const auto cut=p.find_last_of(L"\\/");path_=(cut==std::wstring::npos?std::wstring():p.substr(0,cut+1))+L"NoReturnReplayContext.jsonl";}
        if(!created_){nr::Files().Replace(path_,line);created_=true;}else nr::Files().Append(path_,line);++lines;
    }
    std::string Json()const{return "{\"lines\":"+std::to_string(lines.load())+",\"dropped\":"+std::to_string(dropped.load())+"}";}
};
inline ReplayContext replayContext;
}
