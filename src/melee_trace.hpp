#pragma once
#include "melee_trace_pins.hpp"
#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>

namespace standalone::melee_trace {
using U=std::uint64_t;
using D=std::uint32_t;
using H=std::uint16_t;
inline constexpr U Magic=0x3135323254524d4eULL;
inline constexpr unsigned Schema=2, ProtectedCount=16384, DetailCount=6144, PoseCount=8192, ControlCount=22528;
enum Event : H {Room=1, Stage, Roles, Order, Route, Binding, Descriptor, Inputs, Layer, Ticket, Wound, Decision,
    Geometry, Ordinary, Detail, CaseCount, Timebase, Writer, Reference, ActorLife, PoseWindow, SourceWound, SelectedFacing,
    Enter=128, Exit=256};
enum ControlEvent : H {ControlSend=1,ControlAccept,ControlReject,ControlDuplicate,ResetRequest,ResetApply,
    ScopeChange,SocketError,Movement,Worker,Lease,OptionRead,BracketSend,BracketReceive,BracketAck,Expiry,Pair,EndRoom};
struct Prefix {U seq{}; D check{}; H kind{},flags{}; U qpc{};};
struct EdgeSlot {Prefix p;U frame{},scope{},call{},parent{}; std::array<U,5> v{};};
struct PoseSlot {Prefix p;std::array<U,21> v{};};
struct ControlSlot {Prefix p;U a{},b{},c{};};
struct Ring {U owner{},write{},high{},drops{},lostFirst{},lostLast{};};
struct Header {
    U magic{};D version{},size{};U pid{},birth{},frequency{},base{};
    char plugin[64]{},image[64]{};
    U verified{},enabled{},requested{},role{},hostBoot{},guestBoot{},run{},encounter{},scope{},endings{},closed{};
    U excess{},limited{},pendingLost{},poseQueued{},poseDrained{},nativeEpisodes{},bystanderEpisodes{};
    Ring rings[10]{};
};
struct CaseCountRow {U token{},scope{},host{},guest{},episode{},channel{},stages{},poses{},firstLane{},firstSeq{},lastLane{},lastSeq{};};
struct Store {Header h;EdgeSlot essential[ProtectedCount];EdgeSlot detail[DetailCount];PoseSlot poses[PoseCount];ControlSlot controls[ControlCount];CaseCountRow cases[1024];U uncounted{};};
static_assert(sizeof(Store)<=800+4915200+256*96+8);
static_assert(sizeof(EdgeSlot)==96&&sizeof(PoseSlot)==192&&sizeof(ControlSlot)==48&&offsetof(Header,rings)==320);
struct ErrorState {DWORD error{GetLastError()};~ErrorState(){SetLastError(error);}};
inline void (*observeHelperSearch)(void*,void*,bool,bool){};
inline std::atomic<Store*> memory{};
inline std::atomic<bool> alternate{false};
inline std::atomic<unsigned> initError{};
inline U Load(const U& n){return std::atomic_ref<const U>(n).load(std::memory_order_acquire);}
inline void Set(U& n,U v){std::atomic_ref<U>(n).store(v,std::memory_order_release);}
inline U Add(U& n,U v=1){return std::atomic_ref<U>(n).fetch_add(v,std::memory_order_relaxed)+v;}
inline U Now(){LARGE_INTEGER q;QueryPerformanceCounter(&q);return static_cast<U>(q.QuadPart);}
inline U Pack(D a,D b){return a|(static_cast<U>(b)<<32);}
inline U Bits(float a,float b=0){return Pack(std::bit_cast<D>(a),std::bit_cast<D>(b));}
inline U Word(const void* p){return reinterpret_cast<U>(p);}
inline U Word(U n){return n;}
inline U Returned(std::nullptr_t){return 0;}
template<class T> inline U Returned(T v){if constexpr(std::is_pointer_v<T>)return Word(v);else return static_cast<U>(v);}
inline D Hash(const void* p,size_t n){
    auto* at=static_cast<const unsigned char*>(p);D h=2166136261u;
    for(size_t i=0;i<n;++i)h=(h^at[i])*16777619u;
    return h;
}
template<class S> inline D Check(const S& slot){
    const auto* bytes=reinterpret_cast<const unsigned char*>(&slot);
    return Hash(bytes+offsetof(Prefix,kind),sizeof(S)-offsetof(Prefix,kind));
}
inline bool Own(Ring& r,U thread){
    auto a=std::atomic_ref<U>(r.owner);U old=a.load(std::memory_order_relaxed);
    return old==thread||(!old&&a.compare_exchange_strong(old,thread));
}
template<class S,size_t N> inline U Write(Ring& r,S (&slots)[N],S value){
    const U slotSequence=Load(r.write)+1;
    auto& dest=slots[(slotSequence-1)%N];
    Set(dest.p.seq,0);value.p.check=Check(value);
    std::memcpy(reinterpret_cast<char*>(&dest)+8,reinterpret_cast<const char*>(&value)+8,sizeof(S)-8);
    Set(dest.p.seq,slotSequence);
    if(slotSequence>N){Add(r.drops);if(slotSequence==N+1)Set(r.lostFirst,1);Set(r.lostLast,slotSequence-N);}
    else Set(r.high,slotSequence);
    Set(r.write,slotSequence);return slotSequence;
}
inline void CountCase(U scope,U host,U guest,U episode,U channel,bool pose,U lane,U seq){
    auto* s=memory.load();if(!s||!scope||!episode)return;
    const U hash=((scope*16777619u^host)*16777619u^guest)*16777619u^episode^(channel<<47);
    for(unsigned i=0;i<std::size(s->cases);++i){
        auto& row=s->cases[(hash+i)%std::size(s->cases)];auto token=std::atomic_ref<U>(row.token);
        U state=token.load(std::memory_order_acquire);
        if(!state&&token.compare_exchange_strong(state,1)){
            row.scope=scope;row.host=host;row.guest=guest;row.episode=episode;row.channel=channel;row.firstLane=lane;row.firstSeq=seq;
            token.store(2,std::memory_order_release);state=2;
        }
        if(state==2&&row.scope==scope&&row.host==host&&row.guest==guest&&row.episode==episode&&row.channel==channel){
            if(pose)Add(row.poses);else Add(row.stages);
            Set(row.lastLane,lane);Set(row.lastSeq,seq);return;
        }
        if(state==1)break;
    }
    Add(s->uncounted);
}
struct Budget {std::atomic<U> records{},ticks{},skips{};};
inline Budget budgets[4];
inline std::atomic<U> frames{},gameThread{},workerThread{},nextCall{},currentScope{};
inline std::atomic<U> histogram[2][252]{},maxUs[2]{};
inline void Maximum(std::atomic<U>& n,U v){auto old=n.load();while(old<v&&!n.compare_exchange_weak(old,v)){}}
inline bool Reserve(Budget& b,U n,U frequency){
    if(b.ticks.load(std::memory_order_relaxed)>=frequency/4000)return false;
    auto count=b.records.load(std::memory_order_relaxed);
    while(count+n<=64)if(b.records.compare_exchange_weak(count,count+n,std::memory_order_relaxed))return true;
    return false;
}
struct Charge {
    static inline thread_local unsigned depth{};
    Budget& budget;U start;
    explicit Charge(U frame):budget(budgets[frame%4]),start(Now()){++depth;}
    ~Charge(){if(!--depth)budget.ticks.fetch_add(Now()-start,std::memory_order_relaxed);}
    bool Allow(Store& s,unsigned count=1){
        if(Reserve(budget,count,s.h.frequency))return true;
        if(!budget.skips.fetch_add(1))Add(s.h.limited);
        return false;
    }
};
// Each reservation owns a previously unused slot for the lifetime of the mapping.
 // A preempted producer cannot alias a later job. Sequence zero marks a torn tail.
inline void High(U& field,U value){
    auto cell=std::atomic_ref<U>(field);auto old=cell.load(std::memory_order_relaxed);
    while(old<value&&!cell.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
}
template<class S,size_t N> inline U Append(Ring& ring,S (&rows)[N],const S* input,unsigned count=1){
    Set(ring.owner,1);
    const U last=Add(ring.write,count),first=last-count+1;
    if(last>N){
        Add(ring.drops,count);auto zero=U{};
        std::atomic_ref<U>(ring.lostFirst).compare_exchange_strong(zero,U{N}+1);
        High(ring.lostLast,last);return 0;
    }
    for(unsigned i=0;i<count;++i){
        auto& dest=rows[first-1+i];
        std::memcpy(reinterpret_cast<char*>(&dest)+12,reinterpret_cast<const char*>(&input[i])+12,sizeof(S)-12);
        dest.p.check=Check(dest);Set(dest.p.seq,first+i);
    }
    High(ring.high,last);return first;
}
inline bool Essential(H kind,H flags){
    return kind==Room||kind==Stage||kind==Order||kind==Roles||kind==Route||kind==Decision||
        kind==SourceWound||kind==Wound||(kind==Ticket&&(flags&8))||(kind==Binding&&flags==15);
}
// Optional calls share a smaller budget so a burst of locator reads cannot spend
// the time and record allowance needed by signed edges and pose landmarks.
inline bool OptionalBudget(const Budget& b,U frequency){
    return b.records.load(std::memory_order_relaxed)<40&&b.ticks.load(std::memory_order_relaxed)<frequency/8000;
}
inline bool Active(Tap tap){
    const auto* s=memory.load(std::memory_order_acquire);
    return s&&(Load(s->h.enabled)&(U{1}<<tap));
}
inline constexpr U PendingBit=U{1}<<63;
inline std::atomic<U> drainCursor{},poseLedgerCursor{};
inline void DrainProtected(){
    auto* s=memory.load();if(!s)return;
    auto index=drainCursor.load();auto& ring=s->h.rings[0];
    const U limit=(std::min)(Load(ring.write),U{ProtectedCount});
    for(unsigned n=0;index<limit&&n<512;++n,++index){
        auto& row=s->essential[index];const auto seq=Load(row.p.seq);
        if(!seq)break;
        if(seq&PendingBit){
            row.p.check=Check(row);Set(row.p.seq,index+1);
        }
        if(row.p.kind==Stage)CountCase(row.scope,row.v[3],row.v[4],row.v[1],row.p.flags&1u,false,0,index+1);
    }
    drainCursor=index;
    const U poses=(std::min)(Load(s->h.rings[8].write),U{PoseCount});
    auto at=poseLedgerCursor.load();
    for(unsigned n=0;at+1<poses&&n<256;++n,at+=2){
        const auto& first=s->poses[at];const auto& second=s->poses[at+1];
        if(Load(first.p.seq)!=at+1||Load(second.p.seq)!=at+2)break;
        const auto& v=first.v;CountCase(v[2],v[7],v[8],v[4],v[10],true,8,at+1);
    }
    poseLedgerCursor=at;
}
inline void Edge(H kind,H flags,U call,U parent,const std::array<U,5>& v,U scope=0){
    auto* s=memory.load(std::memory_order_acquire);if(!s)return;
    ErrorState preserve;
    const U frame=frames.load();Charge cost(frame);
    const bool essential=Essential(kind,flags);
    const bool worker=GetCurrentThreadId()==workerThread.load();
    const EdgeSlot row{{0,0,kind,flags,cost.start},Pack(static_cast<D>(frame),GetCurrentThreadId()),
                       scope?scope:currentScope.load(),call,parent,v};
    if(essential){
        if(!worker&&!cost.Allow(*s)){
            auto& ring=s->h.rings[0];Set(ring.owner,1);const U seq=Add(ring.write);
            if(seq<=ProtectedCount){
                auto& dest=s->essential[seq-1];
                std::memcpy(reinterpret_cast<char*>(&dest)+12,reinterpret_cast<const char*>(&row)+12,sizeof(row)-12);
                Set(dest.p.seq,PendingBit|seq);High(ring.high,seq);
            }else{
                Add(ring.drops);U zero{};std::atomic_ref<U>(ring.lostFirst).compare_exchange_strong(zero,ProtectedCount+1);
                High(ring.lostLast,seq);
            }
        }else{
            Append(s->h.rings[0],s->essential,&row);
        }
    }else if(worker||(OptionalBudget(cost.budget,s->h.frequency)&&cost.Allow(*s))){
        Append(s->h.rings[1],s->detail,&row);
    }else Add(s->h.rings[1].drops);
}
inline void Control(H kind,H flags,U a=0,U b=0,U c=0){
    auto* s=memory.load(std::memory_order_acquire);if(!s)return;
    ErrorState preserve;
    const ControlSlot row{{0,0,kind,flags,Now()},a,b,c};
    Append(s->h.rings[9],s->controls,&row);
}
inline void RoomState(U scope,bool host,U hb,U gb,U run,U encounter){
    auto* s=memory.load();if(!s)return;
    if(Load(s->h.scope)==scope&&Load(s->h.hostBoot)==hb&&Load(s->h.guestBoot)==gb&&
       Load(s->h.run)==run&&Load(s->h.encounter)==encounter&&Load(s->h.role)==(host?1u:2u))return;
    if(Load(s->h.encounter)){Add(s->h.endings);Control(EndRoom,0,Load(s->h.scope),Load(s->h.run),Load(s->h.encounter));}
    Set(s->h.role,host?1:2);Set(s->h.hostBoot,hb);Set(s->h.guestBoot,gb);Set(s->h.run,run);Set(s->h.encounter,encounter);
    Set(s->h.scope,scope);currentScope.store(scope);
    Control(ScopeChange,host?1:2,hb,gb,Pack(static_cast<D>(run),static_cast<D>(encounter)));
    Edge(Room,host?1:2,0,0,{hb,gb,run,encounter,GetTickCount64()},scope);
}
struct Body {std::atomic<U> scope{},body{},id{},generation{},action{},actionGen{},controller{},component{};};
inline Body bodies[3]; // physical player, local partner, current signed infected
inline void Track(unsigned slot,U actor,U id,U gen,U action=0,U ag=0,U ctl=0){
    if(!memory.load()||slot>=3||!actor||!gen)return;
    auto& b=bodies[slot];const auto scope=currentScope.load();
    if(b.body.load()!=actor||b.generation.load()!=gen||b.scope.load()!=scope){
        b.scope.store(0);b.controller=0;b.component=0;b.action=0;b.actionGen=0;
        b.body=actor;b.id=id;b.generation=gen;
    }
    if(id)b.id=id;
    if(ctl)b.controller=ctl;
    if(action){b.actionGen=ag;b.action=action;}
    b.scope.store(scope);
}
inline int Subject(U x){
    if(!x||!memory.load(std::memory_order_relaxed))return -1;
    const auto scope=currentScope.load(std::memory_order_relaxed);if(!scope)return -1;
    for(int i=0;i<3;++i){
        auto& b=bodies[i];if(b.scope.load(std::memory_order_relaxed)!=scope)continue;
        if(x==b.body.load()||x==b.action.load()||x==b.controller.load()||x==b.component.load()){
            // The cached address was obtained from a validated character handle. Reused addresses need a new binding.
            const auto body=b.body.load(),generation=b.generation.load();
            if(!body||!generation)continue;
            __try{
                if(*reinterpret_cast<const D*>(body+0x94)!=generation)continue;
                if(x==b.action.load()&&*reinterpret_cast<const D*>(x+0x94)!=b.actionGen.load())continue;
            }__except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){continue;}
            return i;
        }
    }
    return -1;
}
inline int SubjectById(U id){
    if(!id||!memory.load())return -1;
    for(int i=0;i<3;++i)if(bodies[i].scope.load()==currentScope.load()&&bodies[i].id.load()==id)return i;
    return -1;
}
// The victim/attacker slots may be rebound after publication. A pointer alone
// cannot open a hot native tap on an unrelated infected or a recycled body.
struct HotWindow {std::atomic<U> scope{},through{},first{},second{};};
inline HotWindow hotWindows[2][2];
inline void OpenWindow(U scope,U now,bool owner,bool player,U host,U guest){
    auto& w=hotWindows[owner][player];w.through.store(0);w.scope=scope;
    w.first=host;w.second=guest;w.through.store(now+125,std::memory_order_release);
}
inline bool InWindow(int subject){
    if(subject<0||subject>2)return false;
    const auto& b=bodies[subject];const auto scope=b.scope.load(),id=b.id.load();
    if(!scope||scope!=currentScope.load()||Subject(b.body.load())!=subject)return false;
    for(unsigned owner=0;owner<2;++owner)for(auto& w:hotWindows[owner]){
        const U through=w.through.load(std::memory_order_acquire);
        if(!through||w.scope.load()!=scope||(subject==2?(id!=w.first.load()&&id!=w.second.load()):subject!=(owner?0:1)))continue;
        const U now=GetTickCount64();
        if(now<=through&&through-now<=125&&through==w.through.load())return true;
    }
    return false;
}
struct Chain {void* fiber{};U call{},mask{};int subject{-1};};
inline Chain* Context(){
    static thread_local std::array<Chain,8> contexts{};
    auto* fiber=GetCurrentFiber(); // Also stable on an ordinary Windows thread.
    for(auto& c:contexts)if(c.fiber==fiber)return &c;
    for(auto& c:contexts)if(!c.call){c.fiber=fiber;c.mask=0;c.subject=-1;return &c;}
    if(auto* s=memory.load())Add(s->h.excess);
    return nullptr;
}
struct Call {
    Chain* chain{}; U id{},parent{},oldMask{},result{},arg{},caller{};int oldSubject{-1},who{-1};Tap tap{};bool known{};
    Call(Tap t,U actor,U second,U third,U fourth,const void* ret,int identified=-1):arg(actor),tap(t){
        if(!Active(t))return;
        const bool strict=t==World||t==Locator||t==Nav||t==Dispatch||t==Eligible||t==BoundWorld||t==ObjectLocator||t==ChannelLocator;
        int subject=identified>=0?identified:Subject(actor);
        if(strict&&!InWindow(subject))return;
        const auto before=GetLastError();auto* c=Context();
        if(subject<0&&c&&!strict)subject=c->subject;
        const U bit=U{1}<<t;
        if((t==Dispatch||t==Eligible)&&subject>=0&&c&&!(c->mask&bit)){
            struct Seen {U actor{},row{},frame{},selector{};};
            static thread_local Seen recent[2];auto& prev=recent[t==Eligible];
            const U row=t==Dispatch?second:third,selector=t==Dispatch?0:second;
            const U f=frames.load();
            if(prev.actor==actor&&prev.row==row&&prev.selector==selector&&prev.frame==f){SetLastError(before);return;}
            prev={actor,row,f,selector};
        }
        if(!c||subject<0||(c->mask&bit)){SetLastError(before);return;}
        Charge cost(frames.load());
        if(!OptionalBudget(cost.budget,memory.load()->h.frequency)){SetLastError(before);return;}
        chain=c;who=subject;parent=c->call;oldMask=c->mask;oldSubject=c->subject;
        id=++nextCall;c->call=id;c->mask|=bit;c->subject=subject;
        const U base=memory.load()->h.base, address=Word(ret);
        caller=address>=base&&address-base<0x10000000?address-base:0;
        Edge(static_cast<H>(Enter+static_cast<unsigned>(t)),static_cast<H>(who+1),id,parent,{actor,second,third,fourth,caller});
        const auto& body=bodies[who];
        if(body.action.load())Data(ActorLife,body.action.load(),body.actionGen.load(),body.id.load(),body.generation.load(),body.body.load());
        SetLastError(before);
    }
    template<class T>T Result(T v){result=Returned(v);known=true;return v;}
    void Data(H kind,U a,U b=0,U c=0,U d=0,U e=0,H flags=0)const{
        if(id)Edge(kind,flags,id,parent,{a,b,c,d,e});
    }
    ~Call(){if(chain){
        const auto err=GetLastError();Charge cost(frames.load());Edge(static_cast<H>(Exit+static_cast<unsigned>(tap)),static_cast<H>((who+1)|(known?16:0)),id,parent,{result,arg,caller,err});
        chain->call=parent;chain->mask=oldMask;chain->subject=oldSubject;SetLastError(err);
    }}
};
inline void CurrentData(Tap tap,H event,H flags,const std::array<U,5>& values){
    if(!Active(tap))return;
    auto* c=Context();if(c&&c->call&&(c->mask&(U{1}<<tap)))Edge(event,flags,c->call,0,values);
}
struct PosePair {PoseSlot parts[2];};
inline bool SubmitPose(PosePair& pair){
    auto* s=memory.load();if(!s)return false;
    Charge cost(frames.load());if(!cost.Allow(*s,2)){Add(s->h.pendingLost);return false;}
    const U first=Append(s->h.rings[8],s->poses,pair.parts,2);
    if(first){Add(s->h.poseQueued);Add(s->h.poseDrained);}
    return first!=0;
}
inline void Frame(){
    auto* s=memory.load();if(!s)return;
    gameThread.store(GetCurrentThreadId());const U frame=frames.load();auto& old=budgets[frame%4];
    auto& next=budgets[(frame+1)%4];next.records=0;next.ticks=0;next.skips=0;frames.store(frame+1);
    const auto drainStart=Now();
    if(currentScope.load()&&old.records.load()&&!(frame%32))
        Edge(Timebase,0,0,0,{GetTickCount64(),frame,drainStart},currentScope.load());
    const U us=(old.ticks.load()+Now()-drainStart)*1000000/s->h.frequency;
    const unsigned active=old.records.load()?1u:0u;
    ++histogram[active][(std::min)(us,U{251})];Maximum(maxUs[active],us);
}
inline void Finish(){if(auto* s=memory.load())Set(s->h.closed,1);}
}
