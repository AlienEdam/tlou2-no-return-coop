#pragma once
#include "clicker_reaction.hpp"
#include "gunshot_draw_tap.hpp"
#include "standing_draw.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::gunshot_draw {
struct Watch {
    clicker_reaction::Key key{};
    Id scope{},actor{},entity{},handle{},control{},clip{},began{};
    unsigned generation{};Id stockClip{};
    bool operator==(const Watch&)const=default;
};
struct Graph {
    Id serial{},frame{},rig{};
    Writer writer{};
    Fact contributes{};
    Id end{},begin{},fingerprint{};unsigned count{};Fact observedSymbol{},observedStock{};
};
struct Slot {
    std::atomic<Watch> watch{};
    std::atomic<Id> through{},nativeOpportunity{},coreWriteFrame{},uncertainFrame{},preservedFrame{};
    std::atomic<Graph> graph{};
};
inline std::array<Slot,32> watches{};
using standing_draw::Fingerprint;
template<class Read=standing_draw::Memory>
inline bool ProgramMatches(unsigned lane,const Graph& graph,Id rig,Id frame,
                           const standing_draw::Asset* fit=nullptr,Id body=0,Read read={}){
    if(!graph.serial||!graph.end||graph.rig!=rig||graph.frame!=frame||graph.end!=player_draw::NR_ProgramEnd[lane].load()||
       graph.serial!=player_draw::NR_ProgramSerial[lane].load())return false;
    thread_local std::array<std::uint32_t,1280> words;
    return graph.count&&graph.count<=words.size()&&read.Bytes(graph.begin,words.data(),graph.count*4ull)&&
           graph.fingerprint==Fingerprint(std::span<const std::uint32_t>(words).first(graph.count))&&
           (!fit||standing_draw::Current(standing_draw::Words(words).first(graph.count),*fit,body,rig,read))&&
           graph.serial==player_draw::NR_ProgramSerial[lane].load();
}
template<class Read=standing_draw::Memory>
inline bool ProgramCompleted(unsigned lane,const Graph& graph,Id rig,Id frame,
                             const standing_draw::Asset* fit=nullptr,Id body=0,Read read={}){
    return graph.serial==player_draw::NR_CompletedProgram[lane].load()&&ProgramMatches(lane,graph,rig,frame,fit,body,read);
}
inline bool Completed(unsigned i,const Graph& graph,Id rig,Id frame){
    return ProgramCompleted(i+2,graph,rig,frame);
}
template<class Read=standing_draw::Memory>
inline Graph ReadGraph(const Watch& w,Id frame,Id ctx,Id list,Id result,bool peer,Id& terminator,Id* singleClip=nullptr,
                       const standing_draw::Asset* fit=nullptr,Read read={}){
    if(fit&&(!*fit||fit->name!=w.clip||singleClip))return {};
    Id base{},resource{},rig{},model{},hier{},mirror{};unsigned count{},hierarchy{};
    if(!frame||!result||!read(list,base)||!base||result<=base||(result-base)%4||
       !read(list+12,count)||!read(ctx,resource)||!resource||!read(w.actor+0x1c0,rig)||!rig||
       !read(rig+0x28,model)||model!=resource||!read(resource+0x50,hier)||!hier||
       !read(rig+0xd8,mirror)||mirror!=hier||!read(hier+4,hierarchy)||!hierarchy)return {};
    const auto first=(result-base)/4-1;
    thread_local std::array<std::uint32_t,1280> words;
    if(first>=count||count-first<4||count-first>words.size())return {};
    const auto n=static_cast<size_t>(count-first);
    if(!read.Bytes(result-4,words.data(),n*4)||words[n-2]!=0x00020004u)return {};
    Id firstSymbol{};bool mixed{};
    standing_draw::Match match;
    const auto present=player_draw::OutputLayer(std::span<const std::uint32_t>(words).first(n),[&](Id asset){
        if(fit&&asset==fit->art){
            if(hierarchy!=fit->bodyHierarchy||!match.Test(*fit,w.actor,rig,resource,asset,read))
                return Fact::Unknown;
            return Fact::Yes;
        }
        Id data{},symbol{};unsigned authored{};
        if(!asset||!read(asset+0x18,symbol)||!symbol||!read(asset+0x38,data)||!data||
           !read(data+4,authored)||authored!=hierarchy||(fit&&symbol==fit->name)){mixed=true;return Fact::Unknown;}
        if(singleClip){
            if(!firstSymbol)firstSymbol=symbol;
            mixed|=symbol!=firstSymbol;
            return Fact::Yes;
        }
        return symbol==w.clip?Fact::Yes:Fact::No;
    },true);
    if(singleClip&&present==Fact::Yes&&!mixed)*singleClip=firstSymbol;
    Fact observed=present;
    if(w.key.serial&&present==Fact::Unknown&&!singleClip){
        // Diagnose the signed symbol in the completed graph. Rig eligibility and
        // native playback still use the strict result above.
        observed=player_draw::RecordedLayer(std::span<const std::uint32_t>(words).first(n),[&](Id asset){
            Id symbol{};
            if(!read(asset+0x18,symbol)||!symbol)return Fact::Unknown;
            return symbol==w.clip?Fact::Yes:Fact::No;
        });
    }
    Fact stock=Fact::Unknown;
    if(observed==Fact::No&&w.stockClip&&w.stockClip!=w.clip)
        stock=player_draw::RecordedLayer(std::span<const std::uint32_t>(words).first(n),[&](Id asset){
            Id symbol{};
            if(!asset||!read(asset+0x18,symbol)||!symbol)return Fact::Unknown;
            return symbol==w.stockClip?Fact::Yes:Fact::No;
        });
    terminator=base+4ull*(count-2);
    return {0,frame,rig,peer?Writer::Peer:Writer::Native,present,terminator,result-4,
            Fingerprint(std::span<const std::uint32_t>(words).first(n)),static_cast<unsigned>(n),observed,stock};
}
inline Sample VisibleOutput(unsigned i,Id rig,Id frame,Id tick,bool commandMode){
    const auto& slot=watches[i];const auto graph=slot.graph.load();Sample result{frame,tick};
    if(slot.coreWriteFrame.load()==frame)result.writer=Writer::Core;
    else if(slot.uncertainFrame.load()!=frame&&commandMode&&Completed(i,graph,rig,frame)){
        result.writer=graph.writer;result.clip=graph.contributes;result.observedSymbol=graph.observedSymbol;result.observedStock=graph.observedStock;result.keptCore=slot.preservedFrame.load()==frame;
    }
    return result;
}
inline void Disarm(unsigned i){
    const auto bit=std::uint32_t{1}<<i;
    activeMask.fetch_and(~bit);
    watches[i].through.store(0);
    watches[i].nativeOpportunity.store(0);
    watches[i].watch.store({});
    player_draw::NR_ProgramSerial[i+2].fetch_add(1);
    player_draw::NR_ProgramEnd[i+2].store(0);
    player_draw::NR_WoundPrograms.fetch_and(~bit);
}
inline void Reset(){
    auto mask=activeMask.load();
    while(mask){const auto i=std::countr_zero(mask);Disarm(i);mask&=mask-1;}
}
inline void Expire(Id now){
    auto mask=activeMask.load();
    while(mask){
        const auto i=std::countr_zero(mask);
        if(now>watches[i].through.load())Disarm(i);
        mask&=mask-1;
    }
}
inline void Arm(unsigned i,const Watch& watch,Id now){
    if(i>=watches.size())return;
    auto& slot=watches[i];
    if(slot.watch.load()!=watch){
        Disarm(i);slot.graph.store({});slot.coreWriteFrame.store(0);slot.uncertainFrame.store(0);
        slot.preservedFrame.store(0);slot.watch.store(watch);
    }
    slot.through.store(now+clicker_reaction::StunSearch::windowMs);
    activeMask.fetch_or(std::uint32_t{1}<<i);
}
template<class Match>
inline int Find(Id now,Match matches){
    auto mask=activeMask.load(std::memory_order_acquire);
    while(mask){
        const auto i=std::countr_zero(mask);
        if(now<=watches[i].through.load()&&matches(watches[i].watch.load()))return i;
        mask&=mask-1;
    }
    return -1;
}
// A reported phase alone cannot displace a streamed command. One ordinary
// native build is eligible only after a completed peer graph omitted this clip.
inline bool OfferNative(const clicker_reaction::Row& r,const clicker_reaction::Playback& p,Id now){
    return (p.state==clicker_reaction::Presentation::Witness||p.state==clicker_reaction::Presentation::Stock)&&!r.draw.contribution.frame&&
           r.draw.peerMissFrame&&
           now>=r.peerAt&&now-r.peerAt<clicker_reaction::StunSearch::windowMs;
}
}
