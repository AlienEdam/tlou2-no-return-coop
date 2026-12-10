#pragma once
#include "human_clip_retarget.hpp"
#include <map>
#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <cmath>
#include <span>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::human_clip {
struct Life {
    Id scope{},hostBoot{},guestBoot{},spawner{},host{},guest{};
    unsigned run{},encounter{},ordinal{},generation{};
    auto operator<=>(const Life&)const=default;
    explicit operator bool()const{return scope&&hostBoot&&guestBoot&&hostBoot!=guestBoot&&spawner&&host&&guest&&run&&encounter&&generation;}
};
struct Asset {
    Id address{},clip{};
    unsigned source{},hierarchy{},valid{};
    bool operator==(const Asset&)const=default;
};
template<class Read> Asset Inspect(Id address,Read read){
    Asset a{address};if(!address)return a;
    if(read(address+0x18,a.clip))a.valid|=1;
    if(read(address+0x50,a.source))a.valid|=2;
    Id data{};if(read(address+0x38,data)&&data&&read(data+4,a.hierarchy))a.valid|=4;
    return a;
}
enum class Rejection {Empty,UnreadableName,Name,UnreadableSource,Source,Data,Hierarchy,Accepted};
constexpr std::array refusalNames{"empty","unreadable SID","wrong SID","unreadable source","source mismatch","unreadable asset data","authored hierarchy","accepted"};
inline Rejection Predicate(const Asset& a,Id clip,unsigned source,unsigned hierarchy){
    if(!a.address)return Rejection::Empty;
    if(!(a.valid&1))return Rejection::UnreadableName;
    if(a.clip!=clip)return Rejection::Name;
    if(!(a.valid&2))return Rejection::UnreadableSource;
    if(a.source!=source)return Rejection::Source;
    if(!(a.valid&4))return Rejection::Data;
    return a.hierarchy!=hierarchy?Rejection::Hierarchy:Rejection::Accepted;
}
struct RawCandidates {
    Id clip{},exact{},base{},baseTable{};
    unsigned source{},slot{},layerCount{};bool assetLookup{},layerReadable{},layerLimit{};
    std::array<Id,32> layer{},table{};
};
struct Selection {Id asset{};Decision decision{Decision::NoTableAsset};};
// A global exact hit may explain a miss. Only the bound actor's returned base
// or layer asset can authorize a new operand, even if the global pointer agrees.
template<class Read,class Check>
Selection FromActorTables(const RawCandidates& raw,Rig body,float phase,bool stock,Read read,Check prove){
    Selection out{};
    const auto visit=[&](Id table,Id address){
        if(!table||!address)return false;
        const auto a=Inspect(address,read);
        switch(Predicate(a,raw.clip,raw.source,body.hierarchy)){
        case Rejection::Accepted: return false; // the ordinary strict lookup already owns these
        case Rejection::Hierarchy:
            if(!stock)out.decision=Decision::Strict;
            else if(!ClipFits(address,a.hierarchy,phase,read))out.decision=Decision::Data;
            else out.decision=prove(Pair{raw.source,a.hierarchy,body});
            if(out.decision==Decision::Mapped){out.asset=address;return true;}
            break;
        case Rejection::Name: if(out.decision==Decision::NoTableAsset)out.decision=Decision::WrongSid;break;
        case Rejection::Source: if(out.decision==Decision::NoTableAsset)out.decision=Decision::WrongSource;break;
        default: if(out.decision==Decision::NoTableAsset)out.decision=Decision::Data;break;
        }
        return false;
    };
    if(!visit(raw.baseTable,raw.base))
        for(unsigned i=0;i<raw.layerCount;++i)if(visit(raw.table[i],raw.layer[i]))break;
    return out;
}
struct LookupTotals {
    struct Row {std::atomic<Id> key{};std::array<std::atomic<Id>,decisionNames.size()> reasons{};};
    std::array<Row,64> rows{};
    std::atomic<Id> overflow{},completed{},matching{},different{},required{},lifeChanges{},bufferRefusals{};
    void Note(unsigned source,unsigned target,Decision why){
        const auto key=(Id(source)<<32)|target;
        if(!key)return;
        const auto start=(source^(target>>12))%rows.size();
        for(unsigned i=0;i<rows.size();++i){
            auto& row=rows[(start+i)%rows.size()];
            Id expected=0;
            if(row.key.load(std::memory_order_relaxed)==key||
               row.key.compare_exchange_strong(expected,key,std::memory_order_relaxed)||expected==key){
                row.reasons[static_cast<unsigned>(why)].fetch_add(1,std::memory_order_relaxed);return;
            }
        }
        ++overflow;
    }
    void Write(std::ostream& out)const{
        out<<",\"rigPairs\":[";bool comma=false;
        for(const auto& row:rows){
            const Id key=row.key.load();if(!key)continue;
            if(comma)out<<',';comma=true;
            out<<"{\"source\":"<<(key>>32)<<",\"body\":"<<static_cast<unsigned>(key)<<",\"reasons\":{";
            Id accepted{},refused{};bool next=false;
            for(unsigned i=0;i<row.reasons.size();++i){
                const auto n=row.reasons[i].load();if(!n)continue;
                if(next)out<<',';next=true;out<<std::quoted(decisionNames[i])<<':'<<n;
                if(i<=static_cast<unsigned>(Decision::Mapped))accepted+=n;else refused+=n;
            }
            out<<"},\"accepted\":"<<accepted<<",\"refused\":"<<refused<<'}';
        }
        out<<"],\"rigPairOverflow\":"<<overflow.load()<<",\"completedGuestDraws\":"<<completed.load()
           <<",\"matchingFinalLayers\":"<<matching.load()<<",\"differentFinalLayers\":"<<different.load()
           <<",\"requiredMissDraws\":"<<required.load()<<",\"lifeChangedAtSubmit\":"<<lifeChanges.load()
           <<",\"bufferRefusals\":"<<bufferRefusals.load();
    }
};
inline LookupTotals totals;
// Preserve each missing producer until a required consumer actually reads it.
// The same rewrites as ClipFallback discard optional overlays before propagation.
struct Dependencies {
    std::array<unsigned,64> masks{};std::array<RawCandidates,16> misses{};unsigned count{};
    void Reset(){masks.fill(0);count=0;}
    void Missing(const RawCandidates& raw){
        if(raw.slot>=masks.size())return;
        masks[raw.slot]=1u<<count; // The last bit records a producer beyond the sample budget.
        if(count<misses.size())misses[count++]=raw;
    }
    unsigned Required(const unsigned* c)const{
        const auto op=c[0]&65535;
        if(op==4)return masks[0];
        if(op==0x19&&(c[0]>>16)>=8)return masks[0]|(c[6]<64?masks[c[6]]:0)|(c[7]<64?masks[c[7]]:0);
        return 0;
    }
    void Command(const unsigned* c){
        const auto op=c[0]&65535;
        if(op==7&&c[4]<64)masks[c[4]]=0;
        else if(op==13&&c[1]<64)masks[c[1]]=0;
        else if((op==8||op==9)&&c[1]<64&&c[2]<64&&c[3]<64)masks[c[3]]=masks[c[1]]|masks[c[2]];
        else if(op==0xf&&c[1]<64&&c[2]<64)masks[c[2]]|=masks[c[1]];
    }
};
struct Tokens {std::array<unsigned,8> ids{};unsigned count{};};
struct Candidate {Id table{};Asset asset{};};
struct Operand {Asset asset{};unsigned slot{};float frame{};};
struct Stock {
    std::array<Operand,32> ops{};unsigned count{},omitted{},retargetOps{};
    bool native{},completed{};
};
template<class Read> Stock ReadStock(std::span<const unsigned> words,Read read){
    Stock out{};
    if(words.size()<4||words[0]!=0x20003)return out;
    for(std::size_t i=0;i<words.size();){
        const auto n=words[i]>>16,op=words[i]&65535;
        if(!n||n>words.size()-i)return {};
        if(op==0x1a)++out.retargetOps;
        if(op==7&&n==6){
            const auto p=Id(words[i+2])|(Id(words[i+3])<<32);
            if(out.count<out.ops.size())out.ops[out.count++]={Inspect(p,read),words[i+4],std::bit_cast<float>(words[i+5])};
            else ++out.omitted;
        }
        if(op==4){out.native=n==2&&i+n==words.size();return out;}
        i+=n;
    }
    return {};
}
struct Sample {
    Life life{};Id frame{},binding{},look{},clip{};unsigned source{},slot{},consumer{},signedRig{},signedHierarchy{},signedJoints{},rig{},hierarchy{},joints{};
    const char* package{};unsigned indexedKiB{};Residency resident{};bool assetLookup{},layerReadable{},layerLimit{};
    std::array<Candidate,34> candidates{};unsigned count{};Stock stock{};
};
enum class Cause {Unknown,NotLoaded,Rejected,StockUsed};
constexpr std::array causeNames{"unresolved","not loaded","candidate rejected","stock used requested asset"};
inline Cause Classify(const Sample& s){
    for(unsigned i=0;i<s.count;++i){
        const auto& a=s.candidates[i].asset;
        const auto reason=Predicate(a,s.clip,s.source,s.hierarchy);
        if(reason==Rejection::Source||reason==Rejection::Hierarchy||((a.valid&1)&&a.clip==s.clip&&reason==Rejection::Data))
            return Cause::Rejected;
    }
    if(s.stock.native&&s.stock.completed)for(unsigned i=0;i<s.stock.count;++i){
        const auto& a=s.stock.ops[i].asset;
        if(a.valid==7&&a.clip==s.clip&&a.source==s.source)return Cause::StockUsed;
    }
    return s.resident==Residency::Absent?Cause::NotLoaded:Cause::Unknown;
}
inline void WriteAsset(std::ostream& out,const Asset& a){
    out<<"{\"asset\":"<<a.address<<",\"clip\":"<<a.clip<<",\"source\":"<<a.source<<",\"authoredHierarchy\":"<<a.hierarchy<<",\"readMask\":"<<a.valid<<'}';
}
class Journal {
    std::mutex mutex_;
    std::array<Sample,192> samples_{};unsigned used_{};Id scope_{};
    std::atomic<Id> busy_{},full_{},repeat_{},untracked_{},lifeLimit_{};
public:
    void Untracked(){++untracked_;}
    template<class Fill> void Miss(const Life& life,Id frame,const RawCandidates& raw,Tokens& tokens,Fill fill){
        if(!life||!raw.clip||!frame)return;
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard){++busy_;return;}
        if(life.scope<scope_)return;
        if(life.scope!=scope_){scope_=life.scope;used_=0;}
        unsigned seen{},lifeCount{};Id last{};
        for(unsigned i=0;i<used_;++i){
            const auto& s=samples_[i];
            if(s.life!=life)continue;
            ++lifeCount;
            if(s.clip==raw.clip&&s.source==raw.source){++seen;last=s.frame;}
        }
        if(seen>=2||(seen&&frame<=last+30)){++repeat_;return;}
        if(lifeCount>=64){++lifeLimit_;return;}
        if(tokens.count>=tokens.ids.size()||used_==samples_.size()){++full_;return;}
        auto& s=samples_[used_];s={};s.life=life;s.frame=frame;s.clip=raw.clip;s.source=raw.source;s.slot=raw.slot;
        fill(s);tokens.ids[tokens.count++]=++used_;
    }
    void Witness(const Tokens& tokens,const Life& life,Id frame,const Stock* stock){
        if(!tokens.count)return;
        std::unique_lock guard(mutex_,std::try_to_lock);if(!guard){++busy_;return;}
        for(unsigned i=0;i<tokens.count;++i){
            const auto token=tokens.ids[i];if(!token||token>used_)continue;
            auto& s=samples_[token-1];if(s.life!=life||s.frame!=frame)continue;
            if(stock)s.stock=*stock;else if(s.stock.native)s.stock.completed=true;
        }
    }
    std::string Json(){
        std::vector<Sample> rows;
        {std::lock_guard guard(mutex_);rows.assign(samples_.begin(),samples_.begin()+used_);}
        std::map<std::string_view,std::pair<unsigned,unsigned>> missing;
        std::map<std::pair<Life,Id>,bool> draws;
        unsigned classified{};std::ostringstream out;
        out<<"{\"lookup\":"<<std::quoted(stockMode.load()?"stock":"strict")
           <<",\"stockPlaybackAvailable\":"<<(retargetImage.load()?"true":"false");
        totals.Write(out);out<<",\"samples\":[";
        for(std::size_t i=0;i<rows.size();++i){
            const auto& s=rows[i];const auto& l=s.life;const auto cause=Classify(s);
            classified+=cause!=Cause::Unknown;
            auto draw=draws.try_emplace({s.life,s.frame},true).first;
            draw->second=draw->second&&cause!=Cause::Unknown;
            if(s.resident==Residency::Absent&&s.package){auto& bank=missing[s.package];++bank.first;bank.second=s.indexedKiB;}
            if(i)out<<',';
            out<<"{\"scope\":"<<l.scope<<",\"hostBoot\":"<<l.hostBoot<<",\"guestBoot\":"<<l.guestBoot<<",\"run\":"<<l.run
               <<",\"encounter\":"<<l.encounter<<",\"spawner\":"<<l.spawner<<",\"occurrence\":"<<l.ordinal<<",\"hostId\":"<<l.host
               <<",\"guestId\":"<<l.guest<<",\"generation\":"<<l.generation<<",\"frame\":"<<s.frame<<",\"binding\":"<<s.binding
               <<",\"look\":"<<s.look<<",\"signedBody\":["<<s.signedRig<<','<<s.signedHierarchy<<','<<s.signedJoints
               <<"],\"actualBody\":["<<s.rig<<','<<s.hierarchy<<','<<s.joints<<"],\"source\":"<<s.source
               <<",\"clip\":"<<s.clip<<",\"producerSlot\":"<<s.slot<<",\"requiredConsumer\":"<<s.consumer<<",\"package\":"
               <<std::quoted(s.package?s.package:"")<<",\"resident\":"
               <<(s.resident==Residency::Unknown?"null":s.resident==Residency::Resident?"true":"false")
               <<",\"cause\":"<<std::quoted(causeNames[static_cast<unsigned>(cause)])<<",\"layerTableScan\":"
               <<std::quoted(!s.layerReadable?"unavailable":s.layerLimit?"bounded":"visited")<<",\"candidates\":[";
            for(unsigned n=0;n<s.count;++n){
                const auto& c=s.candidates[n];if(n)out<<',';
                out<<"{\"tier\":"<<std::quoted(n==0?"exact":n==1?"base":"layer")<<",\"table\":"<<c.table<<",\"item\":";
                WriteAsset(out,c.asset);
                const auto reason=n&&!s.assetLookup?"actor table lookup unavailable":n==1&&!c.table?"base table unavailable":
                    refusalNames[static_cast<unsigned>(Predicate(c.asset,s.clip,s.source,s.hierarchy))];
                bool used=false;
                if(s.stock.native&&s.stock.completed&&c.asset.address)for(unsigned k=0;k<s.stock.count;++k)
                    used|=s.stock.ops[k].asset==c.asset;
                out<<",\"predicate\":"<<std::quoted(reason)<<",\"sameAsCompletedStockOperand\":"<<(used?"true":"false")<<'}';
            }
            out<<"],\"stockBuilt\":"<<(s.stock.native?"true":"false")<<",\"op04Completed\":"<<(s.stock.completed?"true":"false")
               <<",\"retargetOps\":"<<s.stock.retargetOps<<",\"omittedOperands\":"<<s.stock.omitted<<",\"stockOperands\":[";
            for(unsigned n=0;n<s.stock.count;++n){
                const auto& op=s.stock.ops[n];if(n)out<<',';
                out<<"{\"slot\":"<<op.slot<<",\"frame\":";
                if(std::isfinite(op.frame))out<<op.frame;else out<<"null";
                out<<",\"item\":";WriteAsset(out,op.asset);out<<'}';
            }
            out<<"]}";
        }
        const auto classifiedDraws=std::count_if(draws.begin(),draws.end(),[](const auto& entry){return entry.second;});
        out<<"],\"sampled\":"<<rows.size()<<",\"classified\":"<<classified<<",\"sampledRequiredDraws\":"<<draws.size()
           <<",\"classifiedRequiredDraws\":"<<classifiedDraws<<",\"contended\":"<<busy_.load()
           <<",\"atCapacity\":"<<full_.load()<<",\"lifeLimit\":"<<lifeLimit_.load()<<",\"repeatSkipped\":"<<repeat_.load()<<",\"dependencyOverflow\":"<<untracked_.load()
           <<",\"notLoadedPackages\":[";
        bool comma=false;unsigned total{};
        for(const auto& [name,bank]:missing){
            if(comma)out<<',';comma=true;total+=bank.second;
            out<<"{\"name\":"<<std::quoted(name)<<",\"samples\":"<<bank.first<<",\"indexedKiB\":"<<bank.second<<'}';
        }
        out<<"],\"uniqueIndexedKiB\":"<<total<<'}';return out.str();
    }
};
inline Journal journal;
}
