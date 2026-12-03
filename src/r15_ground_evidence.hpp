#pragma once
#include "r15_audio_identity.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iterator>
#include <mutex>
#include <string>

namespace standalone::r15_ground_evidence {
using r15_audio::identity::Body;
using r15_audio::identity::Id;
using r15_audio::identity::Read;
enum class Route : unsigned {Capture, ReceiverNative, Received, MatchedNative, Played, MatchedRelay, Expired, AnimationFoot, Pending, StationaryGaitSuppressed, Count};
inline constexpr const char* names[]{"ownerCapture","observerNativeSpawn","signedReceive","matchedNative","signedPlayed","matchedRelay","signedExpired","animationFootRecord","signedBankPending","stationaryGaitSuppressed"};
static_assert(std::size(names)==static_cast<unsigned>(Route::Count));
struct Row {
    Id tick{},origin{},matched{},cue{},joint{},serial{},actor{},binding{},owner{};
    Id scope{};unsigned encounter{},generation{},rig{},mode{};int still{-1};float blend{};
    bool host{};Route route{};unsigned processGeneration{};std::int64_t processState{-1};unsigned nativeSite{};
};
struct Motion {
    std::array<float,3> anchor{};
    Id sampled{},moved{};
    void Observe(std::uintptr_t actor,Id now){
        if(sampled&&now>=sampled&&now-sampled<40)return;
        std::array<float,3> pos{};
        if(!actor||!Read(actor+0x130,pos)||!std::all_of(pos.begin(),pos.end(),[](float x){return std::isfinite(x)&&std::fabs(x)<100000.f;})){
            sampled=moved=0;return;
        }
        float d2{};for(unsigned i=0;i<3;++i){const float d=pos[i]-anchor[i];d2+=d*d;}
        if(!sampled||now<sampled||now-sampled>500||d2>=.0025f){anchor=pos;moved=now;}
        sampled=now;
    }
    int StationaryMs(Id now)const{
        if(!sampled||now<sampled||now-sampled>200||now<moved)return -1;
        return static_cast<int>((std::min)(now-moved,Id{60000}));
    }
};
template<std::size_t N> struct Ring {
    std::array<Row,N> values{};Id count{};
    void Add(const Row& row){values[count++%N]=row;}
};
using Counts=std::array<Id,static_cast<unsigned>(Route::Count)>;
struct History {Ring<96> recent;Ring<48> atRest,hideout;Counts counts{},hideoutCounts{};};
class Journal {
    std::mutex lock_;
    Body mine_{},peer_{};Motion local_,remote_;
    bool host_{};Id version_{},boundAt_{};unsigned encounter_{};
    History history_;std::atomic<Id> missed_{};
public:
    void Unbind(){std::lock_guard guard(lock_);mine_={};peer_={};boundAt_=0;}
    Id PeerVersion(Body body){
        std::unique_lock guard(lock_,std::try_to_lock);
        return guard&&body&&body==peer_?version_:0;
    }
    void Bind(bool host,Id version,unsigned encounter,Body mine,Body peer,std::uintptr_t local,std::uintptr_t remote,Id now){
        std::unique_lock guard(lock_,std::try_to_lock);if(!guard)return;
        if(version_!=version||mine!=mine_||peer!=peer_){local_={};remote_={};}
        host_=host;version_=version;encounter_=encounter;boundAt_=now;mine_=mine;peer_=peer;
        local_.Observe(local,now);remote_.Observe(remote,now);
    }
    void Add(Route route,Body body,Id now,Id cue,Id joint,Id serial=0,Id origin=0,Id matched=0,unsigned mode=0,
             Id binding=0,Id owner=0,unsigned rig=0,float blend=0.f,unsigned processGeneration=0,std::int64_t processState=-1,Id requiredVersion=0,unsigned nativeSite=0){
        std::unique_lock guard(lock_,std::try_to_lock);if(!guard){++missed_;return;}
        if(!body||(requiredVersion&&version_!=requiredVersion)||now<boundAt_||now-boundAt_>500||(route==Route::Capture?body!=mine_:body!=peer_))return;
        Row row{now,origin,matched,cue,joint,serial,body.id,binding,owner,version_,encounter_,body.generation,rig,mode,
                (body==mine_?local_:remote_).StationaryMs(now),blend,host_,route,processGeneration,processState,nativeSite};
        ++history_.counts[static_cast<unsigned>(route)];history_.recent.Add(row);
        if(row.still>=250)history_.atRest.Add(row);
        if(!encounter_){++history_.hideoutCounts[static_cast<unsigned>(route)];history_.hideout.Add(row);}
    }
    History Snapshot(){std::lock_guard guard(lock_);return history_;}
    std::string Status(){
        const auto copy=Snapshot();
        const auto n=[](auto value){return std::to_string(value);};
        const auto rows=[&](const auto& ring){std::string out="[";
            const auto len=(std::min)(ring.count,static_cast<Id>(ring.values.size()));
            for(Id i=ring.count-len;i<ring.count;++i){const auto& r=ring.values[i%ring.values.size()];if(out.size()>1)out+=',';
                out+="[\""+std::string(names[static_cast<unsigned>(r.route)])+"\","+n(r.tick)+","+n(r.origin)+","+n(r.matched)+","+
                    n(r.cue)+","+n(r.joint)+","+n(r.serial)+","+n(r.actor)+","+n(r.generation)+","+n(r.scope)+","+n(r.encounter)+","+
                    n(r.host?1:2)+","+n(r.still)+","+n(r.mode)+","+n(r.binding)+","+n(r.owner)+","+n(r.rig)+","+n(r.blend)+","+n(r.processGeneration)+","+n(r.processState)+","+n(r.nativeSite)+"]";
            }return out+"]";
        };
        const auto counts=[&](const Counts& c){std::string out="{";for(unsigned i=0;i<c.size();++i){if(i)out+=',';out+='\"'+std::string(names[i])+"\":"+n(c[i]);}return out+"}";};
        return "{\"schema\":1,\"fields\":[\"route\",\"uptimeMs\",\"estimatedOriginMs\",\"matchedMs\",\"cueOrClip\",\"joint\",\"signedSerial\",\"actorId\",\"generation\",\"bindingVersion\",\"encounter\",\"localSeat\",\"rootStillMs\",\"attachmentMode\",\"boundId\",\"ownerId\",\"displayHierarchy\",\"recordBlend\",\"soundGeneration\",\"soundState\",\"nativeSiteRva\"],\"writerBusy\":"+n(missed_.load())+",\"counts\":"+counts(copy.counts)+",\"hideoutCounts\":"+counts(copy.hideoutCounts)+",\"recent\":"+rows(copy.recent)+",\"atRest\":"+rows(copy.atRest)+",\"hideoutRecent\":"+rows(copy.hideout)+"}";
    }
};
inline Journal journal;
} // namespace standalone::r15_ground_evidence
