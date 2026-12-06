#pragma once
#include "melee_trace.hpp"
#include "evaluated_pose_runs.hpp"

namespace standalone::melee_trace {
enum Window : unsigned {Entry=1,Evaluated=2,Full=4,Contact=8,Remove=16,Last=32,OrdinaryDraw=64,Following=128};
inline D Label(const char* label){
    if(!label)return 0;
    D h=2166136261u;for(unsigned i=0;i<96&&label[i];++i)h=(h^static_cast<unsigned char>(label[i]))*16777619u;return h;
}
struct Key {U scope{},wire{},episode{},move{},spawner{},host{},guest{},ordinal{},channel{},ticket{},stage{},pairWire{};};
struct View {Key key;U actor{},id{},generation{},writer{},reason{},clip{},phaseWeight{},mask{},through{},start{},slot{},observer{};};
struct WindowBuffer {
    using Words=std::array<U,sizeof(View)/sizeof(U)>;
    std::array<std::atomic<U>,std::tuple_size_v<Words>> words{};
    std::atomic<U> version{},poseRender{},lastRender{},lastWindow{},landmarks{},firstOrdinary{},ordinaryFrame{},ordinaryWriter{};
    std::array<std::atomic<U>,4> ordinaryPose{};
    bool Get(View& v)const{
        const auto n=version.load(std::memory_order_acquire);if(!n||(n&1))return false;
        Words w{};for(size_t i=0;i<w.size();++i)w[i]=words[i].load(std::memory_order_relaxed);
        if(version.load(std::memory_order_acquire)!=n)return false;
        v=std::bit_cast<View>(w);return true;
    }
    void Put(View v){
        U n=version.load();if((n&1)||!version.compare_exchange_strong(n,n+1)){if(auto* s=memory.load())Add(s->h.pendingLost);return;}
        const auto w=std::bit_cast<Words>(v);
        for(size_t i=0;i<w.size();++i)words[i].store(w[i],std::memory_order_relaxed);
        version.store(n+2,std::memory_order_release);
    }
};
inline WindowBuffer windows[2];
template<class P> inline void Coordinates(std::array<U,21>& data,unsigned i,const P& pose){
    data[i]=Bits(pose.position[0],pose.position[1]);data[i+1]=Bits(pose.position[2],pose.rotation[0]);
    data[i+2]=Bits(pose.rotation[1],pose.rotation[2]);data[i+3]=Bits(pose.rotation[3]);
}
inline bool MaySample(){
    const auto* s=memory.load();if(!s)return false;
    const auto& b=budgets[frames.load()%4];
    if(b.records.load()+2<=64&&b.ticks.load()<s->h.frequency/4000)return true;
    if(!budgets[frames.load()%4].skips.fetch_add(1))Add(memory.load()->h.limited);
    return false;
}
template<class P> inline bool Draw(const View& v,unsigned role,U render,const P& pose,H mask,U at,const P* destination=nullptr){
    if(!v.key.scope||!render||role>1||!v.actor||!v.generation||!MaySample())return false;
    Charge cost(frames.load());auto& w=windows[role];U old=w.lastRender.load();
    if(old==render||!w.lastRender.compare_exchange_strong(old,render))return false;
    const U snapshot=++nextCall;PosePair pair{};const auto& k=v.key;
    auto& one=pair.parts[0];auto& two=pair.parts[1];const U q=Now();
    one.p={0,0,Geometry,0,q};two.p={0,0,Geometry,1,q};
    one.v={snapshot,2,k.scope,k.wire,k.episode,k.move,k.spawner,k.host,k.guest,k.ordinal,k.channel,k.ticket,k.stage,
        render,role,v.id,v.generation,mask,v.writer,v.reason,at};
    two.v={snapshot,2,v.actor,v.clip,v.phaseWeight,U(destination!=nullptr)};
    Coordinates(two.v,6,pose);if(destination)Coordinates(two.v,10,*destination);
    two.v[14]=k.pairWire;
    return SubmitPose(pair);
}
template<class P> inline void ExistingDraw(unsigned role,U scope,U actor,U id,unsigned generation,U render,const P& rig,U at,H extra=0){
    if(role>1||!memory.load()||!render)return;
    View v{};if(!windows[role].Get(v)||v.key.scope!=scope||v.actor!=actor||v.id!=id||v.generation!=generation)return;
    if(at<v.start||at>v.through)return;
    auto mask=static_cast<H>(v.mask|extra);
    auto& w=windows[role];auto first=w.firstOrdinary.load();
    if(mask&OrdinaryDraw){
        const auto writerFrame=w.ordinaryFrame.load();
        if(!writerFrame||render<writerFrame||render-writerFrame>2)return;
        if(!first){w.firstOrdinary.compare_exchange_strong(first,render);first=w.firstOrdinary.load();}
        if(render>first+2)return;
        mask=static_cast<H>(render==first?OrdinaryDraw:Following);
        v.writer=w.ordinaryWriter.load();
        P dest{};std::array<float,8> coord{};
        for(unsigned j=0;j<4;++j){const auto bits=w.ordinaryPose[j].load();std::memcpy(coord.data()+2*j,&bits,8);}
        for(unsigned i=0;i<3;++i)dest.position[i]=coord[i];
        for(unsigned i=0;i<4;++i)dest.rotation[i]=coord[3+i];
        if(writerFrame==w.ordinaryFrame.load())Draw(v,role,render,rig,mask,at,&dest);
        return;
    }
    if(!mask)return;
    const auto prior=w.landmarks.fetch_or(mask);
    mask=static_cast<H>(mask&~prior);
    if(mask&&!Draw(v,role,render,rig,mask,at)){
        View current{};if(w.Get(current)&&current.id==v.id&&current.generation==v.generation&&
            current.key.scope==v.key.scope&&current.key.ticket==v.key.ticket&&current.key.stage==v.key.stage)
            w.landmarks.fetch_and(~U{mask});
    }
}
template<class Stage,class Bodies,class Layers> inline void PairWindow(U scope,U now,const Stage& s,const Bodies& bodies,
        bool owner,bool released,float weight,const Layers& layers,const char* writer,const char* reason,U pairedWire=0){
    if(!memory.load())return;
    const U wire=s.ticket.playerWire?s.ticket.playerWire:s.ticket.infectedWire;
    Key k{scope,wire,0,s.move,s.target.spawner,s.target.host,s.target.guest,s.target.occurrence,
        U(s.ticket.playerWire!=0),s.ticket.allocation,s.stage,pairedWire};
    for(unsigned role=0;role<2;++role){
        const auto& b=bodies[role];if(!b.actor||!b.id||!b.generation)continue;
        auto& window=windows[role];View prior{};const bool known=window.Get(prior)&&prior.key.scope==scope&&prior.key.stage==s.stage&&
            prior.key.ticket==k.ticket&&prior.key.host==k.host&&prior.key.guest==k.guest&&prior.key.move==k.move&&prior.id==b.id&&prior.generation==b.generation;
        if(known&&!released&&layers[role]<0&&weight<0&&prior.clip&&std::bit_cast<float>(static_cast<D>(prior.phaseWeight))>=0)continue;
        const U mask=released?Last:(!known?Entry:0u)|(layers[role]>=0?Evaluated:0u)|(weight==1.f?Full:0u);
        const U label=Label(writer),why=Label(reason);
        if(known&&prior.mask==mask&&prior.writer==label&&prior.reason==why&&prior.key.wire==wire&&prior.key.pairWire==pairedWire&&
           (owner||layers[role]<0||(prior.start==now&&prior.phaseWeight==Bits(layers[role],weight))))continue;
        const View v{k,b.actor,b.id,b.generation,label,why,s.clips[role],Bits(layers[role],weight),mask,now+125,now,b.slot,U(!owner)};
        if(!known){window.landmarks=0;window.firstOrdinary=0;}
        if(released&&(!known||!(prior.mask&Last)))window.firstOrdinary=0;
        window.Put(v);
        if(known&&prior.mask==mask&&prior.writer==label&&prior.key.wire==wire)continue;
        Edge(Ticket,static_cast<H>(role|(owner?2:0)),s.action,s.stage,{s.ticket.allocation,s.ticket.playerWire,s.ticket.infectedWire,
            Pack(s.ticket.generation[0],s.ticket.generation[1]),s.target.host},scope);
        Edge(PoseWindow,static_cast<H>(role),s.action,s.stage,{wire,mask,label,why,v.phaseWeight},scope);
        Edge(Binding,static_cast<H>(role),s.action,s.stage,{b.actor,b.id,b.slot,b.generation,s.clips[role]},scope);
        if(!role)Edge(Reference,0,s.action,s.stage,{Bits(s.reference.position[0],s.reference.position[1]),
            Bits(s.reference.position[2],s.reference.rotation[0]),Bits(s.reference.rotation[1],s.reference.rotation[2]),
            Bits(s.reference.rotation[3],s.ticket.referencePhase),Bits(s.seconds[0],s.seconds[1])},scope);
    }
}
inline void DebitWindow(U scope,U host,U guest){
    if(!memory.load())return;
    for(auto& w:windows){View v{};if(!w.Get(v)||v.key.scope!=scope||v.key.host!=host||v.key.guest!=guest)continue;
        v.mask|=Contact;v.start=GetTickCount64();v.through=v.start+125;w.Put(v);
    }
}
inline void Mark(unsigned mask,U subject=0){
    if(!memory.load())return;
    for(auto& w:windows){View v{};if(w.Get(v)&&v.key.scope==currentScope.load()&&(!subject||v.actor==subject||v.id==subject)){
        const U now=GetTickCount64();v.mask=mask;v.start=now;v.through=now+125;w.Put(v);
    }}
}
template<class P> inline void OrdinaryTarget(unsigned role,U scope,U actor,U generation,U now,U writer,U render,const P& target){
    if(role>1||!memory.load())return;
    View v{};auto& w=windows[role];
    if(!w.Get(v)||v.key.scope!=scope||v.actor!=actor||v.generation!=generation||!(v.mask&(Last|Remove|OrdinaryDraw|Following)))return;
    std::array<U,21> words{};Coordinates(words,0,target);
    for(unsigned j=0;j<4;++j)w.ordinaryPose[j]=words[j];
    w.ordinaryWriter=writer;w.ordinaryFrame=render;
    if(v.mask==OrdinaryDraw)return;
    v.mask=OrdinaryDraw;v.start=now;v.through=now+125;v.writer=writer;w.Put(v);
}
}
