#pragma once
#include "result_trace.hpp"
#include "enemy_copy_decisions.hpp"
#include "infected_matcher_draw.hpp"
#include "enemy_command_trace.hpp"
#include "paired_kill_trace.hpp"
#include "host_motion.hpp"
#include "human_layers.hpp"
#include "infected_continuity.hpp"
#include "human_melee_trace.hpp"
#include "infected_render_evidence.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <compare>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace standalone::enemy_motion {
using Id=std::uint64_t;
using Point=std::array<float,3>;
struct Room {
    Id hostBoot{},guestBoot{};
    unsigned run{},encounter{};
    auto operator<=>(const Room&)const=default;
    explicit operator bool()const{return hostBoot&&guestBoot&&hostBoot!=guestBoot&&run&&encounter;}
};
struct Actor {
    Room room{};
    Id spawner{},hostId{},guestId{};
    unsigned occurrence{},generation{},kind{};
    bool host{};
    Id bodyAddress{},handle{},rigAddress{},model{},segment{};
    auto operator<=>(const Actor&)const=default;
};
inline human_melee_trace::Life TraceLife(const Actor& a){
    return {a.room.hostBoot,a.room.guestBoot,a.room.run,a.room.encounter,a.spawner,a.occurrence,a.hostId,a.guestId};
}
// The infected registry uses 6 for an ambiguous recipe. Only the native actor class proves a human.
inline constexpr unsigned Human=7,Dog=8;
struct HumanSample {
    Id scope{},id{},tick{},behavior{},melee{};
    unsigned generation{},flags{};
    unsigned coverHandle{UINT32_MAX};Id anchor{};Point anchorPosition{};std::array<float,4> anchorFacing{};bool anchorLocated{};
    Point navChoice{};bool navKnown{};
    Point observedRoot{};bool rootKnown{},travelling{};const char* coverAnchorReason{};
};
enum HumanFlags : unsigned { Aware=1, Combat=2, Cover=4, Stun=8, Melee=16, Incomplete=32 };
inline std::array<std::atomic<HumanSample>,128> humanSamples{};
struct Emission {Id scope{},id{},frame{};unsigned generation{};};
inline std::array<std::atomic<Emission>,128> emissions{};
inline thread_local Id streamBody{};
struct StreamWriter {
    Id previous;
    explicit StreamWriter(Id body):previous(streamBody){streamBody=body;}
    ~StreamWriter(){streamBody=previous;}
};
struct Context {
    const char* nav="unobserved";
    const char* writer="unobserved";
    const char* root="unobserved";
    const char* owner="unobserved";
    std::optional<Point> stock,beforeJob;
    Id navFrame{},callerRva{};
};
struct Clock {
    Room room{};
    Id sentUs{},atUs{};
    bool hostReceive{};
    Id segment{};
};
struct Relocation {
    Actor actor{};
    Id frame{},us{};
    const char* cause{};
    const char* nav{};
    Point before{},after{},target{};
    Id navFrame{};
};
// A call's source and destination are sampled separately. The second read is
// the body at matrix entry, or the displayed rig at body-setter entry.
enum class RootAuthority : unsigned { Unobserved, AI, Solo, Signed, Attached, Performer, Participant, Combat, Unreadable, Count };
inline constexpr const char* RootReasons[]{"not inspected","ordinary AI","independent solo controller","signed action",
    "attached physical action","committed performer","native participant or selected target","combat controller","unreadable controller"};
struct RootAction {
    RootAuthority reason=RootAuthority::Unobserved;
    Id move{};
    std::uintptr_t slot{};
    std::uint32_t generation{};
    std::uintptr_t instance{};
    bool otherPlayer{};
    bool Allowed()const{return reason==RootAuthority::AI||reason==RootAuthority::Solo;}
    bool Unknown()const{return reason==RootAuthority::Unreadable||reason==RootAuthority::Unobserved;}
    bool operator==(const RootAction&)const=default;
};
enum class OwnerState : unsigned { Free, Committed, Unknown };
inline constexpr const char* OwnerNames[]{"Free","Committed","Unknown"};
inline OwnerState State(RootAction a){
    return a.Allowed()?OwnerState::Free:a.Unknown()?OwnerState::Unknown:OwnerState::Committed;
}
struct Navigation {const char* action="Unreadable";Id move{};};
struct RootSample {
    Navigation navigation{};
    RootAction owner{RootAuthority::Unreadable};
    const char* solver="unobserved on this frame";
};
// Only registered actors count. A nominated target is not evidence of a pair.
struct MotionPair {
    enum Seat : unsigned { Unknown, Free, Host, Guest } seat{};
    Id slot{},generation{},instance{},move{},player{},playerGeneration{};
    bool enemyFirst{};
    bool Paired()const{return seat==Host||seat==Guest;}
    bool operator==(const MotionPair&)const=default;
};
inline MotionPair (*readMotionPair)(const Actor&){};
inline MotionPair CurrentPair(const Actor& a){
    return readMotionPair&&a.handle&&a.kind!=Dog?readMotionPair(a):MotionPair{};
}
struct Draw {
    Actor actor{};
    Id frame{},us{};
    std::optional<Point> rig;
    Context context{};
    int wireAgeMs=-1;
    bool visible{},alive{};
    std::optional<Point> body,wire;
    std::optional<RootSample> drawState;
    std::optional<float> humanYaw;
    std::optional<std::array<float,4>> humanTraceRotation;
    HumanSample humanState{};
    human_layers::Result layers{};
    bool shooting{};
    host_motion::DrawEvidence hostRoot{};
    std::optional<float> renderedYaw;
    bool infectedRender{};
    infected_render::Frame animation{};
    const char* humanBodyWriter{};const char* humanVisualWriter{};Id bodyWriteFrame{},matrixFrame{};
    bool setterMatch{},matrixMatch{},drawMatch{};std::optional<float> drawnStep;
    const char* renderOwner=nullptr;
    const char* renderWriter=nullptr;
    std::uint8_t humanViewMask{},humanActiveViews{};
    bool humanObjectVisible{},humanRequestedVisible{};Id humanVisibilityTick{},humanVisibilityCaller{};
    unsigned signedHumanStance{};Id stanceSequence{},humanDrawTick{};
    std::optional<std::array<Point,2>> torsoWorld;
    std::optional<std::array<float,2>> rootJointHeights;
    std::optional<std::array<float,2>> rigPostureHeights;
    const char* torsoRefusal{};
    std::optional<std::array<float,4>> rigRotation;
    MotionPair motionPair{};
};
struct WriterCall {
    Actor actor{};
    Id beginUs{},endUs{},firstFrame{},lastFrame{},callerRva{};
    const char* site{};
    bool matrix{};
    Point before{},after{};
    std::optional<Point> submitted,otherAtEntry,navigationResult;
    bool submittedInWorld{};
    RootAction rootAction{};
    std::optional<Point> stockProposal;
    std::optional<RootSample> setterState;
    const char* disposition="observed stock writer";
    bool replaced{};
    const char* humanOrigin{};
    MotionPair pairBefore{},pairAfter{};
};
inline constexpr char RootLocalSetter[]="UpdateRootLocator local pose";
inline constexpr char JobMatrixStore[]="animation job 0x40 matrix commit";
inline constexpr char ActorMatrixStore[]="actor frame group matrix commit";
struct InfectedRootCounts {
    enemy_puppet::Counts copyMotion;
    std::array<std::atomic<Id>,static_cast<unsigned>(RootAuthority::Count)> ownerReads{};
    std::atomic<Id> presentationFrames{},legacyGlideStarts{},largeBufferedEntrances{};
    std::atomic<Id> mapped{}, measured{}, stockOver1m{}, stockAwayOver1m{}, replaced{}, replacedAwayOver1m{};
    std::atomic<Id> noSource{}, localAction{}, unknownAction{}, invalidBinding{}, changed{}, busy{};
    std::atomic<Id> bodyReads{}, bodyOver1m{}, matrixReads{}, matrixOver1m{};
    std::array<std::atomic<Id>,3> replacedFramesByOwner{};
    std::mutex replacementLock;
    Id replacementScope{},replacementFrame{};
    unsigned replacementOwners{};
    // Writers of one archetype can run on different workers in the same render.
    template<class Current> bool CountReplacement(Id scope,Id frame,RootAction owner,Current current){
        const std::lock_guard g(replacementLock);
        if(!current())return false;
        if(scope!=replacementScope||frame!=replacementFrame){
            replacementScope=scope;replacementFrame=frame;replacementOwners=0;
        }
        const auto index=static_cast<unsigned>(State(owner)),bit=1u<<index;
        if(!(replacementOwners&bit)){replacementOwners|=bit;++replacedFramesByOwner[index];}
        return true;
    }
    void Write(std::ostream& out) const {
        out<<"{\"copyMotionFrames\":";
        copyMotion.Write(out);
        out<<",\"ownerReads\":{";
        for(unsigned i=1;i<ownerReads.size();++i){
            if(i>1)out<<',';
            out<<'\"'<<RootReasons[i]<<"\":"<<ownerReads[i];
        }
        out<<"},\"replacedFramesByOwner\":{";
        for(unsigned i=0;i<replacedFramesByOwner.size();++i){
            if(i)out<<',';
            out<<std::quoted(OwnerNames[i])<<':'<<replacedFramesByOwner[i];
        }
        out<<"},\"presentationFrames\":"<<presentationFrames<<",\"legacyGlideStarts\":"<<legacyGlideStarts<<",\"bufferedEntrancesOver1m\":"<<largeBufferedEntrances<<",\"mappedCalls\":"<<mapped<<",\"measuredProposals\":"<<measured
           <<",\"stockFromRigOver1m\":"<<stockOver1m<<",\"stockAwayFromHostOver1m\":"<<stockAwayOver1m
           <<",\"translationsReplaced\":"<<replaced<<",\"awayProposalsReplaced\":"<<replacedAwayOver1m
           <<",\"noFreshHostPair\":"<<noSource<<",\"localAction\":"<<localAction<<",\"unreadableAction\":"<<unknownAction
           <<",\"invalidBindingOrParent\":"<<invalidBinding<<",\"ownershipChanged\":"<<changed<<",\"historyBusy\":"<<busy
           <<",\"bodyReadbacks\":"<<bodyReads<<",\"bodyOver1m\":"<<bodyOver1m
           <<",\"actorMatrixReadbacks\":"<<matrixReads<<",\"actorMatrixOver1m\":"<<matrixOver1m<<'}';
    }
};
inline Id Micros(double ms){
    return std::isfinite(ms)&&ms>0&&ms<1.e14?static_cast<Id>(ms*1000.+.5):0;
}
inline float Distance(const Point& a,const Point& b){
    return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
}
inline const char* Kind(unsigned kind){
    constexpr const char* names[]{"untyped","runner","stalker","clicker","shambler","bloater"};
    return kind==Dog?"dog":kind==Human?"human":kind<std::size(names)?names[kind]:"untyped";
}
inline void WriteRoom(std::ostream& out,const Room& r){
    out<<r.hostBoot<<','<<r.guestBoot<<','<<r.run<<','<<r.encounter;
}
inline void WritePoint(std::ostream& out,const Point& p){
    out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';
}
#include "pair_motion_trace.inl"
struct Batch {
    struct Boundary {Room room;bool opened;Id draws,drops,segment;};
    std::vector<Boundary> boundaries;
    std::vector<Draw> draws;
    std::vector<Clock> clocks;
    struct Glide {Actor actor;Id frame,us;Point from,target,first;};
    std::vector<Glide> glides;
    std::vector<Relocation> relocations;
    std::vector<WriterCall> writers;
    std::vector<MotionEvent> pairMotion;
    human_melee_trace::Batch humanTrace;
    enemy_command_trace::Batch commands;
    paired_kill::Batch kills;
    bool Empty()const{return pairMotion.empty()&&draws.empty()&&clocks.empty()&&relocations.empty()&&boundaries.empty()&&writers.empty()&&glides.empty()&&!humanTrace.present&&commands.Empty()&&kills.Empty();}
    void Clear(){pairMotion.clear();draws.clear();clocks.clear();relocations.clear();boundaries.clear();writers.clear();glides.clear();humanTrace.Clear();commands.Clear();kills.Clear();}
    std::string Encode(Id seq)const{
        std::ostringstream out;
        out.imbue(std::locale::classic());out.precision(std::numeric_limits<float>::max_digits10);
        std::map<Actor,unsigned> ids;
        std::vector<Actor> actors;
        const auto actorId=[&](const Actor& a){
            const auto [it,added]=ids.try_emplace(a,static_cast<unsigned>(actors.size()));
            if(added)actors.push_back(a);
            return it->second;
        };
        std::map<std::string_view,unsigned> labels;
        std::vector<std::string_view> names;
        const auto label=[&](const char* s){
            const auto [it,added]=labels.try_emplace(s,static_cast<unsigned>(names.size()));
            if(added)names.push_back(s);
            return it->second;
        };
        out<<"{\"v\":1,\"batch\":"<<seq<<",\"draws\":[";
        bool comma=false;
        for(const auto& d:draws){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(d.actor)<<','<<d.frame<<','<<d.us<<','<<d.alive<<','<<d.visible<<',';
            if(d.rig)WritePoint(out,*d.rig);else out<<"null";
            out<<','<<label(d.context.nav)<<','<<label(d.context.writer)<<','<<label(d.context.root)
               <<','<<label(d.context.owner)<<','<<d.wireAgeMs;
            for(const auto* value:{&d.body,&d.wire,&d.context.stock,&d.context.beforeJob}){
                out<<',';if(*value)WritePoint(out,**value);else out<<"null";
            }
            out<<','<<d.context.navFrame<<','<<d.context.callerRva<<']';
        }
        if(std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.rootJointHeights.has_value();})){
            out<<"],\"postureHeights\":[";comma=false;
            for(unsigned i=0;i<draws.size();++i){
                const auto& heights=draws[i].rootJointHeights;
                if(!heights)continue;
                if(comma)out<<',';comma=true;
                out<<'['<<i<<','<<(*heights)[0]<<','<<(*heights)[1]<<']';
            }
        }
        if(std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.rigPostureHeights.has_value();})){
            out<<"],\"rigPostureHeights\":[";comma=false;
            for(unsigned i=0;i<draws.size();++i){
                const auto& h=draws[i].rigPostureHeights;
                if(!h)continue;
                if(comma)out<<',';comma=true;
                out<<'['<<i<<','<<(*h)[0]<<','<<(*h)[1]<<']';
            }
        }
        out<<"],\"humanDraws\":[";comma=false;
        for(unsigned i=0;i<draws.size();++i){
            const auto& d=draws[i];if(d.actor.kind!=Human)continue;
            if(comma)out<<',';comma=true;
            out<<'['<<i<<',';
            if(d.humanYaw)out<<*d.humanYaw;else out<<"null";
            const auto& state=d.humanState;
            out<<','<<state.tick<<','<<state.behavior<<','<<state.melee<<','<<state.flags<<','<<d.shooting<<']';
        }
        if(std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.actor.kind==Human;})){
            out<<"],\"humanPresentation\":[";comma=false;
            for(unsigned i=0;i<draws.size();++i){
                const auto& d=draws[i];if(d.actor.kind!=Human)continue;
                const auto& h=d.humanState;if(comma)out<<',';comma=true;
                out<<"{\"draw\":"<<i<<",\"coverHandle\":";if(h.coverHandle!=UINT32_MAX)out<<h.coverHandle;else out<<"null";
                out<<",\"coverEntity\":";if(h.anchor)out<<h.anchor;else out<<"null";
                out<<",\"anchorPosition\":";if(h.anchorLocated)WritePoint(out,h.anchorPosition);else out<<"null";
                out<<",\"anchorFacing\":";if(h.anchorLocated)out<<'['<<h.anchorFacing[0]<<','<<h.anchorFacing[1]<<','<<h.anchorFacing[2]<<','<<h.anchorFacing[3]<<']';else out<<"null";
                out<<",\"navChoice\":";if(h.navKnown)WritePoint(out,h.navChoice);else out<<"null";
                out<<",\"bodyWriter\":"<<std::quoted(d.humanBodyWriter?d.humanBodyWriter:"unavailable")<<",\"bodyFrame\":"<<d.bodyWriteFrame
                   <<",\"visualWriter\":"<<std::quoted(d.humanVisualWriter?d.humanVisualWriter:"unavailable")<<",\"matrixFrame\":"<<d.matrixFrame
                   <<",\"setterMatched\":"<<d.setterMatch<<",\"matrixMatched\":"<<d.matrixMatch<<",\"drawMatched\":"<<d.drawMatch
                   <<",\"drawnStep\":";if(d.drawnStep)out<<*d.drawnStep;else out<<"null";
                if(d.humanDrawTick){
                    out<<",\"drawTick\":"<<d.humanDrawTick<<",\"viewMask\":"<<unsigned(d.humanViewMask)
                       <<",\"activeViews\":"<<unsigned(d.humanActiveViews)<<",\"objectVisible\":"<<d.humanObjectVisible;
                    if(d.humanVisibilityTick)out<<",\"visibilityRequestTick\":"<<d.humanVisibilityTick
                        <<",\"visibilityRequestCaller\":"<<d.humanVisibilityCaller<<",\"requestedVisible\":"<<d.humanRequestedVisible;
                }
                  if(d.torsoWorld){
                      out<<",\"pelvisWorld\":";WritePoint(out,(*d.torsoWorld)[0]);
                      out<<",\"neckWorld\":";WritePoint(out,(*d.torsoWorld)[1]);
                  }else {
                      out<<",\"pelvisWorld\":null,\"neckWorld\":null";
                      if(d.torsoRefusal)out<<",\"torsoRefusal\":"<<std::quoted(d.torsoRefusal);
                  }
                if(h.coverAnchorReason)out<<",\"coverAnchorRead\":"<<std::quoted(h.coverAnchorReason);
                if(d.stanceSequence)out<<",\"hostStanceSequence\":"<<d.stanceSequence<<",\"hostStance\":"<<d.signedHumanStance;
                out<<",\"localAiBehavior\":"<<h.behavior<<",\"localAiMove\":"<<h.melee<<",\"localAiFlags\":"<<h.flags<<",\"aiSampleTick\":"<<h.tick;
                out<<",\"animation\":";human_layers::Write(out,d.layers);out<<'}';
            }
        }
        if(std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.hostRoot.owner!=nullptr;})){
            out<<"],\"hostRootDraws\":[";comma=false;
            for(unsigned i=0;i<draws.size();++i){
                const auto& h=draws[i].hostRoot;if(!h.owner)continue;
                if(comma)out<<',';comma=true;
                out<<"{\"draw\":"<<i<<",\"owner\":\""<<h.owner<<"\",\"writer\":\""<<h.writer<<"\",\"pose\":\""<<h.phase<<'"';
                if(h.signedBy)out<<",\"signedBy\":\""<<h.signedBy<<'\"';
                for(unsigned n=0;n<h.fields.size();++n)out<<",\""<<host_motion::EvidenceFields[n]<<"\":"<<h.fields[n];
                out<<",\"phaseCounts\":[";
                for(unsigned n=0;n<h.phases.size();++n){if(n)out<<',';out<<h.phases[n];}
                out<<"],\"proposed\":";if(h.haveProposal)WritePoint(out,h.proposed);else out<<"null";
                out<<",\"submitted\":";if(h.haveSubmission)WritePoint(out,h.submitted);else out<<"null";
                out<<",\"correction\":";
                if(h.haveProposal&&h.haveSubmission)WritePoint(out,Point{h.submitted[0]-h.proposed[0],h.submitted[1]-h.proposed[1],h.submitted[2]-h.proposed[2]});
                else out<<"null";
                out<<",\"finalDisplacement\":";
                if(h.haveSubmission&&draws[i].rig){const auto& r=*draws[i].rig;
                    WritePoint(out,Point{r[0]-h.submitted[0],r[1]-h.submitted[1],r[2]-h.submitted[2]});
                }else out<<"null";
                const auto rotate=[&](const auto& q,bool known){
                    if(!known){out<<"null";return;}out<<'['<<q[0]<<','<<q[1]<<','<<q[2]<<','<<q[3]<<']';
                };
                out<<",\"proposedRotation\":";rotate(h.proposedRotation,h.haveProposal);
                out<<",\"submittedRotation\":";rotate(h.submittedRotation,h.haveSubmission);
                host_timing::WriteTiming(out,h.timing);out<<'}';
            }
        }
        if(std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.infectedRender;})){
            out<<"],\"infectedRenderDraws\":[";comma=false;
            for(unsigned i=0;i<draws.size();++i){
                const auto& d=draws[i];if(!d.infectedRender)continue;
                if(comma)out<<',';comma=true;
                const auto& f=d.animation;
                out<<"{\"draw\":"<<i<<",\"yaw\":";
                if(d.renderedYaw)out<<*d.renderedYaw;else out<<"null";
                const auto labelOrNull=[&](const char* value){if(value)out<<std::quoted(value);else out<<"null";};
                out<<",\"owner\":";labelOrNull(d.renderOwner);
                out<<",\"writer\":";labelOrNull(d.renderWriter);
                out<<",\"arrival\":"<<std::quoted(f.disposition)<<",\"arrivals\":"<<f.arrivals<<",\"refusals\":[";
                for(unsigned n=0;n<f.refusals.size();++n){if(n)out<<',';out<<f.refusals[n];}
                const auto mark=[&](const infected_render::Mark& m){
                    if(!m.sequence)out<<"null";else out<<'['<<m.sequence<<','<<m.capture<<','<<m.hash<<']';
                };
                out<<"],\"stored\":";mark(f.stored);out<<",\"drawn\":";mark(f.drawn);
                if(f.holdEvidence.bracket!=infected_pose_recovery::BracketPath::None){
                    const auto& b=f.holdEvidence;
                    out<<",\"poseBracket\":["<<static_cast<unsigned>(b.bracket)<<','<<b.before<<','<<b.after<<','<<b.target<<','<<b.upperWeight<<']';
                }
                if(f.holdEvidence.reason!=infected_pose_recovery::HoldReason::None){
                    const auto& hold=f.holdEvidence;
                    out<<",\"holdSelection\":["<<static_cast<unsigned>(hold.reason)<<','<<hold.target
                       <<','<<hold.before<<','<<hold.after<<']';
                }
                if(f.terminalOutput)out<<",\"hostTerminalProgram\":true";
                if(f.coreWritten)out<<",\"hostDeathCore\":"<<(f.terminalCore?"true":"false");
                out<<",\"clock\":"<<f.clock<<",\"sourceClock\":"<<f.sourceClock<<",\"hostJobs\":"<<f.hostJobs<<",\"heldJobs\":"<<f.heldJobs<<",\"stockJobs\":"<<f.stockJobs<<'}';
            }
        }
        out<<"],\"relocations\":[";comma=false;
        for(const auto& e:relocations){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(e.actor)<<','<<e.frame<<','<<e.us<<','<<label(e.cause)<<','<<label(e.nav)<<',';
            WritePoint(out,e.before);out<<',';WritePoint(out,e.after);out<<',';WritePoint(out,e.target);out<<','<<e.navFrame<<']';
        }
        out<<"],\"glides\":[";comma=false;
        for(const auto& g:glides){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(g.actor)<<','<<g.frame<<','<<g.us<<',';WritePoint(out,g.from);
            out<<',';WritePoint(out,g.target);out<<',';WritePoint(out,g.first);out<<']';
        }
        out<<"],\"writes\":[";comma=false;
        for(const auto& w:writers){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(w.actor)<<','<<w.beginUs<<','<<w.endUs<<','<<w.firstFrame<<','<<w.lastFrame
               <<','<<w.matrix<<','<<label(w.site)<<','<<w.callerRva<<',';
            WritePoint(out,w.before);out<<',';WritePoint(out,w.after);
            for(const auto* p:{&w.submitted,&w.otherAtEntry,&w.navigationResult}){out<<',';if(*p)WritePoint(out,**p);else out<<"null";}
            out<<','<<w.submittedInWorld<<']';
        }
        out<<"],\"rootActions\":[";comma=false;
        for(unsigned i=0;i<writers.size();++i){
            const auto& w=writers[i];
            if(!w.stockProposal)continue;
            if(comma)out<<',';comma=true;
            out<<'['<<i<<','<<label(RootReasons[static_cast<unsigned>(w.rootAction.reason)])<<','<<w.rootAction.move<<',';
            WritePoint(out,*w.stockProposal);out<<']';
        }
        const auto writeState=[&](unsigned index,const RootSample& sample){
            out<<'['<<index<<','<<label(sample.navigation.action)<<','<<sample.navigation.move<<','
               <<label(OwnerNames[static_cast<unsigned>(State(sample.owner))])<<','
               <<label(RootReasons[static_cast<unsigned>(sample.owner.reason)])<<','<<sample.owner.move<<','<<label(sample.solver);
        };
        out<<"],\"setterStates\":[";comma=false;
        for(unsigned i=0;i<writers.size();++i){
            const auto& w=writers[i];if(!w.setterState)continue;
            if(comma)out<<',';comma=true;writeState(i,*w.setterState);
            out<<','<<w.replaced<<','<<label(w.disposition)<<']';
        }
        out<<"],\"drawStates\":[";comma=false;
        for(unsigned i=0;i<draws.size();++i){
            if(!draws[i].drawState)continue;
            if(comma)out<<',';comma=true;writeState(i,*draws[i].drawState);out<<']';
        }
        out<<"],\"pairMotion\":[";comma=false;
        for(const auto& e:pairMotion){
            if(comma)out<<',';comma=true;
            e.Write(out);
        }
        out<<"],\"actors\":[";comma=false;
        for(const auto& a:actors){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,a.room);
            out<<','<<a.spawner<<','<<a.occurrence<<','<<a.hostId<<','<<a.guestId<<','<<a.generation
               <<','<<std::quoted(Kind(a.kind))<<','<<a.host<<','<<a.bodyAddress<<','<<a.handle
               <<','<<a.rigAddress<<','<<a.model<<','<<a.segment<<']';
        }
        out<<"],\"labels\":[";comma=false;
        for(auto s:names){if(comma)out<<',';comma=true;out<<std::quoted(s);}
        out<<"],\"clocks\":[";comma=false;
        for(const auto& c:clocks){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,c.room);out<<','<<c.sentUs<<','<<c.atUs<<','<<c.hostReceive<<','<<c.segment<<']';
        }
        out<<"],\"rooms\":[";comma=false;
        for(const auto& e:boundaries){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,e.room);out<<','<<e.opened<<','<<e.draws<<','<<e.drops<<','<<e.segment<<']';
        }
        out<<']';commands.Write(out);kills.Write(out);humanTrace.WriteTo(out);infected_matcher::WriteJournal(out);out<<"}\n";return out.str();
    }
};
class Journal {
    std::mutex lock_;
    Room room_{};
    Id roomDraws_{},roomDrops_{},segment_{};
    Batch active_,writing_; // Only the status writer touches writing_ after the swap.
    MotionTrace movement_;
    std::vector<Relocation> detail_;
    std::atomic<Id> observed_{},dropped_{},saved_{},errors_{},batches_{},relocations_{};
    // Backpressure only. Successfully drained batches have no encounter-length limit.
    static constexpr size_t QueueLimit=131072,DetailLimit=4096;
    // Keep the last living identity by rig: the body and model can both move
    // without changing this instance or its handle. The bitset only rejects
    // unrelated engine calls. Every match must pass the exact lookup as well.
    struct WatchRow {Actor actor{};std::optional<Point> lastRig;Id frame{};
        const char* bodyWriter{};const char* visualWriter{};Id bodyFrame{},matrixFrame{},acceptedFrame{};
        Point destination{},matrixPosition{};bool setterMatch{},matrixMatch{};
        MotionLife motion{};
    };
    std::map<Id,WatchRow> watched_;
    // The ordinary watcher can be busy on another actor. Keep a private,
    // read-only human identity by rig so that the trace can still observe stock.
    struct HumanRig {
        Actor current{}; // only the ordinary journal's owner writes this copy
        std::atomic<Id> stamp{},key{};
        std::array<std::atomic<Id>,15> fields{};
        void Set(const Actor& a){
            if(a==current)return;
            ++stamp;
            const std::array<Id,15> data{a.room.hostBoot,a.room.guestBoot,a.room.run,a.room.encounter,a.spawner,
                a.hostId,a.guestId,a.occurrence,a.generation,a.host,a.bodyAddress,a.handle,a.model,a.segment,a.kind};
            for(unsigned i=0;i<data.size();++i)fields[i].store(data[i]);
            key.store(a.rigAddress);current=a;++stamp;
        }
        Actor Read(Id rig)const{
            const auto version=stamp.load();
            if((version&1)||key.load()!=rig)return {};
            std::array<Id,15> a{};for(unsigned i=0;i<a.size();++i)a[i]=fields[i].load();
            if(stamp.load()!=version)return {};
            return {{a[0],a[1],static_cast<unsigned>(a[2]),static_cast<unsigned>(a[3])},
                a[4],a[5],a[6],static_cast<unsigned>(a[7]),static_cast<unsigned>(a[8]),static_cast<unsigned>(a[14]),
                a[9]!=0,a[10],a[11],rig,a[12],a[13]};
        }
    };
    std::array<HumanRig,human_melee_trace::WatchLimit> traceRigs_{};
    void TraceBinding(Actor a,Id us){
        a.segment=segment_;
        HumanRig* empty=nullptr;
        for(auto& s:traceRigs_){
            if(s.current.rigAddress==a.rigAddress||s.current.handle==a.handle){s.Set(a);return;}
            if(!empty&&!s.current.handle)empty=&s;
        }
        if(empty)empty->Set(a);
        else human_melee_trace::journal.Lost(human_melee_trace::WatchFull,human_melee_trace::WriterEvidence,TraceLife(a),0,us,us);
    }
    std::array<std::atomic<Id>,4> rigBits_{};
    static auto RigBit(Id rig){return ((rig>>4)^(rig>>12)^(rig>>20))&255;}
    void Watch(const Draw& d){
        const auto& a=d.actor;
        if((a.host&&a.kind==Dog)||!a.rigAddress||!a.handle||!a.guestId||!a.hostId)return;
        auto it=watched_.find(a.rigAddress);
        if(a.kind==Human&&human_melee_trace::enabled.load(std::memory_order_relaxed))TraceBinding(a,d.us);
        if(!d.alive){
            if(it!=watched_.end()&&SameMotionLife(it->second.actor,a)){
                movement_.Retire(active_.pairMotion,it->second.motion,it->second.actor,d.frame,d.us,"death");
                watched_.erase(it);
            }
            return;
        }
        if(it==watched_.end()&&watched_.size()>=DetailLimit){++writerDrops;return;}
        auto& watch=it==watched_.end()?watched_[a.rigAddress]:it->second;
        if(!SameMotionLife(watch.actor,a)){
            if(watch.actor.handle)movement_.Retire(active_.pairMotion,watch.motion,watch.actor,d.frame,d.us,"replacement");
            watch={};
        }
        watch.actor=a;watch.actor.segment=segment_;watch.frame=d.frame;watch.lastRig=d.visible?d.rig:std::nullopt;
        if(a.kind!=Dog)movement_.Drawn(active_.pairMotion,watch.motion,watch.actor,d);
        const auto bit=RigBit(a.rigAddress);
        if(!(rigBits_[bit/64].load(std::memory_order_relaxed)&(Id{1}<<(bit%64))))
            rigBits_[bit/64].fetch_or(Id{1}<<(bit%64),std::memory_order_relaxed);
    }
public:
    Journal(){
        active_.pairMotion.reserve(MotionTrace::Limit);
        writing_.pairMotion.reserve(MotionTrace::Limit);
    }
    // Movement callbacks can hold the owner lock. Never wait for the journal.
    void PairEdge(Id id,Id handle,unsigned generation,Id frame,Id us,const char* event,const char* writer,
                  Id action,Id move=0,Id peer=0,Id spawner=0,unsigned ordinal=0,Id body=0){
        if(result_trace::Closing())return;
        if(!id||!generation)return;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){++movement_.busy;return;}
        WatchRow* found=nullptr;
        for(auto& [rig,row]:watched_){
            const auto& a=row.actor;
            if(a.kind==Dog||a.generation!=generation||id!=(a.host?a.hostId:a.guestId)||
               (handle&&a.handle!=handle)||(peer&&peer!=(a.host?a.guestId:a.hostId))||
               (spawner&&(spawner!=a.spawner||ordinal!=a.occurrence))||(body&&body!=a.bodyAddress))continue;
            if(found){++movement_.unbound;return;}
            found=&row;
        }
        if(!found){++movement_.unbound;return;}
        const auto live=CurrentPair(found->actor);
        movement_.Edge(active_.pairMotion,found->motion,found->actor,frame,us,event,writer,action,move,live);
        movement_.Sample(active_.pairMotion,found->motion,found->actor,frame,us,live,writer);
        if(!saving.load(std::memory_order_relaxed))active_.pairMotion.clear();
    }
    // Only the file writer empties these batches. Set once at startup, before
    // any callback: without a writer, keep the live identities and drop the rows.
    std::atomic<bool> saving{true};
    size_t Waiting(){
        std::lock_guard g(lock_);
        return active_.draws.size()+active_.clocks.size()+active_.relocations.size()+active_.boundaries.size()+
            active_.writers.size()+active_.glides.size()+active_.pairMotion.size();
    }
    std::atomic<Id> rosterBusy{},unstableReads{};
    std::array<std::atomic<Id>,2> writerCalls{},writerChanges{},writerMetreSteps{};
    std::atomic<Id> rootLocalMetreSteps{},jobMatrixMetreSteps{};
    // Slot 6 is the named Super Stalker. Keep v1 draw records in the existing
    // untyped bucket. The boss census reports the exact name and archetype.
    std::array<InfectedRootCounts,7> infectedRoots;
    std::atomic<Id> writerBusy{},writerInvalid{},writerDrops{};
    struct HumanWriterKey {
        Room room;Id spawner,host,guest;unsigned occurrence,generation;
        auto operator<=>(const HumanWriterKey&)const=default;
    };
private:
    std::mutex humanWriterLock_;
    std::map<HumanWriterKey,std::map<std::string_view,std::array<Id,2>>> humanWriters_;
    std::atomic<Id> humanWriterDrops_{};
public:
    void HumanWriter(const Actor& a,const char* reason,bool moved=false){
        if(result_trace::Closing())return;
        if(a.kind!=Human)return;
        std::unique_lock lock(humanWriterLock_,std::try_to_lock);
        if(!lock){++humanWriterDrops_;return;}
        const HumanWriterKey k{a.room,a.spawner,a.hostId,a.guestId,a.occurrence,a.generation};
        if(humanWriters_.size()>=4096&&!humanWriters_.contains(k)){++humanWriterDrops_;return;}
        auto& counts=humanWriters_[k][reason];++counts[0];counts[1]+=moved;
    }
    void WriteHumanWriters(std::ostream& out){
        decltype(humanWriters_) counts;
        {const std::lock_guard lock(humanWriterLock_);counts=humanWriters_;}
        out<<",\"byArchetype\":{\"human\":{\"dropped\":"<<humanWriterDrops_<<",\"occurrences\":[";
        bool comma=false;
        for(const auto& [k,reasons]:counts){
            if(comma)out<<',';comma=true;out<<"{\"target\":[";WriteRoom(out,k.room);
            out<<','<<k.spawner<<','<<k.occurrence<<','<<k.host<<','<<k.guest<<"],\"generation\":"<<k.generation<<",\"dispositions\":{";
            bool next=false;
            for(const auto& [why,n]:reasons){
                if(next)out<<',';next=true;out<<std::quoted(why)<<":{\"calls\":"<<n[0]<<",\"changedOver1mm\":"<<n[1]<<'}';
            }
            out<<"}}";
        }
        out<<"]}}";
    }
    bool MayWatch(Id rig)const{
        const auto bit=RigBit(rig);
        return rig&&(rigBits_[bit/64].load(std::memory_order_relaxed)&(Id{1}<<(bit%64)));
    }
    bool NeedsDrawState(const Draw& d){
        if(!d.rig||!d.visible)return false;
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g)return true;
        const auto it=watched_.find(d.actor.rigAddress);
        if(it==watched_.end())return false;
        const auto& row=it->second;
        return row.actor.handle==d.actor.handle&&row.actor.generation==d.actor.generation&&
            (row.frame==d.frame||(row.frame+1==d.frame&&row.lastRig&&Distance(*row.lastRig,*d.rig)>1.f));
    }
    Actor WatchedRig(Id rig){
        if(!MayWatch(rig))return {};
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){++writerBusy;return {};}
        const auto it=watched_.find(rig);
        return it==watched_.end()?Actor{}:it->second.actor;
    }
    Actor TraceRig(Id rig){
        if(!MayWatch(rig))return {};
        for(const auto& s:traceRigs_)if(s.key.load(std::memory_order_relaxed)==rig){
            const auto a=s.Read(rig);
            if(!a.handle)human_melee_trace::journal.Collision(human_melee_trace::WriterEvidence);
            return a;
        }
        return {};
    }
    static void TraceWriter(const WriterCall& w){
        if(w.actor.kind==Human&&human_melee_trace::enabled.load(std::memory_order_relaxed)){
            const auto& a=w.actor;
            human_melee_trace::journal.Writer({TraceLife(a),a.bodyAddress,a.handle,a.generation,a.rigAddress,a.model,a.segment,
                w.firstFrame,w.lastFrame,w.beginUs,w.endUs,w.callerRva,w.site,w.matrix,w.submittedInWorld,
                w.before,w.after,w.submitted,w.otherAtEntry,w.humanOrigin});
        }
    }
    void Writer(const WriterCall& w){
        if(result_trace::Closing())return;
        TraceWriter(w);
        const auto channel=static_cast<unsigned>(w.matrix);
        ++writerCalls[channel];
        const auto delta=Distance(w.before,w.after);
        if(w.actor.kind==Human&&w.firstFrame==w.lastFrame){
            std::unique_lock guard(lock_,std::try_to_lock);
            if(guard){
                auto it=watched_.find(w.actor.rigAddress);
                if(it!=watched_.end()){
                    auto& s=it->second;
                    if(s.actor.room==w.actor.room&&s.actor.handle==w.actor.handle&&s.actor.generation==w.actor.generation){
                        if(w.matrix){s.visualWriter=w.site;s.matrixFrame=w.lastFrame;s.matrixPosition=w.after;
                            s.matrixMatch=s.acceptedFrame==w.lastFrame&&Distance(w.after,s.destination)<=.15f;
                        }else{
                            s.bodyWriter=w.humanOrigin?w.humanOrigin:w.site;s.bodyFrame=w.lastFrame;
                            if(w.replaced&&w.site==RootLocalSetter&&w.submitted){
                                s.acceptedFrame=w.lastFrame;s.destination=*w.submitted;s.setterMatch=Distance(w.after,s.destination)<=.15f;
                                s.matrixMatch=s.matrixFrame==w.lastFrame&&Distance(s.matrixPosition,s.destination)<=.15f;
                            }
                        }
                    }
                }
            }
        }
        if(w.actor.kind==Human)HumanWriter(w.actor,w.humanOrigin?w.humanOrigin:"refused: writer unavailable",delta>.001f);
        if(w.actor.kind>0 && w.actor.kind<infectedRoots.size() && w.site==RootLocalSetter){
            ++infectedRoots[w.actor.kind].bodyReads;
            if(delta>1.f)++infectedRoots[w.actor.kind].bodyOver1m;
        }
        if(w.actor.kind>0 && w.actor.kind<infectedRoots.size() && w.site==ActorMatrixStore){
            ++infectedRoots[w.actor.kind].matrixReads;
            if(delta>1.f)++infectedRoots[w.actor.kind].matrixOver1m;
        }
        const bool proposal=w.stockProposal&&w.otherAtEntry&&Distance(*w.stockProposal,*w.otherAtEntry)>.30f;
        const bool quiet=delta<=.001f&&!proposal&&!(w.site==RootLocalSetter&&w.setterState);
        if(quiet&&w.pairBefore.seat==MotionPair::Unknown&&w.pairAfter.seat==MotionPair::Unknown)return;
        if(delta>.001f)++writerChanges[channel];
        if(delta>1.f){
            ++writerMetreSteps[channel];
            if(w.site==RootLocalSetter)++rootLocalMetreSteps;
            if(w.site==JobMatrixStore)++jobMatrixMetreSteps;
        }
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){if(!quiet)++writerDrops;++movement_.busy;return;}
        const auto& a=w.actor;
        const auto it=watched_.find(a.rigAddress);
        if(a.room!=room_||a.segment!=segment_||it==watched_.end()){++writerInvalid;return;}
        const auto& live=it->second.actor;
        if(live.handle!=a.handle||live.generation!=a.generation||live.spawner!=a.spawner||
           live.occurrence!=a.occurrence||live.guestId!=a.guestId||live.hostId!=a.hostId){++writerInvalid;return;}
        if(a.kind!=Dog&&w.firstFrame==w.lastFrame&&w.lastFrame&&SameMotionLife(live,a))
            movement_.Written(active_.pairMotion,it->second.motion,w,delta);
        if(!saving.load(std::memory_order_relaxed)){active_.pairMotion.clear();return;}
        if(quiet)return;
        if(active_.writers.size()>=QueueLimit){++writerDrops;return;}
        active_.writers.push_back(w);
    }
    void SetRoom(Room r){
        if(result_trace::Closing())return;
        std::lock_guard g(lock_);
        if(room_==r)return;
        if(human_melee_trace::enabled.load(std::memory_order_relaxed))
            human_melee_trace::journal.Room({r.hostBoot,r.guestBoot,r.run,r.encounter});
        for(auto& [rig,row]:watched_)movement_.Retire(active_.pairMotion,row.motion,row.actor,row.frame,0,"room closed");
        watched_.clear();for(auto& s:traceRigs_)if(s.current.handle)s.Set({});
        for(auto& bits:rigBits_)bits.store(0,std::memory_order_relaxed);
        const bool keep=saving.load(std::memory_order_relaxed);
        if(!keep)active_.pairMotion.clear();
        if(room_&&keep)active_.boundaries.push_back({room_,false,roomDraws_,roomDrops_,segment_});
        room_=r;roomDraws_=roomDrops_=0;
        if(room_){
            ++segment_;
            if(keep)active_.boundaries.push_back({room_,true,0,0,segment_});
        }
        paired_kill::segment.store(room_?segment_:0);
    }
    Room CurrentRoom(){std::lock_guard g(lock_);return room_;}
    void Timing(bool hostReceive,double echo,double arrival){
        if(result_trace::Closing())return;
        const auto sent=Micros(echo),at=Micros(arrival);
        if(!sent||!at)return;
        std::lock_guard g(lock_);
        if(!room_||!saving.load(std::memory_order_relaxed))return;
        if(active_.clocks.size()>=QueueLimit){++dropped_;return;}
        active_.clocks.push_back({room_,sent,at,hostReceive,segment_});
    }
    void Observe(Draw d,bool confirmedHumanDeath=false){
        if(result_trace::Closing())return;
        if(!d.actor.room||!d.frame||!d.us||!d.actor.generation||!d.actor.spawner)return;
        {
            std::lock_guard g(lock_);
            if(d.actor.room!=room_)return;
            if(d.actor.kind==Human){
                const auto it=watched_.find(d.actor.rigAddress);
                if(it!=watched_.end()){
                    const auto& s=it->second;
                    if(s.actor.room==d.actor.room&&s.actor.handle==d.actor.handle&&s.actor.generation==d.actor.generation){
                        d.humanBodyWriter=s.bodyWriter;d.humanVisualWriter=s.visualWriter;d.bodyWriteFrame=s.bodyFrame;d.matrixFrame=s.matrixFrame;
                        if(s.acceptedFrame==d.frame){d.setterMatch=s.setterMatch;d.matrixMatch=s.matrixMatch&&s.matrixFrame==d.frame;
                            d.drawMatch=d.visible&&d.rig&&d.body&&Distance(*d.rig,s.destination)<=.15f&&Distance(*d.body,s.destination)<=.15f;}
                        if(d.visible&&d.rig&&s.lastRig&&s.frame+1==d.frame)d.drawnStep=Distance(*d.rig,*s.lastRig);
                    }
                }
            }
            Watch(d);
            ++observed_;++roomDraws_;
            if(!saving.load(std::memory_order_relaxed))active_.pairMotion.clear();
            else if(active_.draws.size()>=QueueLimit){
                ++dropped_;++roomDrops_;
                if(d.actor.kind==Human&&!d.actor.host&&d.alive&&continuity::enabled)++continuity::drops;
            }
            else active_.draws.emplace_back(d).actor.segment=segment_;
        }
        if(d.actor.kind==Human&&d.actor.hostId&&d.actor.guestId&&human_melee_trace::enabled.load(std::memory_order_relaxed)){
            const auto& a=d.actor;
            human_melee_trace::journal.Draw({TraceLife(a),a.handle,a.generation,a.rigAddress},a.host,d.frame,d.us,
                d.alive,d.humanState.melee&&(d.humanState.flags&Melee),d.visible?d.rig:std::nullopt,d.humanTraceRotation,confirmedHumanDeath);
        }
    }
    void StartedGlide(const Batch::Glide& event){
        if(result_trace::Closing())return;
        if(!event.actor.room||!event.actor.generation||!event.frame)return;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard||active_.glides.size()>=QueueLimit){++writerDrops;return;}
        if(event.actor.room==room_&&saving.load(std::memory_order_relaxed))active_.glides.emplace_back(event).actor.segment=segment_;
    }
    void Relocated(const Relocation& e){
        if(result_trace::Closing())return;
        if(!e.actor.room||!e.actor.generation)return;
        std::lock_guard g(lock_);
        if(e.actor.room!=room_)return;
        ++relocations_;
        if(detail_.size()<DetailLimit)detail_.push_back(e);
        if(!saving.load(std::memory_order_relaxed))return;
        if(active_.relocations.size()>=QueueLimit){++dropped_;return;}
        active_.relocations.emplace_back(e).actor.segment=segment_;
    }
    template<class Sink,class Extra=std::nullptr_t,class Events=std::nullptr_t>
    void Drain(Sink sink,Extra extra=nullptr,Events events=nullptr){
        if(writing_.Empty()){
            {
                std::lock_guard g(lock_);
                if(active_.Empty()&&!human_melee_trace::journal.Pending()&&!enemy_command_trace::journal.Pending()&&!paired_kill::journal.Pending())return;
                std::swap(writing_,active_);
            }
            human_melee_trace::journal.Take(writing_.humanTrace);
            enemy_command_trace::journal.Take(writing_.commands);
            paired_kill::journal.Take(writing_.kills);
        }
        if(!sink(writing_.Encode(batches_.load()+1))){++errors_;return;}
        if constexpr(!std::is_same_v<Extra,std::nullptr_t>)extra(batches_.load()+1,writing_.draws);
        if constexpr(!std::is_same_v<Events,std::nullptr_t>){
            result_trace::Stats(result_trace::Motion).lost=dropped_.load()+writerDrops.load();
            try{events(batches_.load()+1,writing_);}catch(...){++result_trace::Stats(result_trace::Motion).eventLoss;}
        }
        saved_+=writing_.draws.size();++batches_;writing_.Clear();
    }
    std::string Status(){
        std::vector<Relocation> detail;
        Id count;
        MotionTrace::Summary motion;
        {std::lock_guard g(lock_);detail=detail_;count=relocations_.load();motion=movement_.summary;}
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"sampleEveryFrames\":1,\"observations\":"<<observed_<<",\"savedDraws\":"<<saved_
           <<",\"batches\":"<<batches_<<",\"queueDrops\":"<<dropped_<<",\"writeFailures\":"<<errors_
           <<",\"infectedContinuityDrops\":"<<infected_history::drops<<",\"infectedContinuityIssued\":"<<infected_history::issued
           <<",\"humanContinuityDrops\":"<<continuity::drops
           <<",\"humanPlaybackBytes\":"<<continuity::playbackBytes<<",\"humanPlaybackDrops\":"<<continuity::playbackDrops
           <<",\"busyRosterReads\":"<<rosterBusy<<",\"unstableDrawReads\":"<<unstableReads
           <<",\"writerCalls\":{\"body\":"<<writerCalls[0]<<",\"matrix\":"<<writerCalls[1]
           <<",\"bodyChangesOver1mm\":"<<writerChanges[0]<<",\"matrixChangesOver1mm\":"<<writerChanges[1]
           <<",\"bodyStepsOver1m\":"<<writerMetreSteps[0]<<",\"matrixStepsOver1m\":"<<writerMetreSteps[1]
           <<",\"updateRootLocatorBodyOver1m\":"<<rootLocalMetreSteps<<",\"job40MatrixOver1m\":"<<jobMatrixMetreSteps
           <<",\"stalkerRootLocator\":";
        infectedRoots[2].Write(out);
        out<<",\"infectedRootLocator\":{";
        for(unsigned i=1;i<infectedRoots.size();++i){
            if(i>1)out<<',';
            out<<'\"'<<(i==6?"super-stalker":Kind(i))<<"\":";infectedRoots[i].Write(out);
        }
        out<<'}';
        WriteHumanWriters(out);
        out<<",\"lookupBusy\":"<<writerBusy<<",\"invalidated\":"<<writerInvalid<<",\"dropped\":"<<writerDrops<<'}'
           <<",\"relocationCount\":"<<count<<",\"additionalRelocationsInMotionFile\":"<<count-detail.size()
           <<",\"relocations\":[";
        bool comma=false;
        for(const auto& e:detail){
            if(comma)out<<',';comma=true;
            out<<"{\"room\":[";WriteRoom(out,e.actor.room);
            out<<"],\"spawner\":"<<e.actor.spawner<<",\"occurrence\":"<<e.actor.occurrence
               <<",\"hostId\":"<<e.actor.hostId<<",\"guestId\":"<<e.actor.guestId<<",\"generation\":"<<e.actor.generation
               <<",\"archetype\":"<<std::quoted(Kind(e.actor.kind))<<",\"frame\":"<<e.frame<<",\"us\":"<<e.us
               <<",\"cause\":"<<std::quoted(e.cause)<<",\"navigation\":"<<std::quoted(e.nav)<<",\"navigationFrame\":"<<e.navFrame
               <<",\"bodyGapBeforeM\":"<<Distance(e.before,e.target)<<",\"bodyGapAfterM\":"<<Distance(e.after,e.target)<<'}';
        }
        out<<"],\"pairMotion\":";movement_.Status(out,motion);out<<'}';return out.str();
    }
};
inline Journal journal;
inline Actor GuestActor(Id spawner,unsigned occurrence,Id host,Id guest,unsigned generation,unsigned kind){
    return {journal.CurrentRoom(),spawner,host,guest,occurrence,generation,kind,false};
}
}
