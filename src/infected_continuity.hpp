#pragma once
#include "result_trace.hpp"
#include "human_continuity.hpp"
#include <windows.h>
#include <bit>
#include <algorithm>
#include <string_view>

namespace standalone::infected_history {
using continuity::Id;
enum Kind : unsigned { Gap, Reset, Refusal, Move, Stock, Fresh, Summary, Limit, Unknown };
struct Row {
    unsigned serial{},kind{},life{},ms{},op{},end{},binding{},stream{},frame{},seq{},detail{},layout{},frames{},seal{};
    unsigned Hash()const{
        auto words=std::bit_cast<std::array<unsigned,14>>(*this);unsigned h=2166136261u;
        for(unsigned i=0;i<13;++i)h=(h^words[i])*16777619u;
        return h;
    }
};
struct alignas(64) Cell {std::atomic_flag busy{};Row row{};unsigned reserved{};};
static_assert(sizeof(Cell)==64&&sizeof(Row)==56);
inline std::array<Cell,4096> ring{};
inline constexpr unsigned maxRows=6*1024*1024/sizeof(Row);
inline constexpr unsigned moved=1u<<31;
inline std::atomic<bool> enabled{true},ending{};
inline std::atomic<unsigned> issued{},drops{};
inline bool Active(){return !result_trace::Closing()&&enabled.load(std::memory_order_relaxed)&&!ending.load(std::memory_order_relaxed);}
inline void Put(Row row){
    if(!enabled)return;
    row.serial=++issued;
    if(row.serial>=maxRows){enabled=false;return;}
    auto& c=ring[row.serial%ring.size()];
    if(c.busy.test_and_set())return; // writer emits a gap
    if(c.row.serial<row.serial)c.row=row;
    c.busy.clear();
}
// One owner snapshot per operation. No post-hoc lookup of the initiating life.
inline std::array<std::atomic<Id>,32> owners{};
inline Id Owner(unsigned life,Id binding){return binding<=UINT32_MAX&&life?(binding<<32)|life:0;}
struct Layout {
    Id body{},control{},instance{},model{},skeleton{},locals{},models{};
    unsigned Compare(Layout b)const{
        auto same=[](Id a,Id v){return a&&v?1u+(a!=v):0u;};
        const auto l=same(locals,b.locals),m=same(models,b.models);
        return same(control,b.control)|(same(instance,b.instance)<<2)|(same(model,b.model)<<4)|
            (same(skeleton,b.skeleton)<<6)|((l==2||m==2?2:l&&m?1:0)<<8);
    }
};
struct alignas(64) State {
    std::atomic_flag busy{};
    std::atomic<unsigned> clock{};
    Layout last{};
    unsigned second{},jobs{},stock{},host{},frames{},barrier{},binding{},revision{};
    Id lastFrame{};
    unsigned refusal{},refusals{},lastRefused{};
    bool open{},first{};unsigned char padding[10]{};
    void Flush(unsigned life){
        if(jobs||refusals)Put({0,Summary,life,second*1000,refusals,lastRefused,0,0,jobs,stock,host,0,frames});
        jobs=stock=host=refusals=lastRefused=0;
    }
};
inline std::array<State,1025> lives{};
struct Operation {
    Id owner{};
    unsigned slot{},start{};
    void Begin(unsigned i,Id key){
        if(!key||!Active())return;
        owner=key;slot=i;start=++lives[unsigned(key)].clock;
    }
    template<class F> void Apply(unsigned stream,F record)const{
        if(!owner||!Active())return;
        auto& s=lives[unsigned(owner)];
        Row row{0,Unknown,unsigned(owner),unsigned(GetTickCount64()),start,0,unsigned(owner>>32),stream};
        if(s.busy.test_and_set()){++drops;Put(row);return;}
        row.frames=s.frames;row.end=++s.clock;
        if(owners[slot]!=owner||!stream){Put(row);s.barrier=row.end;}
        else record(s,row);
        s.busy.clear();
    }
};
inline void Lose(State& s,Row& row){
    if(!s.open){s.open=true;s.first=true;}
    s.barrier=row.end;
    s.revision=(std::max)(s.binding==row.binding?s.revision:0u,row.stream);s.binding=row.binding;
    Put(row);
}
// Construct before the queue guard. At most identity plus a rig change.
// The destructor runs after release, including on decoder refusal.
struct Changes : Operation {
    struct Effect {Id revision{};unsigned why{},last{};};
    Effect effects[2]{};
    Id assigned{};
    unsigned count{},sequence{};
    explicit Changes(unsigned i,unsigned seq=0):sequence(seq){
        if(Active()&&i<owners.size())Begin(i,owners[i]);
    }
    void Note(Id revision,unsigned why,unsigned last){effects[count++]={revision,why,last};}
    ~Changes(){
        if(!count||!owner)return;
        Apply(unsigned(effects[count-1].revision),[&](State& s,Row row){
            for(unsigned j=0;j<count;++j){
                const auto& e=effects[j];
                if((e.why&255)==continuity::Denied&&e.last&&e.last!=row.binding){Put(row);return;}
                row.kind=Reset;row.stream=unsigned(e.revision);row.detail=e.why;row.seq=e.last;
                row.frame=sequence;row.layout=unsigned(assigned);
                if(!e.last&&(e.why&255)!=continuity::Denied&&!s.open)Put(row);
                else {Lose(s,row);s.revision=(std::max)(s.revision,row.layout);}
            }
        });
    }
};
struct Observation : Operation {
    Id selected{},handback{},selectedBinding{};
    void Finish(Id current,Id frame,unsigned pick,unsigned reason,bool draw,bool stock,bool host,Layout sample,bool unverifiedMove=false){
        Apply(unsigned(current),[&](State& s,Row row){
            row.frame=unsigned(frame);row.seq=pick;row.detail=reason;
            if(s.second!=row.ms/1000){s.Flush(row.life);s.second=row.ms/1000;}
            if(draw){++s.jobs;s.stock+=stock;s.host+=host;}
            if(unverifiedMove){row.layout=moved;s.last={};}
            else if(sample.body){
                row.layout=s.last.Compare(sample);
                if(s.last.body&&s.last.body!=sample.body)row.layout|=moved;
                s.last=sample;
            }
            if(handback&&handback!=current){row.kind=Unknown;Put(row);return;}
            if(handback){
                auto effect=row;effect.kind=Reset;effect.detail=continuity::Handback;effect.layout=0;
                Lose(s,effect);
            }
            // A move, first stock or rejection from one operation needs only one row.
            if(!draw&&reason){
                ++s.refusals;s.lastRefused=pick;s.barrier=row.end;
                if(!s.open||reason!=s.refusal){s.refusal=reason;row.kind=Refusal;Lose(s,row);return;}
            }
            if(stock){
                if(!s.open||s.first){row.kind=Stock;Lose(s,row);s.first=false;}
                if(!frame||frame<s.lastFrame){row.kind=Unknown;Put(row);return;}
                if(frame!=s.lastFrame){++s.frames;s.lastFrame=frame;}
                if(row.kind==Stock)return;
            }
            if(host&&selected&&s.open){
                const bool after=start>s.barrier&&selected==current&&selectedBinding==row.binding&&pick&&
                    (s.binding<row.binding||(s.binding==row.binding&&s.revision<=current));
                row.kind=after?Fresh:Unknown;row.stream=unsigned(selected);Put(row);
                if(after){s.open=false;s.refusal=0;}
            }else if(row.layout&moved){row.kind=Move;Put(row);}
        });
    }
};
inline void Stop(){ending=true;}
// Only the drain packs adjacent snapshots. Keep the original serial span, and
// fall back to separate rows for overlap, different generations or wide addresses.
inline bool Pack(Row& p,const Row& r){
    if(p.life!=r.life||p.binding!=r.binding||p.life>1024)return false;
    const auto original=[&](unsigned lo,unsigned hi){return lo==p.end&&hi==(p.layout&65535);};
    const auto target=[&](unsigned lo,unsigned hi){return lo==p.seq&&hi==(p.layout>>16);};
    if(p.kind==9&&r.kind==Reset&&(r.detail&65535)==262&&p.serial+1==r.serial&&
       (r.detail>>16)==(p.detail&15)&&p.ms==r.ms&&r.end==r.op+1&&r.seq==r.binding&&
       !r.frame&&!r.layout&&!(p.end>>16)&&!(p.frames>>16)&&!(p.detail>>20)&&(!p.seq||p.seq==p.stream)){
        p={p.serial,10|(p.detail<<8)|(unsigned(bool(p.seq))<<28),p.life,r.ms,r.op,p.op,r.binding,
            r.stream,p.frame,p.layout,p.stream,p.end|(p.frames<<16),r.frames};
    }else if((p.kind&255)==10&&p.serial+2==r.serial&&r.kind==9&&r.frame==p.frame+1&&p.frame&&
             r.ms-p.ms<256&&r.stream==p.detail&&(!r.seq||r.seq==p.detail)&&(original(r.op,r.end)||target(r.op,r.end))&&
             (r.detail&15)>=7&&!(r.detail>>10)&&(original(r.layout,r.frames)||target(r.layout,r.frames))){
        const auto addresses=unsigned(target(r.op,r.end))|2u*unsigned(original(r.layout,r.frames));
        p.life|=((r.detail&31)<<11)|((r.detail>>5)<<27)|(unsigned(bool(r.seq))<<16)|((r.ms-p.ms)<<17)|(addresses<<25);
    }else return false;
    return true;
}
struct Writer {
    unsigned saved{};bool failed{},finished{};
    template<class Sink> void Drain(Sink sink){
        if(ending&&!finished&&enabled){
            for(unsigned i=0;i<lives.size();++i){
                auto& s=lives[i];
                if(s.busy.test_and_set()){++drops;Put({0,Unknown,i});continue;}
                s.Flush(i);s.busy.clear();
            }
            finished=true;
        }
        const auto end=(std::min)(issued.load(),maxRows);
        while(!failed&&saved<end){
            std::array<Row,128> batch{};unsigned n{};
            while(n<batch.size()&&saved<end){
                auto& r=batch[n++];r.serial=++saved;
                if(saved==maxRows)r.kind=Limit;
                else if(end-saved>=ring.size())r.serial=saved=end-unsigned(ring.size());
                else if(auto& c=ring[saved%ring.size()];!c.busy.test_and_set()){
                    if(c.row.serial==saved)r=c.row;
                    c.busy.clear();
                }
                if(!r.kind)++drops;
                if(n>1&&Pack(batch[n-2],r)){r={};--n;}
                batch[n-1].seal=batch[n-1].Hash();
            }
            if(!sink(std::string_view(reinterpret_cast<const char*>(batch.data()),n*sizeof(Row)))){failed=true;enabled=false;drops+=n;}
        }
    }
};
}
