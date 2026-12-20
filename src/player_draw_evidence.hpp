#pragma once
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <span>
#include <sstream>
#include <vector>

namespace standalone::player_draw {
using Id=std::uint64_t;
enum class Fact : unsigned char { Unknown, No, Yes };
inline Fact Fault(Fact layer,Fact reference){
    if(layer==Fact::No||reference==Fact::Yes)return Fact::Yes;
    return layer==Fact::Yes&&reference==Fact::No?Fact::No:Fact::Unknown;
}
inline const char* Json(Fact f){return f==Fact::Yes?"true":f==Fact::No?"false":"null";}
// Follow producers to the delivered slot. Unsupported operators or unresolved
// resources leave that draw unknown. A stationary non-reference clip still contributes.
template<class Resolve>
Fact OutputLayer(std::span<const std::uint32_t> words,Resolve bodyClip,bool exactClip=false){
    std::array<Fact,64> slot{};
    if(words.size()<4||words[0]!=0x00020003u||!words[1]||words[1]>slot.size())return Fact::Unknown;
    const auto count=words[1];
    for(size_t at=2;at<words.size();){
        const auto* c=words.data()+at;const auto n=c[0]>>16,op=c[0]&0xffffu;
        if(!n||n>words.size()-at)return Fact::Unknown;
        if(op==4)return n==2&&at+n==words.size()?slot[0]:Fact::Unknown;
        if(op==7&&n>=6&&c[4]<count){
            const auto asset=Id{c[2]}|(Id{c[3]}<<32);
            slot[c[4]]=asset&&std::isfinite(std::bit_cast<float>(c[5]))?bodyClip(asset):Fact::Unknown;
        }else if(op==13&&n==2&&c[1]<count)slot[c[1]]=Fact::No;
        else if((op==8||op==9)&&n>=6&&c[1]<count&&c[2]<count&&c[3]<count){
            const float weight=std::bit_cast<float>(c[5]);const auto a=slot[c[1]],b=slot[c[2]];
            if(exactClip&&((op==8&&n!=6)||(op==9&&n!=12)||c[4]!=1))return Fact::Unknown;
            if(!std::isfinite(weight)||weight<0||weight>1)return Fact::Unknown;
            if(weight==0||a==b)slot[c[3]]=a;
            else if(op==9)slot[c[3]]=Fact::Unknown;
            else if(weight==1)slot[c[3]]=b;
            else slot[c[3]]=a==Fact::Yes||b==Fact::Yes?Fact::Yes:Fact::Unknown;
        }else if(exactClip&&((op>=0x1b&&op<=0x1d)||(op==0xf&&n>=3&&c[1]<count&&c[2]<count))){ /* No pose output. */ }
        else if(!((op==10||op==11)&&n==2&&c[1]<count))return Fact::Unknown;
        at+=n;
    }
    return Fact::Unknown;
}
// Diagnostic only. Follow the completed body graph without changing recovery decisions.
inline Fact BlendFacts(unsigned op,unsigned mode,float w,bool same,Fact a,Fact b,bool assumeFeatherCoverage){
    auto out=Fact::Unknown;
    if(mode==1||mode==2){
        const bool additive=mode==2;
        if(w==0||same)out=a;
        else if(a==Fact::No&&b==Fact::No)out=Fact::No;
        else if(a==Fact::Yes&&(additive||w<1))out=Fact::Yes;
        else if(op==8||assumeFeatherCoverage){
            if(!additive&&w==1)out=b;
            else if(b==Fact::Yes)out=Fact::Yes;
        }
        // A nonzero feather mask can still exclude every body channel
        // supplied by the overlay. Its presence alone proves nothing.
    }
    return out;
}
template<class Value,class Resolve,class Snapshot,class Blend>
Value RecordedOutput(std::span<const std::uint32_t> words,Resolve resolve,Snapshot snapshot,bool& complete,Value unknown,Value no,Blend blend,unsigned* outputWriter=nullptr){
    complete=false;
    std::array<Value,64> slots{};
    if(words.size()<4||words.front()!=0x20003||!words[1]||words[1]>slots.size())return unknown;
    const auto count=words[1];
    for(size_t at=2;at<words.size();){
        const auto* c=words.data()+at;
        const auto op=c[0]&0xffffu,n=c[0]>>16;
        if(!n||n>words.size()-at)return unknown;
        if(op==4){
            complete=n==2&&at+n==words.size();
            return complete?slots[0]:unknown;
        }
        if(op==7&&n==6&&c[4]<count){
            const auto asset=Id{c[2]}|(Id{c[3]}<<32);
            if(outputWriter&&c[4]==0)*outputWriter=op;
            const float phase=std::bit_cast<float>(c[5]);
            if(!asset||!std::isfinite(phase))slots[c[4]]=unknown;
            else if constexpr(requires { resolve(asset,phase); })slots[c[4]]=resolve(asset,phase);
            else slots[c[4]]=resolve(asset);
        }else if(op==15&&n==4&&c[1]<count&&c[2]<count){
            if(outputWriter&&c[2]==0)*outputWriter=op;
            slots[c[2]]=slots[c[1]];
        }else if((op==11||op==13)&&n==2&&c[1]<count){
            if(outputWriter&&c[1]==0)*outputWriter=op;
            slots[c[1]]=no;
        }else if((op==0x21||op==0x22)&&n==4&&c[1]<count){
            const auto node=Id{c[2]}|(Id{c[3]}<<32);
            const auto fact=snapshot(node,op==0x22,slots[c[1]]);
            if(outputWriter&&op==0x21&&c[1]==0)*outputWriter=op;
            if(op==0x21)slots[c[1]]=fact;
        }else if((op==8||op==9)&&n==(op==8?6u:12u)&&c[1]<count&&c[2]<count&&c[3]<count){
            const float w=std::bit_cast<float>(c[5]);
            if(!std::isfinite(w)||w<0||w>1)return unknown;
            const auto a=slots[c[1]],b=slots[c[2]];
            if(outputWriter&&c[3]==0)*outputWriter=op;
            slots[c[3]]=blend(op,c[4],w,c[1]==c[2],a,b);
        }else if(op==25&&n>=4){
            const auto kind=Id{c[2]}|(Id{c[3]}<<32);
            // These IK modifiers work on existing pose slots. Other plugins have opaque outputs.
            if(!((n==10&&(kind==0xae11f3fb9eb0b934ULL||kind==0x1af9425621463f95ULL))||
                 (n==16&&kind==0x0bd2e9d87d2e194aULL)))return unknown;
        }else if(!((op==10&&n==2&&c[1]<count)||
                    (op==0x1b&&n==4)||(op==0x1c&&n==2)||(op==0x1d&&n==6)))return unknown;
        at+=n;
    }
    return unknown;
}
template<class Resolve,class Snapshot>
Fact RecordedLayer(std::span<const std::uint32_t> words,Resolve resolve,Snapshot snapshot,bool& complete,bool assumeFeatherCoverage=false,unsigned* outputWriter=nullptr){
    return RecordedOutput(words,resolve,snapshot,complete,Fact::Unknown,Fact::No,
        [&](unsigned op,unsigned mode,float w,bool same,Fact a,Fact b){return BlendFacts(op,mode,w,same,a,b,assumeFeatherCoverage);},outputWriter);
}
template<class Resolve>
Fact RecordedLayer(std::span<const std::uint32_t> words,Resolve resolve){
    bool complete{};
    return RecordedLayer(words,resolve,[](Id,bool,Fact){return Fact::Unknown;},complete);
}
inline Fact NearReferenceRotation(const std::array<float,12>& a,const std::array<float,12>& b){
    float aa=0,bb=0,dot=0;
    for(unsigned i=4;i<8;++i){aa+=a[i]*a[i];bb+=b[i]*b[i];dot+=a[i]*b[i];}
    if(!(aa>.98f&&aa<1.02f&&bb>.98f&&bb<1.02f))return Fact::Unknown;
    // abs(dot) is cos(half the local angular difference). Allow eight degrees.
    return std::abs(dot)>=0.99756405f*std::sqrt(aa*bb)?Fact::Yes:Fact::No;
}
inline Fact ReferenceJoint(const std::array<float,12>& a,const std::array<float,12>& b){
    float aa=0.f,bb=0.f,dot=0.f;
    for(unsigned i=0;i<12;++i){
        if(i==3||i==11)continue;
        if(!std::isfinite(a[i])||!std::isfinite(b[i]))return Fact::Unknown;
        if(i>=4&&i<8){aa+=a[i]*a[i];bb+=b[i]*b[i];dot+=a[i]*b[i];}
    }
    if(!(aa>.98f&&aa<1.02f&&bb>.98f&&bb<1.02f))return Fact::Unknown;
    for(unsigned i: {0u,1u,2u,8u,9u,10u})if(std::abs(a[i]-b[i])>0.0001f)return Fact::No;
    return std::abs(dot)/std::sqrt(aa*bb)>=0.999999f?Fact::Yes:Fact::No;
}
struct Watch {Id scope{},episode{},wire{},move{},through{};bool ended{};bool operator==(const Watch&)const=default;};
using EndPass=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t);
extern "C" {
    extern std::atomic<Id> NR_ProgramEnd[100],NR_ProgramSerial[100],NR_CompletedProgram[100],NR_ProgramCaller;
    extern std::atomic<std::uint32_t> NR_DeathPrograms,NR_WoundPrograms,NR_HumanPrograms;
    extern EndPass NR_StockProgramEnd;
    std::uintptr_t __fastcall NR_ObserveProgramEnd(std::uintptr_t,std::uintptr_t);
}
// The finalizer scans 32 dynamically assigned programs after the fixed lanes.
// Human jobs take the first free slot, a standing bite takes the last free one.
inline constexpr unsigned FirstDynamicProgram=67;
inline std::atomic<unsigned> claimedPrograms{};
inline bool ClaimProgram(unsigned i){return !(claimedPrograms.fetch_or(1u<<i)&(1u<<i));}
inline void ReleaseProgram(unsigned i){claimedPrograms.fetch_and(~(1u<<i));}
enum class BaseRoute : unsigned char { Unknown, Stock, Fresh, Held, Bind, SignedRole, RoleHold, Recovery };
inline const char* BaseName(BaseRoute route){
    constexpr const char* names[]{"unobserved","stock or other builder","received sample","saved sample",
                                  "startup bind list","signed role","held signed role","recovery sample"};
    return names[static_cast<unsigned>(route)];
}
struct BaseSample {BaseRoute route{};unsigned publication{},emptyOutputWriter{};};
struct Graph {Id actor{},generation{},frame{},rig{},scope{},wire{},serial{};Fact layer{};bool bodyPredicate{},maskPredicate{};BaseSample base{};};
inline std::array<std::atomic<Watch>,2> watches{};
inline std::array<std::atomic<Graph>,2> graphs{};
// Independent wire counters on the two senders cannot order one another.
inline std::atomic<Watch> ownerPartnerWatch{};
inline Watch DrawWatch(unsigned seat,Id now){
    auto watch=watches[seat].load();
    if(seat==1&&(!watch.scope||now>watch.through)){
        const auto owner=ownerPartnerWatch.load();
        if(owner.scope&&now<=owner.through)return owner;
    }
    return watch;
}
inline void Offer(unsigned seat,Watch watch,Id now){
    auto prior=watches[seat].load();
    if(prior.scope==watch.scope&&prior.wire>watch.wire)return;
    // A signed finisher may run to its 15-second controller watchdog. Keep its two-second tail.
    watch.through=now+(watch.ended?2000:17000);watches[seat].store(watch);
}
inline Fact PartialReference(Fact upper,Fact whole){
    if(upper==Fact::No||whole==Fact::Yes)return Fact::No;
    return upper==Fact::Yes&&whole==Fact::No?Fact::Yes:Fact::Unknown;
}
enum class LayerEvidence : unsigned char { NoJob, Unclassified, Incomplete, UnknownSource, BodyPredicate, MaskPredicate, Classified };
inline const char* Name(LayerEvidence reason){
    switch(reason){
        case LayerEvidence::NoJob:return "no matching builder on this render";
        case LayerEvidence::Unclassified:return "program unclassified or binding changed";
        case LayerEvidence::Incomplete:return "program completion unobserved";
        case LayerEvidence::UnknownSource:return "completed with unresolved blend, snapshot or producer";
        case LayerEvidence::BodyPredicate:return "body asset identity or receiver hierarchy unverified";
        case LayerEvidence::MaskPredicate:return "feather mask coverage on the delivered body unverified";
        case LayerEvidence::Classified:return "completed and classified";
    }
    return "unknown";
}
struct Row {
    Watch stage{};Id actor{},handle{},generation{},first{},last{},firstTick{},lastTick{};
    unsigned seat{};Fact visible{},layer{},reference{},ordinary{},upperReference{};LayerEvidence layerEvidence{};BaseSample base{};unsigned lastPublication{},repeated{};
};
class Journal {
    std::mutex guard_;
    std::vector<Row> rows_;
    std::array<size_t,2> last_{SIZE_MAX,SIZE_MAX};
    std::atomic<Id> lost_{};
public:
    void Draw(const Row& r){
        std::unique_lock lock(guard_,std::try_to_lock);if(!lock){++lost_;return;}
        const auto i=last_[r.seat];
        if(i<rows_.size()){
            auto& p=rows_[i];
            if(p.stage==r.stage&&p.actor==r.actor&&p.handle==r.handle&&p.generation==r.generation&&p.visible==r.visible&&
               p.base.route==r.base.route&&p.base.emptyOutputWriter==r.base.emptyOutputWriter&&p.layerEvidence==r.layerEvidence&&p.upperReference==r.upperReference&&p.layer==r.layer&&p.reference==r.reference&&p.ordinary==r.ordinary&&r.first>=p.last&&r.first-p.last<=1){
                if(r.first>p.last&&r.base.route==BaseRoute::Fresh&&r.base.publication==p.lastPublication)++p.repeated;
                p.lastPublication=r.base.publication;p.last=r.first;p.lastTick=r.firstTick;return;
            }
        }
        if(rows_.size()>=16384){++lost_;return;}
        last_[r.seat]=rows_.size();rows_.push_back(r);rows_.back().lastPublication=r.base.publication;
    }
    std::string Report(){
        std::vector<Row> rows;{std::lock_guard lock(guard_);rows=rows_;}
        std::ostringstream out;out<<"{\"lost\":"<<lost_.load()<<",\"runs\":[";
        for(size_t i=0;i<rows.size();++i){
            if(i)out<<',';const auto& r=rows[i];const auto& s=r.stage;
            out<<"{\"scope\":"<<s.scope<<",\"episode\":"<<s.episode<<",\"wire\":"<<s.wire<<",\"move\":"<<s.move
               <<",\"end\":"<<(s.ended?"true":"false")<<",\"physical\":"<<(r.seat==0?"true":"false")
               <<",\"body\":"<<r.actor<<",\"handle\":"<<r.handle<<",\"generation\":"<<r.generation<<",\"firstRender\":"<<r.first
               <<",\"lastRender\":"<<r.last<<",\"firstTick\":"<<r.firstTick<<",\"lastTick\":"<<r.lastTick
               <<",\"ordinaryController\":"<<Json(r.ordinary)<<",\"visible\":"<<Json(r.visible)<<",\"contributingLayer\":"<<Json(r.layer)<<",\"referencePose\":"<<Json(r.reference)<<",\"upperBodyNearReference\":"<<Json(r.upperReference)<<",\"partialReferencePose\":"<<Json(PartialReference(r.upperReference,r.reference))<<",\"layerEvidence\":\""<<Name(r.layerEvidence)<<"\""
               <<",\"baseRoute\":\""<<BaseName(r.base.route)<<"\",\"firstPublication\":"<<r.base.publication
               <<",\"lastPublication\":"<<r.lastPublication<<",\"repeatedSampleDraws\":"<<r.repeated
               <<",\"emptyOutputWriterOpcode\":"<<r.base.emptyOutputWriter<<",\"drawnEmptyOrReference\":"<<Json(r.visible==Fact::Yes?Fault(r.layer,r.reference):Fact::Unknown)<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
