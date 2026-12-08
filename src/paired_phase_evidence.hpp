#pragma once
#include "bystander_lease.hpp"
#include "terminal_tracks.hpp"
#include "melee_trace_pose.hpp"
#include "tw_player_trace.hpp"
#include <map>

namespace standalone::bystander::evidence {
struct Body {
    Id actor{},id{},slot{};
    unsigned generation{};
    bool operator==(const Body&)const=default;
};
using Bodies=std::array<Body,2>; // player, infected
struct Rig {Id tick{},frame{};tw_trace::Pose pose{};};
struct Passes {std::array<Rig,2> rig{};};
struct TerminalPass {
    Id scope{},wire{};
    const char* result{};
};
struct Point {
    Id tick{},wire{};
    Stage stage{};
    const char* writer{};const char* reason{};
    float weight{-1.f};
    Bodies bodies{};
    Passes post{};
    LayerPhases exitLayer{MissingLayers};
    Passes nextDraw{};
    std::array<const char*,2> exitState{};
    PlacedPhases placed{};
    struct Ordinary {
        Id frame{},successor{};
        const char* writer{};const char* state{"awaiting ordinary writer"};
        Pose target{};
    };
    std::array<Ordinary,2> ordinary{};
    Passes ordinaryRigs{};
    Id ownerAnchorWire{},ownerAnchorRender{};
    const char* anchorEvidence{};
    bool terminalObserver{};
    std::array<TerminalPass,2> terminalPass{};
};
struct Phase {Point entry{},full{},release{},refusal{};};
struct Combat {
    Id scope{},tick{},wire{};Stage stage{};
    Body actor{};unsigned role{};BodyFlags saved{},requested{};
    std::optional<BodyFlags> applied;
    const char* operation{};const char* outcome{};
};
inline std::array<std::atomic<Id>,2> nativeObservedRoles{},nativeObservedWithReference{};
class Journal {
    using Key=std::array<Id,10>;
    using SourceKey=std::array<Id,2>; // scope, bystander wire
    struct SourceFrame {Id tick{},action{},stage{};Target target{};Bodies bodies{};Passes post{};};
    struct Pending {
        Id serial{},scope{},tick{};Bodies bodies{};
        std::array<Passes*,5> destinations{};
        std::array<Point*,3> terminalPoints{};
        bool nativeObserver{},referencePresent{};
    };
    std::mutex lock_;
    std::map<Key,Phase> phases_;
    std::map<SourceKey,SourceFrame> ownerFrames_;
    std::vector<Combat> combat_;
    std::array<Pending,2> pending_{}; // observing a partner and performing a different move can share a frame
    struct TerminalSource {
        Stage stage{};Bodies bodies{};Passes post{};
        LayerPhases phase{MissingLayers};Id scope{},wire{},tick{},render{};
    };
    std::array<TerminalSource,4> terminals_{};size_t nextTerminal_{};
    std::atomic<unsigned> wanted_{};
    struct ExitWatch {Id scope{};Point* point{};unsigned role{};};
    std::vector<ExitWatch> exits_;
    std::atomic<unsigned> exitMask_{};
    void RefreshExits(){
        unsigned mask=0;
        for(const auto& w:exits_)mask|=1u<<w.role;
        exitMask_.store(mask,std::memory_order_relaxed);
        ordinaryWatch.store(mask,std::memory_order_relaxed);
    }
    template<class Read> void AfterExit(Id scope,Id now,Id frame,unsigned role,Id actor,Read read,TerminalPass pass){
        if(!(exitMask_.load(std::memory_order_relaxed)&(1u<<role)))return;
        Point* point{};Body body{};
        {
            std::lock_guard guard(lock_);
            std::erase_if(exits_,[&](const ExitWatch& w){
                auto& p=*w.point;
                if(w.scope!=scope||(now>=p.tick&&now-p.tick>125)){
                    if(!p.nextDraw.rig[w.role].tick)p.exitState[w.role]="draw window expired";
                    p.ordinary[w.role].state="ordinary writer window expired";return true;
                }
                if(w.role==role&&p.bodies[role].actor==actor&&now>=p.tick&&frame>p.post.rig[role].frame){
                    point=&p;body=p.bodies[role];
                }
                return false;
            });
            RefreshExits();
        }
        tw_trace::Pose rig{};
        if(!point||!read(body,rig))return;
        melee_trace::ExistingDraw(role,scope,actor,body.id,body.generation,frame,rig,now);
        std::lock_guard guard(lock_);
        const auto it=std::find_if(exits_.begin(),exits_.end(),[&](const auto& w){return w.point==point&&w.role==role;});
        if(it==exits_.end())return;
        auto& first=point->post.rig[role];
        if(!first.tick){
            first={now,frame,rig};point->exitState[role]="awaiting next draw";
            if(point->terminalObserver)point->terminalPass[role]=pass;
            return;
        }
        if(frame<=first.frame)return;
        if(!point->nextDraw.rig[role].tick){
            point->nextDraw.rig[role]={now,frame,rig};point->exitState[role]="two distinct draws";
        }
        auto& cause=point->ordinary[role];
        if(!cause.frame||frame<cause.frame||frame-cause.frame>1)return;
        const Pose drawn{{rig.position[0],rig.position[1],rig.position[2],1},rig.rotation};
        const auto& dest=cause.target;
        const float distance=std::hypot(drawn.position[0]-dest.position[0],drawn.position[1]-dest.position[1],drawn.position[2]-dest.position[2]);
        if(distance>.01f||Degrees(Yaw(drawn)-Yaw(dest))>.5f){cause.state="ordinary output differs from evaluated rig";return;}
        point->ordinaryRigs.rig[role]={now,frame,rig};cause.state="verified ordinary draw";
        exits_.erase(it);RefreshExits();
    }
    Id lostPhases_{},lostFrames_{},lostCombat_{};
    static constexpr size_t PhaseLimit=16384,FrameLimit=65536,CombatLimit=65536;
    static Key Identity(Id scope,const Stage& s,bool owner){
        return {scope,s.target.spawner,s.target.occurrence,s.target.host,s.target.guest,s.action,s.stage,
                s.ticket.playerWire,s.ticket.infectedWire,owner};
    }
    static void WriteBodies(std::ostream& out,const Bodies& bodies,const Passes& post){
        out<<"[";
        for(unsigned i=0;i<2;++i){
            if(i)out<<',';
            const auto& b=bodies[i];const auto& r=post.rig[i];
            out<<"{\"id\":"<<b.id<<",\"handle\":"<<b.slot<<",\"generation\":"<<b.generation
               <<",\"postTick\":"<<r.tick<<",\"renderFrame\":"<<r.frame<<",\"xyzQuat\":";
            if(!r.tick)out<<"null";else{
                out<<'['<<r.pose.position[0]<<','<<r.pose.position[1]<<','<<r.pose.position[2];
                for(float q:r.pose.rotation)out<<','<<q;
                out<<']';
            }
            out<<'}';
        }
        out<<']';
    }
    static void WritePoint(std::ostream& out,const Point& p){
        if(!p.tick){out<<"null";return;}
        out<<"{\"tick\":"<<p.tick<<",\"writer\":\""<<p.writer<<"\",\"reason\":\""<<p.reason<<"\",\"blend\":";
        if(p.weight<0)out<<"null";else out<<p.weight;
        WriteStage(out,p.stage,p.wire);WriteRoleEvidence(out,p.stage.roles);
        out<<",\"postRigs\":";WriteBodies(out,p.bodies,p.post);
        if(p.stage.victim==1&&terminal_tracks::Matches(p.stage.clips)){
            out<<",\"ownerAnchorWire\":"<<p.ownerAnchorWire<<",\"ownerAnchorRender\":"<<p.ownerAnchorRender;
            if(p.anchorEvidence)out<<",\"anchorEvidence\":\""<<p.anchorEvidence<<'"';
        }
        if(p.terminalObserver){
            out<<",\"terminalDrawPass\":[";
            for(unsigned i=0;i<2;++i){
                if(i)out<<',';
                const auto& pass=p.terminalPass[i];
                if(!pass.result){out<<"null";continue;}
                out<<"{\"scope\":"<<pass.scope<<",\"wire\":"<<pass.wire<<",\"result\":\""<<pass.result<<"\"}";
            }
            out<<']';
        }
        const auto locators=[&](const auto& pair){
            out<<'[';
            for(unsigned i=0;i<2;++i){
                if(i)out<<',';
                if(!pair[i]){out<<"null";continue;}
                const auto& loc=*pair[i];out<<'['<<loc.position[0]<<','<<loc.position[1]<<','<<loc.position[2];
                for(float q:loc.rotation)out<<','<<q;
                out<<']';
            }
            out<<']';
        };
        out<<",\"expectedLocators\":";locators(p.placed.expected);
        out<<",\"placedLocators\":";locators(p.placed.locator);
        out<<",\"sourceDrawWires\":["<<p.placed.sourceWire[0]<<','<<p.placed.sourceWire[1]
           <<"],\"sourceDrawFrames\":["<<p.placed.sourceRender[0]<<','<<p.placed.sourceRender[1]<<']';
        if(p.exitState[0]){
            out<<",\"evaluatedExitPhases\":[";
            for(unsigned i=0;i<2;++i){
                if(i)out<<',';
                if(p.exitLayer[i]<0)out<<"null";else out<<p.exitLayer[i];
            }
            out<<"],\"lastPlacedPhases\":[";
            for(unsigned i=0;i<2;++i){if(i)out<<',';if(p.placed.tick[i]&&p.placed.phase[i]>=0)out<<p.placed.phase[i];else out<<"null";}
            out<<"],\"lastLayerClips\":["<<p.placed.clip[0]<<','<<p.placed.clip[1]
               <<"],\"lastLayerTicks\":["<<p.placed.phaseTick[0]<<','<<p.placed.phaseTick[1]<<"],\"lastPlacedLocators\":[";
            for(unsigned i=0;i<2;++i){
                if(i)out<<',';
                if(!p.placed.locator[i]){out<<"null";continue;}
                const auto& loc=*p.placed.locator[i];out<<'['<<loc.position[0]<<','<<loc.position[1]<<','<<loc.position[2];
                for(float q:loc.rotation)out<<','<<q;
                out<<']';
            }
            out<<"],\"lastPlacementTicks\":["<<p.placed.tick[0]<<','<<p.placed.tick[1]
               <<"],\"releaseDrawState\":[\""<<p.exitState[0]<<"\",\""<<p.exitState[1]
               <<"\"],\"nextDrawRigs\":";WriteBodies(out,p.bodies,p.nextDraw);
            out<<",\"firstOrdinaryRigs\":";WriteBodies(out,p.bodies,p.ordinaryRigs);
            out<<",\"ordinaryDrawProof\":[";
            for(unsigned i=0;i<2;++i){
                if(i)out<<',';
                const auto& v=p.ordinary[i];out<<"{\"state\":\""<<v.state<<"\",\"writer\":\""<<(v.writer?v.writer:"unobserved")
                    <<"\",\"writerFrame\":"<<v.frame<<",\"successorSignedWire\":"<<v.successor<<'}';
            }
            out<<']';
        }
        out<<'}';
    }
public:
    std::optional<MeasuredTerminal> OwnerMeasurement(Id scope,Id now,const Frame& f,const Bodies& bodies){
        if(!f.move.solved||f.move.victim!=1)return {};
        std::lock_guard guard(lock_);const TerminalSource* match{};
        for(const auto& s:terminals_){
            if(s.scope!=scope||!s.render||s.wire>=f.sequence||now<s.tick||now-s.tick>150||
               !SameTerminal(s.stage,f.move)||s.bodies!=bodies||(match&&match->wire>=s.wire))continue;
            if(s.post.rig[0].frame==s.render&&s.post.rig[1].frame==s.render)match=&s;
        }
        if(!match)return {};
        MeasuredTerminal measured{};measured.phase=match->phase;measured.wire=match->wire;measured.render=match->render;
        for(unsigned i=0;i<2;++i){
            const auto& p=match->post.rig[i].pose;
            measured.world[i]={{p.position[0],p.position[1],p.position[2],1.f},p.rotation};
        }
        return measured;
    }
    void Ordinary(Id scope,unsigned i,const Body& body,Id frame,const Pose& pose,const char* writer){
        if(!frame||i>=2||!ValidPose(pose))return;
        melee_trace::OrdinaryTarget(i,scope,body.actor,body.generation,GetTickCount64(),melee_trace::Label(writer),frame,pose);
        std::lock_guard g(lock_);
        for(const auto& watch:exits_){
            if(watch.scope!=scope||watch.role!=i)continue;
            auto& p=*watch.point;
            if(p.bodies[i]!=body||!p.post.rig[i].tick)continue;
            auto& v=p.ordinary[i];v.frame=frame;v.target=pose;v.writer=writer;
        }
    }
    void Close(){
        std::lock_guard g(lock_);
        for(auto& pending:pending_){++pending.serial;pending.destinations={};pending.terminalPoints={};}
        wanted_=0;
        for(const auto& w:exits_){
            if(!w.point->nextDraw.rig[w.role].tick)w.point->exitState[w.role]="scope ended";
            w.point->ordinary[w.role].state="scope ended";
        }
        exits_.clear();RefreshExits();
    }
    void Writer(Id scope,Id now,const Frame& f,bool owner,const Bodies& bodies,const char* writer,
                const char* reason,float weight,bool refused=false,LayerPhases layers=MissingLayers,PlacedPhases placed={},std::optional<unsigned> signedRoles={}){
        if(!scope||!f.sequence||!f.move.target)return;
        melee_trace::PairWindow(scope,now,f.move,bodies,owner,f.released,weight,layers,writer,reason,f.sequence);
        std::lock_guard g(lock_);
        auto& pending=pending_[owner];
        pending={pending.serial+1,scope,now,bodies,{}};
        pending.nativeObserver=!owner&&!refused&&writer&&std::string_view(writer)!="owner reference";
        pending.referencePresent=f.move.solved;
        const unsigned shift=owner?2u:0u;
        wanted_.fetch_and(~(3u<<shift));
        if(!exits_.empty()){
            const std::string_view label=writer?writer:"";
            const unsigned roles=signedRoles.value_or(label=="P2-stream"||label=="final P2 runner stream"?2u:
                label=="P1-stream"||label=="final P1 clicker stream"?2u:label=="authored-pair"||label=="native owner"?3u:0u);
            std::erase_if(exits_,[&](const ExitWatch& w){
                auto& p=*w.point;const unsigned i=w.role;
                if(w.scope!=scope||now<p.tick||now-p.tick>125){
                    if(!p.nextDraw.rig[i].tick)p.exitState[i]="draw window expired";
                    p.ordinary[i].state="ordinary writer window expired";return true;
                }
                if(f.sequence<=p.wire||!(roles&(1u<<i))||!bodies[i].actor)return false;
                if(bodies[i].id==p.bodies[i].id&&bodies[i].slot&&bodies[i].slot==p.bodies[i].slot&&
                   bodies[i].generation&&bodies[i].generation==p.bodies[i].generation){
                    if(!p.nextDraw.rig[i].tick)p.exitState[i]="another signed writer";
                    p.ordinary[i].state="another signed writer";p.ordinary[i].successor=f.sequence;return true;
                }
                if(bodies[i].actor==p.bodies[i].actor||bodies[i].slot==p.bodies[i].slot){
                    p.ordinary[i].state="body identity changed";return true;
                }
                return false;
            });
            RefreshExits();
        }
        const auto key=Identity(scope,f.move,owner);
        if(phases_.size()>=PhaseLimit&&!phases_.contains(key)){++lostPhases_;return;}
        auto& phase=phases_[key];
        unsigned n=0;
        const auto terminalObserver=[&]{return !owner&&((f.move.victim==1&&terminal_tracks::Matches(f.move.clips))||(f.terminalRoles&&StandingEscapePair(f.move)));};
        const auto anchor=[&](Point& p){
            if(!owner&&f.referencePhases)p.anchorEvidence=f.move.solved?"received shared reference":"owner reference unsolved";
            else p.anchorEvidence=owner?f.anchorEvidence:(f.terminalRoles?"received owner anchor":"no anchor on received wire");
            if(ValidTerminalMeasurement(f)){
                p.ownerAnchorWire=f.terminalRoles->wire;
                p.ownerAnchorRender=f.terminalRoles->render;
            }
        };
        const auto keep=[&](Point& p){
            if(p.tick)return;
            p={now,f.sequence,f.move,writer,reason,weight,bodies,{}};
            anchor(p);p.placed=placed;p.exitLayer=layers;
            p.terminalObserver=terminalObserver();
            if(p.terminalObserver)pending.terminalPoints[n]=&p;
            pending.destinations[n++]=&p.post;
        };
        if(f.released){
            auto& p=phase.release;
            if(!p.tick){
                p={now,f.sequence,f.move,writer,reason,weight,bodies,{}};
                anchor(p);p.exitLayer=layers;p.placed=placed;p.terminalObserver=terminalObserver();
                for(unsigned i=0;i<2;++i){
                    p.exitState[i]=bodies[i].actor?"awaiting release draw":"body unavailable";
                    if(bodies[i].actor)exits_.push_back({scope,&p,i});
                }
                RefreshExits();
            }
        }
        else{
            keep(phase.entry);
            if(weight==1.f)keep(phase.full);
            if(refused)keep(phase.refusal);
        }
        // The observer's first full-weight wire is known only on the other PC.
        // Index the owner's two native passes by that shared wire for the digest.
        if(owner){
            if(!f.released&&f.move.solved&&f.move.victim==1&&placed.sampledFrame&&placed.clip==f.move.clips&&
               layers[0]>=0&&layers[0]<=1&&layers[1]>=0&&layers[1]<=1){
                auto& source=terminals_[nextTerminal_++%terminals_.size()];
                source={f.move,bodies,{},layers,scope,f.sequence,now,placed.sampledFrame};
                pending.destinations[n++]=&source.post;
            }
            const SourceKey source{scope,f.sequence};
            if(ownerFrames_.size()<FrameLimit||ownerFrames_.contains(source)){
                auto& row=ownerFrames_[source];row.tick=now;row.bodies=bodies;
                row.action=f.move.action;row.stage=f.move.stage;row.target=f.move.target;
                pending.destinations[n++]=&row.post;
            }else ++lostFrames_;
        }
        if(n)wanted_.fetch_or(((bodies[0].actor?1u:0u)|(bodies[1].actor?2u:0u))<<shift);
    }
    bool Wants(unsigned i)const{
        const auto mask=wanted_.load(std::memory_order_relaxed);
        return ((mask|(mask>>2)|exitMask_.load(std::memory_order_relaxed))&(1u<<i))!=0;
    }
    template<class Read> void After(Id scope,Id now,Id frame,unsigned i,Id actor,Read read,TerminalPass pass={}){
        if(!Wants(i)||!actor||!frame)return;
        AfterExit(scope,now,frame,i,actor,read,pass);
        for(unsigned side=0;side<pending_.size();++side){
            const unsigned bit=1u<<(i+2*side);
            if(!(wanted_.load(std::memory_order_relaxed)&bit))continue;
            auto& pending=pending_[side];
            Id serial{};Body expected{};
            {
                std::lock_guard g(lock_);
                if(!(wanted_.load()&bit)||scope!=pending.scope||pending.bodies[i].actor!=actor||
                   now<pending.tick||now-pending.tick>125)continue;
                serial=pending.serial;expected=pending.bodies[i];
            }
            tw_trace::Pose rig{};
            if(!read(expected,rig))continue;
            melee_trace::ExistingDraw(i,scope,actor,expected.id,expected.generation,frame,rig,now);
            std::lock_guard g(lock_);
            if(pending.serial!=serial||!(wanted_.load()&bit))continue;
            if(pending.nativeObserver){++nativeObservedRoles[i];if(pending.referencePresent)++nativeObservedWithReference[i];}
            for(auto* out:pending.destinations)if(out)out->rig[i]={now,frame,rig};
            for(auto* point:pending.terminalPoints)if(point)point->terminalPass[i]=pass;
            wanted_.fetch_and(~bit);
        }
    }
    void Control(const Combat& row){
        std::lock_guard g(lock_);
        if(combat_.size()<CombatLimit)combat_.push_back(row);else ++lostCombat_;
    }
    std::string Json(){
        decltype(phases_) phases;decltype(ownerFrames_) frames;decltype(combat_) combat;
        Id lp,lf,lc;
        {std::lock_guard g(lock_);phases=phases_;frames=ownerFrames_;combat=combat_;lp=lostPhases_;lf=lostFrames_;lc=lostCombat_;}
        std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
        out<<"{\"lostPhases\":"<<lp<<",\"lostOwnerFrames\":"<<lf<<",\"lostCombat\":"<<lc<<",\"phases\":[";
        bool comma=false;
        for(const auto& [k,p]:phases){
            if(comma)out<<',';comma=true;
            out<<"{\"scope\":"<<k[0]<<",\"spawner\":"<<k[1]<<",\"occurrence\":"<<k[2]<<",\"hostId\":"<<k[3]
               <<",\"guestId\":"<<k[4]<<",\"action\":"<<k[5]<<",\"stage\":"<<k[6]<<",\"playerWire\":"<<k[7]
               <<",\"infectedWire\":"<<k[8]<<",\"owner\":"<<(k[9]?"true":"false")<<",\"entry\":";
            WritePoint(out,p.entry);out<<",\"firstFull\":";WritePoint(out,p.full);out<<",\"release\":";WritePoint(out,p.release);
            out<<",\"firstRefusal\":";WritePoint(out,p.refusal);out<<'}';
        }
        out<<"],\"ownerFrames\":[";comma=false;
        for(const auto& [k,f]:frames){
            if(comma)out<<',';comma=true;
            out<<"{\"scope\":"<<k[0]<<",\"signedWire\":"<<k[1]<<",\"tick\":"<<f.tick<<",\"action\":"<<f.action
               <<",\"stage\":"<<f.stage<<",\"spawner\":"<<f.target.spawner<<",\"occurrence\":"<<f.target.occurrence
               <<",\"hostId\":"<<f.target.host<<",\"guestId\":"<<f.target.guest<<",\"postRigs\":";
            WriteBodies(out,f.bodies,f.post);out<<'}';
        }
        out<<"],\"combatBits\":[";comma=false;
        const auto bits=[&](BodyFlags b){out<<"{\"collider\":"<<(b.collider?"true":"false")
            <<",\"hitReactions\":"<<(b.reactions?"true":"false")<<'}';};
        for(const auto& r:combat){
            if(comma)out<<',';comma=true;
            out<<"{\"scope\":"<<r.scope<<",\"tick\":"<<r.tick<<",\"action\":"<<r.stage.action<<",\"stage\":"<<r.stage.stage
               <<",\"spawner\":"<<r.stage.target.spawner<<",\"occurrence\":"<<r.stage.target.occurrence
               <<",\"hostId\":"<<r.stage.target.host<<",\"guestId\":"<<r.stage.target.guest
               <<",\"role\":"<<r.role<<",\"actorId\":"<<r.actor.id<<",\"handle\":"<<r.actor.slot
               <<",\"generation\":"<<r.actor.generation<<",\"operation\":\""<<r.operation<<"\",\"outcome\":\""<<r.outcome
               <<"\",\"saved\":";bits(r.saved);out<<",\"requested\":";bits(r.requested);out<<",\"applied\":";
            if(r.applied)bits(*r.applied);else out<<"null";
            WriteStage(out,r.stage,r.wire);out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
