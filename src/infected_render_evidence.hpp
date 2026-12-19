#pragma once
#include "animation_refusals.hpp"
#include "infected_pose_recovery.hpp"
#include <algorithm>
#include <array>
#include <string_view>

// Socket arrival, committed store, animation job, and final pose are independent
// observations. Keep a short frame window so a worker finishing late cannot
// attach its disposition to the next rendered body.
namespace standalone::infected_render {
using Id=std::uint64_t;
struct Key {Id scope{},spawner{};unsigned ordinal{};bool operator==(const Key&)const=default;};
struct Mark {unsigned sequence{},capture{};Id hash{};};
struct Frame {
    Id frame{},guest{},peer{},clock{},sourceClock{};unsigned generation{},arrivals{},jobs{},hostJobs{},stockJobs{},heldJobs{};
    animation_refusals::Counts refusals{};
    const char* disposition="no arrival";
    const char* writer=nullptr;
    std::array<float,3> finalWrite{};
    Mark stored{},drawn{};bool terminalOutput{},coreWritten{},terminalCore{};
    infected_pose_recovery::HoldEvidence holdEvidence{};
    Id job{};
};
struct Entry {
    Key key{};std::array<Frame,4> frames{};
    struct Stored {Id guest{},peer{};unsigned generation{};Mark value{};};
    std::array<Stored,64> marks{};unsigned cursor{};
};
class Journal {
    std::mutex lock_;
    Id scope_{};
    std::array<Entry,128> entries_{};
    Entry* Find(Key key){
        if(!key.scope||!key.spawner||key.ordinal>=128||key.scope<scope_)return nullptr;
        if(scope_!=key.scope){scope_=key.scope;for(auto& e:entries_)e.key={};}
        const unsigned hash=static_cast<unsigned>((key.spawner^(key.spawner>>32)^key.ordinal)%entries_.size());
        for(unsigned n=0;n<entries_.size();++n){
            auto& e=entries_[(hash+n)%entries_.size()];
            if(e.key==key)return &e;
            if(!e.key.scope){e={};e.key=key;return &e;}
        }
        return nullptr;
    }
    template<class F> void Note(Key key,Id frame,Id guest,Id peer,unsigned generation,F apply){
        if(!frame)return;
        std::lock_guard guard(lock_);auto* e=Find(key);if(!e)return;
        auto& f=e->frames[frame%e->frames.size()];
        if(f.frame>frame)return;
        if(f.frame!=frame||(f.generation&&generation&&(f.generation!=generation||f.guest!=guest||f.peer!=peer))){
            f={};f.frame=frame;
        }
        if(generation){f.guest=guest;f.peer=peer;f.generation=generation;}
        apply(*e,f);
    }
public:
    void Arrived(Key k,Id frame,const char* how){
        Note(k,frame,0,0,0,[&](Entry&,Frame& f){++f.arrivals;f.disposition=how;});
    }
    void Refused(Key k,Id frame,unsigned family){
        Note(k,frame,0,0,0,[&](Entry&,Frame& f){if(family<f.refusals.size())++f.refusals[family];});
    }
    void Stored(Key k,Id frame,Id guest,Id peer,unsigned gen,Mark mark){
        Note(k,frame,guest,peer,gen,[&](Entry& e,Frame& f){
            e.marks[e.cursor++%e.marks.size()]={guest,peer,gen,mark};f.stored=mark;
        });
    }
    void Job(Key k,Id frame,Id guest,Id peer,unsigned gen,unsigned seq,Id clock,bool held,Id sourceClock=0,
             infected_pose_recovery::HoldEvidence evidence={},bool terminalOutput=false,Id job=0){
        Note(k,frame,guest,peer,gen,[&](Entry& e,Frame& f){
            f.job=job;f.terminalOutput=terminalOutput;f.holdEvidence=evidence;
            if(held)f.holdEvidence.bracket={};
            ++f.jobs;f.clock=clock;f.sourceClock=sourceClock;f.drawn={seq,0,0};
            if(!seq){++f.stockJobs;return;}
            if(held)++f.heldJobs;else ++f.hostJobs;
            for(const auto& m:e.marks)if(m.guest==guest&&m.peer==peer&&m.generation==gen&&m.value.sequence==seq){
                f.drawn=m.value;break;
            }
        });
    }
    void Core(Key k,Id frame,Id guest,Id peer,unsigned gen,bool hostDeathPose){
        Note(k,frame,guest,peer,gen,[&](Entry&,Frame& f){f.coreWritten=true;f.terminalCore=hostDeathPose;});
    }
    void Writer(Key k,Id frame,Id guest,Id peer,unsigned gen,const char* name,const std::array<float,3>& point){
        Note(k,frame,guest,peer,gen,[&](Entry&,Frame& f){f.writer=name;f.finalWrite=point;});
    }
    Frame Read(Key k,Id frame,Id guest,Id peer,unsigned gen){
        std::lock_guard guard(lock_);const auto* e=Find(k);if(!e)return {};
        const auto& f=e->frames[frame%e->frames.size()];
        return f.frame==frame&&(!f.generation||(f.generation==gen&&f.guest==guest&&f.peer==peer))?f:Frame{};
    }
};
inline Journal journal;
}
