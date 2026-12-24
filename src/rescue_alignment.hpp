#pragma once
#include "result_trace.hpp"
#include "ordinary_frame.hpp"
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace standalone::rescue_alignment {
using U=std::uint64_t;
inline std::atomic<bool> enabled{true};
inline constexpr U HistoryMs=1600,TailMs=400;
struct ErrorGuard {
    DWORD value=GetLastError();
    ~ErrorGuard(){SetLastError(value);}
};
inline U Utc(){
    FILETIME stamp{};GetSystemTimePreciseAsFileTime(&stamp);
    return (U(stamp.dwHighDateTime)<<32)|stamp.dwLowDateTime;
}
struct Identity {
    U scope{},grab{},spawner{},owner{},copy{},variant{}; // occurrence, wall and victim seat
    bool operator==(const Identity&)const=default;
};
struct Connection {
    U hostBoot{},joinBoot{},encounter{};
    bool operator==(const Connection&)const=default;
};
enum Flags:unsigned {Full=1,Victim=2,Host=4,HistoryRow=8,Capped=16,Position=32,Rotation=64,Local=128,
                     Ambiguous=256,Rejected=512,Critical=1024,ClockOffer=2048,RenewOnly=4096,HelperOnly=8192,HelperRelease=16384};
struct Row {
    U utc{},tick{},frame{},press{},sequence{},clip{},age{},detail{};
    Identity key{};
    Connection link{};
    U sample{},op{},parent{},caller{},order{},loss{};
    unsigned role{3},flags{};
    float phase{-1},xyzq[7]{};
    char event[32]{},reason[64]{};
    template<size_t N> static void Text(char (&to)[N],const char* s){
        if(s)for(size_t i=0;i+1<N&&s[i];++i)to[i]=s[i];
    }
    Row(const char* name="",unsigned who=3,const char* why=nullptr):role(who){
        Text(event,name);Text(reason,why);
    }
    bool Is(const char* name)const{return !std::strcmp(event,name);}
    void Pose(const float* p,const float* q){
        flags&=~(Full|Position|Rotation);
        if(p)for(int i=0;i<3;++i)if(!std::isfinite(p[i]))return;
        if(q){
            float norm{};for(int i=0;i<4;++i)norm+=q[i]*q[i];
            if(!(norm>.5f&&norm<1.5f))return;
            std::memcpy(xyzq+3,q,16);
        }
        if(p)std::memcpy(xyzq,p,12);
        flags|=p?(q?Full:Position):Rotation;
    }
    template<class T> void Pose(const T& p){Pose(p.position.data(),p.rotation.data());}
};
static_assert(sizeof(Row)==320);
struct Scene {
    Identity key{};
    Connection link{};
    U seen{};
    bool victim{},host{};
    std::array<U,3> body{},entity{};
};
struct Ticket {U epoch{},binding{},press{};};
struct Journal {
    SRWLOCK lock=SRWLOCK_INIT;
    struct Guard {
        SRWLOCK* p;
        explicit Guard(SRWLOCK& s,bool wait=false):p(&s){
            if(wait)AcquireSRWLockExclusive(p);
            else if(!TryAcquireSRWLockExclusive(p))p=nullptr;
        }
        ~Guard(){if(p)ReleaseSRWLockExclusive(p);}
    };
    static constexpr unsigned Capacity=14500,History=8192,Reserved=384;
    // On-disk order. Count the displaced event, not the event replacing it.
    inline static constexpr const char* Kinds[]={
        "asked","issued","finished","readback","body",
        "draw","script","unbound","binding break","clip",
        "projection","layer","fade","infected receive","infected sent",
        "infected received","infected packet","stock entry body","owner read mask","saved result",
        "local intro","local reference","copy plan","start gate","signed intro",
        "intro guard draw","reserved","press","receive","send",
        "publish","selected clip","signed reference","post input","post rejected",
        "post animation","post hold","ordinary outcome","permission","cached receive",
        "partner receive","owner","cached owner","permission refusal","buffered input",
        "buffer upper","cache blocked","cache decision","writer selection","permission recheck",
        "traversal permission","other",
        "helper root","helper begin","helper dispatch",
    };
    static size_t Kind(const Row& r){
        for(size_t i=0;i<std::size(Kinds);++i)if(r.Is(Kinds[i]))return i;
        return 51; // "other" retains its tag-2 index.
    }
    std::atomic<U> lostByKind[std::size(Kinds)]{};
    void Lose(const Row& r){++lostByKind[Kind(r)];}
    struct Ring {
        Row rows[History];unsigned head{},size{};
        unsigned counts[std::size(Kinds)]{};
        void Clear(){head=size=0;std::fill_n(counts,std::size(counts),0u);}
        void Pop(){--counts[Kind(rows[head])];head=(head+1)%History;--size;}
    };
    struct Batch {
        Row rows[Capacity+Reserved];unsigned size{};
        Ring* prior{};U press{},at{};
    };
    Ring rings[3];
    Ring* history=&rings[0];
    Batch batches[2];
    Journal(){batches[0].prior=&rings[1];batches[1].prior=&rings[2];}
    unsigned index{};
    Scene scene{};
    std::array<std::atomic<U>,3> bodies{},rigs{};
    std::atomic<U> helper{},watching{},epoch{1},binding{},active{},serial{};
    U applied{1},until{},closed{},baseline{},latest{};
    std::atomic<U> thinned{},busy{},full{},expired{},failed{},written{},overrun{},missedBindings{},edgeLoss{},entityBusy{},lateEdges{};
    std::atomic<bool> capped{},stopping{};
    U Lost()const{return busy+full+expired+failed+overrun+edgeLoss+entityBusy+lateEdges;}
    bool Open()const{return enabled&&!capped&&!stopping&&!result_trace::Closing();}
    Ticket Stamp()const{return {epoch.load(),binding.load(),active.load()};}
    bool Entity(U value){
        ErrorGuard error;
        Guard guard(lock);if(!guard.p){++entityBusy;return false;}
        return value&&std::find(scene.entity.begin(),scene.entity.end(),value)!=scene.entity.end();
    }
    U Match(U value,bool rig=false)const{
        if(!value||!watching.load(std::memory_order_relaxed)||!Open())return 0;
        for(unsigned i=0;i<3;++i)if((rig?rigs:bodies)[i].load(std::memory_order_relaxed)==value)
            return bodies[i].load(std::memory_order_relaxed);
        return 0;
    }
    // A contended edge takes one free slot. No producer waits for the
    // consumer or another callback. Ordinary samples cannot use these slots.
    struct Entry {Row row;Ticket ticket;U actor{},life{};bool entity{};};
    struct Slot {std::atomic<unsigned> state{};Entry entry;};
    Slot edges[128];
    std::atomic<unsigned> queued{},cursor{},producers{};
    void Stop(){
        stopping=true;
        while(producers.load()&&!result_trace::Expired())Sleep(1);
    }
    Entry pending[48]{};
    unsigned pendingCount{};
    void ClearBinding(){
        helper=0;watching=0;++binding;active=0;until=closed=latest=0;scene={};history->Clear();
        baseline=Lost();
        for(unsigned i=0;i<3;++i)bodies[i]=rigs[i]=0;
    }
    void Sync(){
        const auto now=epoch.load();
        if(applied!=now){ClearBinding();pendingCount=0;applied=now;}
    }
    void Reset(){
        ++epoch;helper=0;watching=0;
        Guard g(lock);if(g.p)Sync();
    }
    void Append(Row r){
        auto& b=batches[index];
        if(capped){Lose(r);++expired;return;}
        if(b.size>=Capacity+((r.flags&Critical)||(r.role<3&&!r.op)?Reserved:0)){Lose(r);++full;return;}
        r.loss=Lost()-baseline;
        b.rows[b.size++]=r;
    }
    static bool Detail(const Row& r){
        return r.op&&!(r.flags&Critical)&&(r.Is("asked")||r.Is("issued")||r.Is("finished")||r.Is("readback"));
    }
    void Process(Entry e,bool defer=true){
        auto& r=e.row;
        if(e.ticket.epoch!=applied){Lose(r);++lateEdges;return;}
        // Accepted guest offers have a connection but no rescue press.
        // Keep the original grab even when the host binds a different token.
        if(r.flags&ClockOffer){Append(r);return;}
        if((r.flags&HelperOnly)&&(scene.victim||!helper||!e.ticket.press||e.ticket.press!=active||
           e.ticket.binding!=binding||r.tick>until||e.actor!=helper))return;
        if(r.key.grab&&r.key!=scene.key){
            if(!defer||!r.press||!(r.flags&Critical))return;
            // Keep complete decisions (including their slots) until the
            // same authenticated hold is verified on the script thread.
            if(pendingCount==std::size(pending)){
                unsigned oldest=0;
                for(unsigned i=1;i<pendingCount;++i)if(pending[i].row.order<pending[oldest].row.order)oldest=i;
                Lose(pending[oldest].row);pending[oldest]=e;++edgeLoss;
            }else pending[pendingCount++]=e;
            return;
        }
        if(!scene.key.grab)return;
        if(!r.key.grab){
            if(e.ticket.binding!=binding||(r.key.scope&&r.key.scope!=scene.key.scope)||
               (r.key.spawner&&(r.key.spawner!=scene.key.spawner||r.key.variant!=(scene.key.variant>>2))))return;
            r.press=e.ticket.press;
        }
        if(e.actor){
            const auto& ids=e.entity?scene.entity:scene.body;
            unsigned i{};while(i<3&&ids[i]!=e.actor)++i;
            if(i==3)return;
            r.role=i;
        }
        // Older alignment events retain their payload outside the physical press.
        if(!helper||!e.ticket.press||e.ticket.press!=active||r.tick>until||scene.victim){
            if(r.Is("projection"))std::memset(r.reason,0,sizeof r.reason);
            if(r.Is("layer")||!std::strcmp(r.reason,"layer"))r.sequence=0;
        }else if(r.role!=0&&(r.Is("layer")||!std::strcmp(r.reason,"layer")))r.sequence=0;
        r.key=scene.key;r.link=scene.link;
        r.flags|=(scene.victim?Victim:0u)|(scene.host?Host:0u);
        if(e.life&&(!(r.flags&RenewOnly)||r.press==latest)&&r.press>closed&&r.press>=latest){
            latest=r.press;
            if(r.press!=active){
                active=r.press;
                auto& b=batches[index];
                if(history->size){
                    if(!b.prior->size){
                        std::swap(b.prior,history);b.press=r.press;b.at=r.tick;
                    }else{
                        overrun+=history->size;
                        for(size_t i=0;i<std::size(Kinds);++i)lostByKind[i]+=history->counts[i];
                    }
                    history->Clear();
                }
            }
            until=r.tick+e.life;
            if(e.life==TailMs){
                closed=r.press;
                if(!scene.victim&&(r.flags&HelperRelease))until=r.tick+1000;
            }
            helper=scene.victim?0:scene.body[0];
        }
        if(r.press){
            if(r.press==active&&r.tick<=until)Append(r);
            else if(r.flags&Critical)Append(r); // late receipt cannot renew a closed window
            return;
        }
        if(active&&r.tick<=until){r.press=active;Append(r);return;}
        if(r.tick>scene.seen+HistoryMs){watching=0;return;}
        r.loss=Lost()-baseline;
        auto& h=*history;
        if(Detail(r)&&h.size>=History*3/4){
            if(h.rows[h.head].tick+HistoryMs>=r.tick){Lose(r);++overrun;return;}
            h.Pop();
        }
        if(h.size==History){
            if(h.rows[h.head].tick+HistoryMs>=r.tick){Lose(h.rows[h.head]);++overrun;}
            h.Pop();
        }
        ++h.counts[Kind(r)];h.rows[(h.head+h.size++)%History]=r;
    }
    void Pump(){
        Sync();
        if(!queued)return;
        for(auto& s:edges)if(s.state.load()==2){
            const auto e=s.entry;s.state=0;--queued;Process(e);
        }
    }
    void Bind(const Scene& s){
        if(!Open())return;
        ErrorGuard error;
        Guard guard(lock);
        if(!guard.p){++missedBindings;return;}
        Pump();
        if(scene.key!=s.key||scene.link!=s.link)ClearBinding();
        for(unsigned i=0;i<3;++i){
            if(scene.body[i]!=s.body[i])rigs[i]=0;
            bodies[i]=s.body[i];
        }
        scene=s;watching=s.key.grab;helper=active&&!s.victim&&s.seen<=until?s.body[0]:0;
        unsigned n{};
        for(unsigned i=0;i<pendingCount;++i){
            const auto& e=pending[i];
            if(e.row.tick+2200<s.seen)continue;
            if(e.row.key==s.key)Process(e,false);
            else pending[n++]=e;
        }
        pendingCount=n;
    }
    static bool Thin(const Row& r){return Detail(r)&&(r.op*11400714819323198485ULL>>61);}
    void Add(Row r,U actor=0,bool entity=false,bool trigger=false,U life=0,Ticket ticket={}){
        if(!Open()||(!watching&&!r.key.grab))return;
        ++producers;
        struct Exit {std::atomic<unsigned>& n;~Exit(){--n;}} exit{producers};
        if(stopping)return;
        ErrorGuard error;
        if(!ticket.epoch)ticket=Stamp();
        if(!ticket.press&&!trigger&&Thin(r)){++thinned;return;}
        if(!r.utc)r.utc=Utc();
        r.order=++serial;r.frame=ordinary_transition::Frame();r.tick=GetTickCount64();
        if(trigger)r.flags|=Critical;
        Entry e{r,ticket,actor,life,entity};
        Guard guard(lock);
        if(guard.p){
            Pump();
            if(active&&r.tick>until){helper=0;active=0;if(!r.key.grab)e.ticket.press=0;}
            Process(e);return;
        }
        if(!(r.flags&Critical)&&(!actor||Detail(r))){Lose(r);++busy;return;}
        const unsigned start=cursor++;
        const unsigned slots=(r.flags&Critical)?128:96;
        for(unsigned i=0;i<slots;++i){
            auto& s=edges[(start+i)%slots];unsigned free{};
            if(!s.state.compare_exchange_strong(free,1))continue;
            s.entry=e;++queued;s.state=2;return;
        }
        Lose(r);++edgeLoss;
    }
    void Target(U scope,U,U occurrence,U spawner,Row r){
        r.key.scope=scope;r.key.spawner=spawner;r.key.variant=occurrence;Add(r);
    }
    Batch* Take(bool final=false){
        Guard guard(lock,final);
        if(!guard.p)return nullptr;
        Pump();
        auto* out=&batches[index];
        if(!out->size&&!out->prior->size)return nullptr;
        index^=1;batches[index].size=0;batches[index].prior->Clear();
        return out;
    }
    std::string Json()const{
        return "{\"enabled\":"+std::to_string(int(enabled.load()))+",\"written\":"+std::to_string(written)+
            ",\"lost\":"+std::to_string(Lost())+",\"busy\":"+std::to_string(busy)+",\"full\":"+std::to_string(full)+
            ",\"missedBindings\":"+std::to_string(missedBindings)+",\"edgeLoss\":"+std::to_string(edgeLoss)+
            ",\"entityBusy\":"+std::to_string(entityBusy)+",\"lateEdges\":"+std::to_string(lateEdges)+
            ",\"idleFiltered\":"+std::to_string(thinned)+",\"historyOverflow\":"+std::to_string(overrun)+",\"writeFailed\":"+std::to_string(failed)+
            ",\"afterCap\":"+std::to_string(expired)+",\"capped\":"+std::to_string(int(capped.load()))+"}";
    }
};
static_assert(sizeof(Journal)<18*1024*1024);
inline Journal journal;
inline bool Watching(){return journal.watching.load(std::memory_order_relaxed)&&journal.Open();}
inline thread_local U currentOp{};
struct Operation;
inline thread_local const Operation* locator{};
struct Operation {
    Ticket ticket{};
    U actor{},id{},parent{},caller{};
    bool entity{};
    const char* name;
    Operation(const char* what,U who,U site=0,bool byEntity=false):name(what){
        if(!who||!Watching())return;
        ticket=journal.Stamp();
        if(byEntity?!journal.Entity(who):!journal.Match(who))return;
        actor=who;caller=site;entity=byEntity;id=++journal.serial;parent=currentOp;currentOp=id;
    }
    ~Operation(){if(id)currentOp=parent;}
    void Emit(const char* stage,Row value={},bool ok=true)const{
        if(!id)return;
        Row r(stage,3,name);r.op=id;r.parent=parent;r.caller=caller;
        r.flags=value.flags|(ok?0u:Rejected);r.detail=value.detail;r.sequence=value.sequence;
        r.clip=value.clip;r.phase=value.phase;std::memcpy(r.xyzq,value.xyzq,sizeof r.xyzq);
        journal.Add(r,actor,entity,false,0,ticket);
    }
    void Raw(const char* stage,const float* p,unsigned flags=0)const{
        if(id){Row r;r.flags=flags;r.Pose(p,p+4);Emit(stage,r);}
    }
    template<class T> void Pose(const char* stage,const T& p)const{
        if(id){Row r;r.Pose(p);Emit(stage,r);}
    }
};
struct LocatorScope {
    const Operation* previous=locator;
    explicit LocatorScope(const Operation& op){locator=&op;}
    ~LocatorScope(){locator=previous;}
};
inline void LocatorIssue(U actor,const float* p){
    if(locator&&locator->actor==actor&&locator->id==currentOp)locator->Raw("issued",p);
}
template<class T> void Value(const char* event,U body,const T& pose,bool ok=true,U seq=0,U age=0,U info=0){
    if(!body||!Watching()||!journal.Match(body))return;
    Row r(event,3,ok?"accepted":"refused");r.Pose(pose);r.sequence=seq;r.age=age;r.detail=info;
    journal.Add(r,body);
}
inline void Raw(const char* event,U body,const float* p,U info=0){
    if(!body||!Watching()||!journal.Match(body))return;
    Row r(event);r.Pose(p,p+4);r.detail=info;journal.Add(r,body);
}
}
