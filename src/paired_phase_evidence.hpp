#pragma once
#include "bystander_lease.hpp"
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
};
struct Phase {Point entry{},full{},release{},refusal{};};
struct Combat {
    Id scope{},tick{},wire{};Stage stage{};
    Body actor{};unsigned role{};BodyFlags saved{},requested{};
    std::optional<BodyFlags> applied;
    const char* operation{};const char* outcome{};
};
class Journal {
    using Key=std::array<Id,10>;
    using SourceKey=std::array<Id,2>; // scope, bystander wire
    struct SourceFrame {Id tick{},action{},stage{};Target target{};Bodies bodies{};Passes post{};};
    struct Pending {
        Id serial{},scope{},tick{};Bodies bodies{};
        std::array<Passes*,5> destinations{};
    };
    std::mutex lock_;
    std::map<Key,Phase> phases_;
    std::map<SourceKey,SourceFrame> ownerFrames_;
    std::vector<Combat> combat_;
    Pending pending_{};
    std::atomic<unsigned> wanted_{};
    struct ExitWatch {Id scope{};Point* point{};unsigned role{};};
    std::vector<ExitWatch> exits_;
    std::atomic<unsigned> exitMask_{};
    void RefreshExits(){
        unsigned mask=0;
        for(const auto& w:exits_)mask|=1u<<w.role;
        exitMask_.store(mask,std::memory_order_relaxed);
    }
    template<class Read> void AfterExit(Id scope,Id now,Id frame,unsigned role,Id actor,Read read){
        if(!(exitMask_.load(std::memory_order_relaxed)&(1u<<role)))return;
        Point* point{};Body body{};
        {
            std::lock_guard guard(lock_);
            std::erase_if(exits_,[&](const ExitWatch& w){
                auto& p=*w.point;
                if(w.scope!=scope||(now>=p.tick&&now-p.tick>125)){
                    p.exitState[w.role]="draw window expired";return true;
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
        std::lock_guard guard(lock_);
        const auto it=std::find_if(exits_.begin(),exits_.end(),[&](const auto& w){return w.point==point&&w.role==role;});
        if(it==exits_.end())return;
        auto& first=point->post.rig[role];
        if(!first.tick){first={now,frame,rig};point->exitState[role]="awaiting next draw";return;}
        if(frame<=first.frame)return;
        point->nextDraw.rig[role]={now,frame,rig};point->exitState[role]="two distinct draws";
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
        if(p.exitState[0]){
            out<<",\"evaluatedExitPhases\":[";
            for(unsigned i=0;i<2;++i){
                if(i)out<<',';
                if(p.exitLayer[i]<0)out<<"null";else out<<p.exitLayer[i];
            }
            out<<"],\"lastPlacedPhases\":[";
            for(unsigned i=0;i<2;++i){if(i)out<<',';if(p.placed.tick[i])out<<p.placed.phase[i];else out<<"null";}
            out<<"],\"lastPlacementTicks\":["<<p.placed.tick[0]<<','<<p.placed.tick[1]
               <<"],\"releaseDrawState\":[\""<<p.exitState[0]<<"\",\""<<p.exitState[1]
               <<"\"],\"nextDrawRigs\":";WriteBodies(out,p.bodies,p.nextDraw);
        }
        out<<'}';
    }
public:
    void Close(){
        std::lock_guard g(lock_);++pending_.serial;pending_.destinations={};wanted_=0;
        for(const auto& w:exits_)w.point->exitState[w.role]="scope ended";
        exits_.clear();RefreshExits();
    }
    void Writer(Id scope,Id now,const Frame& f,bool owner,const Bodies& bodies,const char* writer,
                const char* reason,float weight,bool refused=false,LayerPhases layers=MissingLayers,PlacedPhases placed={}){
        if(!scope||!f.sequence||!f.move.target)return;
        std::lock_guard g(lock_);
        pending_={pending_.serial+1,scope,now,bodies,{}};
        wanted_=0;
        if(!exits_.empty()){
            std::erase_if(exits_,[&](const ExitWatch& w){
                auto& p=*w.point;const unsigned i=w.role;
                if(w.scope!=scope||now<p.tick||now-p.tick>125){p.exitState[i]="draw window expired";return true;}
                if(f.sequence!=p.wire&&bodies[i].actor&&bodies[i].actor==p.bodies[i].actor){
                    p.exitState[i]="another signed writer";return true;
                }
                return false;
            });
            RefreshExits();
        }
        const auto key=Identity(scope,f.move,owner);
        if(phases_.size()>=PhaseLimit&&!phases_.contains(key)){++lostPhases_;return;}
        auto& phase=phases_[key];
        unsigned n=0;
        const auto keep=[&](Point& p){
            if(p.tick)return;
            p={now,f.sequence,f.move,writer,reason,weight,bodies,{}};
            pending_.destinations[n++]=&p.post;
        };
        if(f.released){
            auto& p=phase.release;
            if(!p.tick){
                p={now,f.sequence,f.move,writer,reason,weight,bodies,{}};
                p.exitLayer=layers;p.placed=placed;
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
            const SourceKey source{scope,f.sequence};
            if(ownerFrames_.size()<FrameLimit||ownerFrames_.contains(source)){
                auto& row=ownerFrames_[source];row.tick=now;row.bodies=bodies;
                row.action=f.move.action;row.stage=f.move.stage;row.target=f.move.target;
                pending_.destinations[n++]=&row.post;
            }else ++lostFrames_;
        }
        if(n)wanted_=(bodies[0].actor?1u:0u)|(bodies[1].actor?2u:0u);
    }
    bool Wants(unsigned i)const{return ((wanted_.load(std::memory_order_relaxed)|exitMask_.load(std::memory_order_relaxed))&(1u<<i))!=0;}
    template<class Read> void After(Id scope,Id now,Id frame,unsigned i,Id actor,Read read){
        if(!Wants(i)||!actor||!frame)return;
        AfterExit(scope,now,frame,i,actor,read);
        Id serial{};Body expected{};
        {
            std::lock_guard g(lock_);
            if(!(wanted_.load()&(1u<<i))||scope!=pending_.scope||pending_.bodies[i].actor!=actor||
                now<pending_.tick||now-pending_.tick>125)return;
            serial=pending_.serial;expected=pending_.bodies[i];
        }
        tw_trace::Pose rig{};
        if(!read(expected,rig))return;
        std::lock_guard g(lock_);
        if(pending_.serial!=serial||!(wanted_.load()&(1u<<i)))return;
        for(auto* out:pending_.destinations)if(out)out->rig[i]={now,frame,rig};
        wanted_.fetch_and(~(1u<<i));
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
