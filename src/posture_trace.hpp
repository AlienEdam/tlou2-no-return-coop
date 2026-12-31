// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <ostream>

// r842 play: a revived player was put back on the ground twice in half a second and
// then could not stand for a minute. The game keeps the wanted posture in
// PlayerStealthController and runs "prone" as a process of its own, which has to agree
// to leave. This names whoever changes the posture and shows what refuses to leave.
// It only watches: every call goes on unchanged.
namespace standalone::posture_trace {
using Id=std::uint64_t;
enum class Kind:std::uint8_t {Set,GoProne,Stand,Leave};
inline constexpr const char* KindNames[]{"set","go-prone","stand","leave"};
inline constexpr unsigned Depth=10;
// Prone process. Leaving: the way out it has started. Queued: one it takes when it can.
struct Process {
    bool alive{};std::uintptr_t at{};
    int blocked{-1},queued{-1},leaving{-1};
    bool operator==(const Process&)const=default;
};
struct State {
    int wanted{-1},before{-1};Process prone{};
    bool operator==(const State&)const=default;
};
inline constexpr std::uintptr_t Controller=0x31f8;
template<class Read> Process ReadProcess(std::uintptr_t at,Read read){
    Process p{};p.at=at;
    std::uint8_t closed{};
    p.alive=at!=0;
    if(!at)return p;
    if(read(at+0x223,closed))p.blocked=closed;
    if(!read(at+0x2b0,p.queued))p.queued=-1;
    if(!read(at+0x2b8,p.leaving))p.leaving=-1;
    return p;
}
template<class Read> State ReadState(std::uintptr_t controller,Read read){
    State s{};std::uintptr_t slot{},base{};std::uint32_t offset{},id{},live{};
    if(!controller||!read(controller+0xe0,s.wanted)||!read(controller+0xe4,s.before))return State{};
    // The same check the game makes before it uses the handle.
    if(read(controller+0x118,slot)&&slot&&read(controller+0x124,id)&&id&&read(slot+8,base)&&base&&
       read(controller+0x120,offset)&&read(base+offset+0x78,live)&&live==id)s.prone=ReadProcess(base+offset,read);
    return s;
}
struct Event {
    Id first{},last{};unsigned times{1};
    Kind kind{};int argument{};
    std::uintptr_t subject{},owner{};
    State before{},after{};
    // Game code: its place in the image. Other modules: 1 this mod, 2 anything else.
    std::array<std::uint32_t,Depth> from{};
    bool Same(const Event& o)const{
        return kind==o.kind&&argument==o.argument&&subject==o.subject&&before==o.before&&after==o.after&&from==o.from;
    }
};
struct Journal {
    static constexpr unsigned Limit=1024;
    std::mutex lock;
    std::array<Event,Limit> rows{};
    Id count{};
    void Put(const Event& e){
        std::lock_guard guard(lock);
        if(count){auto& last=rows[(count-1)%Limit];if(last.Same(e)){last.last=e.last;++last.times;return;}}
        rows[count++%Limit]=e;
    }
    static void Write(std::ostream& out,const Process& p){
        out<<'['<<p.alive<<','<<p.blocked<<','<<p.queued<<','<<p.leaving<<']';
    }
    void Json(std::ostream& out,bool installed){
        struct Copy {decltype(rows) r;Id total;};
        auto copy=std::make_unique<Copy>();
        {std::lock_guard guard(lock);copy->r=rows;copy->total=count;}
        out<<"{\"installed\":"<<installed<<",\"total\":"<<copy->total<<",\"prone\":\"alive,blocked,queued,leaving\",\"events\":[";
        const Id begin=copy->total>Limit?copy->total-Limit:0;
        for(Id i=begin;i<copy->total;++i){
            const auto& e=copy->r[i%Limit];
            out<<(i==begin?"":",")<<"{\"tick\":"<<e.first<<",\"until\":"<<e.last<<",\"times\":"<<e.times
               <<",\"kind\":\""<<KindNames[unsigned(e.kind)]<<"\",\"argument\":"<<e.argument<<",\"owner\":"<<e.owner
               <<",\"wanted\":["<<e.before.wanted<<','<<e.after.wanted<<"],\"before\":";
            Write(out,e.before.prone);out<<",\"after\":";Write(out,e.after.prone);
            out<<",\"from\":[";
            for(unsigned n=0;n<Depth;++n)out<<(n?",":"")<<e.from[n];
            out<<"]}";
        }
        out<<"]}";
    }
};
inline Journal journal;
}
