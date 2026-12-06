#pragma once
#include "bystander_pair.hpp"
#include "melee.hpp"

namespace standalone::bystander {
namespace melee=r97_melee;

struct AttackChoice {
    int mode{-1},playerRole{-1};
    bool ownerAlignedCounter{};
    bool Bystander()const{return playerRole==1||(playerRole==0&&(mode==1||ownerAlignedCounter));}
    bool NativePair()const{return playerRole==0&&mode==0&&!ownerAlignedCounter;}
};
// The stalker deflects the knife, but it remains the second registered performer.
// These two stock counters have an owner-solved reference on the paired stream.
inline bool StalkerKnifeCounter(const melee::NativePair& pair){
    using nr_runner::Sid;
    if(pair.player.role!=0||pair.infected.role!=1||pair.player.move!=pair.infected.move)return false;
    constexpr struct {Id move,playerClip,infectedClip;} counters[]={
        {Sid("switchblade-left-parry-stalker-sync"),Sid("inf-stalker-parry-switchblade-backhand--ellie"),
            Sid("inf-stalker-parry-switchblade-backhand--stalker")},
        {Sid("switchblade-right-parry-stalker-sync"),Sid("inf-stalker-parry-switchblade-forehand--ellie"),
            Sid("inf-stalker-parry-switchblade-forehand--stalker")}
    };
    for(const auto& counter:counters)
        if(pair.player.move==counter.move&&pair.player.clip==counter.playerClip&&pair.infected.clip==counter.infectedClip)return true;
    return false;
}
inline Target SignedTarget(const melee::Move& m){return {m.spawner,m.hostId,m.guestId,m.ordinal};}
enum class FrameRoute { Bystander, Native, AwaitTicket };
struct FrameChoice {int mode;FrameRoute route;};

// Only the serialized encounter callback joins these independently authenticated streams.
class AttackRoutes {
    struct Ticket {
        Id first{},last{},episode{},move{};
        melee::AttackPhase phase{};
        Target target{};
        AttackChoice choice{};
        std::array<Id,2> clips{};
        std::array<std::uint32_t,2> generation{};
        Id frameAction{},frameStage{},frameAllocation{};
        bool ended{};
    };
    std::deque<Ticket> tickets_;
    Target frameTarget_{};
    Id scope_{},frameAction_{},frameStage_{};
    FrameChoice frameChoice_{1,FrameRoute::Bystander};
public:
    void Reset(Id scope){
        tickets_.clear();scope_=scope;frameTarget_={};frameAction_=frameStage_=0;
        frameChoice_={1,FrameRoute::Bystander};
    }
    TraceEpisodes episodes;
    AttackChoice Receive(Id scope,const melee::Move& m,melee::StageOrder first,bool enabled,bool alternate=false){
        const auto target=SignedTarget(m);
        if(!scope||scope!=scope_||!m.episode||!target||!melee::ValidPlayerAction(m))return {};
        const auto prior=std::find_if(tickets_.rbegin(),tickets_.rend(),[&](const Ticket& t){
            return t.episode==m.episode&&t.target==target;
        });
        AttackChoice choice{prior==tickets_.rend()?static_cast<int>(enabled):prior->choice.mode,-1};
        std::array<Id,2> clips{};
        std::array<std::uint32_t,2> generation{};
        if(m.performers&&melee::ValidPerformers(*m.performers,m.name)){
            choice.playerRole=m.performers->player.role;
            choice.ownerAlignedCounter=StalkerKnifeCounter(*m.performers);
            if(choice.playerRole==0){
                const auto chosen=episodes.Choose(m.episode,choice.mode!=0,alternate,true);
                if(alternate)choice.mode=chosen;
                traceNativeEpisodes.store(episodes.native,std::memory_order_relaxed);
                traceBystanderEpisodes.store(episodes.bystander,std::memory_order_relaxed);
                if(auto* s=melee_trace::memory.load()){
                    melee_trace::Set(s->h.nativeEpisodes,episodes.native);
                    melee_trace::Set(s->h.bystanderEpisodes,episodes.bystander);
                }
            }
            clips={m.performers->player.clip,m.performers->infected.clip};
            generation={m.performers->player.generation,m.performers->infected.generation};
        }else if(m.ended&&prior!=tickets_.rend()&&!prior->ended&&prior->move==m.name&&
                 prior->phase==m.phase&&m.serial>prior->last){
            choice=prior->choice;clips=prior->clips;generation=prior->generation;
        }
        if(tickets_.size()==256)tickets_.pop_front();
        tickets_.push_back({first.serial?first.serial:m.serial,m.serial,m.episode,m.name,m.phase,target,choice,clips,generation,0,0,0,m.ended});
        return choice;
    }
    FrameChoice Observe(Id scope,const Frame& f,bool requested,bool alternate=false){
        const auto& s=f.move;
        if(!scope||scope!=scope_)return {1,FrameRoute::Bystander};
        const bool sameAction=frameTarget_==s.target&&frameAction_==s.action;
        const bool sameStage=sameAction&&frameStage_==s.stage;
        FrameChoice choice{sameAction?frameChoice_.mode:static_cast<int>(requested),FrameRoute::Bystander};
        Ticket* ticket=nullptr;
        if(s.ticket.playerWire){
            for(auto it=tickets_.rbegin();it!=tickets_.rend();++it){
                if(it->last<s.ticket.playerWire)break;
                if(it->first<=s.ticket.playerWire&&it->target==s.target){ticket=&*it;break;}
            }
        }else if(!tickets_.empty()){
            const auto known=std::find_if(tickets_.rbegin(),tickets_.rend(),[&](const Ticket& t){
                const bool sameAllocation=s.ticket.allocation&&t.frameAllocation==s.ticket.allocation&&
                    t.generation[0]==s.ticket.generation[0]&&(!s.ticket.generation[1]||t.generation[1]==s.ticket.generation[1]);
                return t.target==s.target&&t.frameAction==s.action&&(t.frameStage==s.stage||sameAllocation)&&t.move==s.move;
            });
            if(known!=tickets_.rend())ticket=&*known;
            else{
                // Older frames have no player wire. Require both tracks from the current signed stage.
                auto& last=tickets_.back();
                const bool sameOwner=!s.ticket.allocation||last.generation==s.ticket.generation;
                if(!last.ended&&last.target==s.target&&last.move==s.move&&last.clips[0]&&last.clips==s.clips&&sameOwner&&
                   (!last.frameAction||last.frameAction==s.action))ticket=&last;
            }
        }
        if(ticket)choice.mode=ticket->choice.mode;
        if(s.victim==1){
            if(ticket&&ticket->choice.NativePair()&&ticket->move==s.move&&
               (!s.ticket.allocation||ticket->generation[0]==s.ticket.generation[0])){
                ticket->frameAction=s.action;ticket->frameStage=s.stage;ticket->frameAllocation=s.ticket.allocation;
                choice.route=FrameRoute::Native;
            }
            else if(!ticket&&sameAction&&frameChoice_.route==FrameRoute::Native&&(sameStage||f.released))
                choice=frameChoice_;
            else if(!f.released&&s.ticket.playerWire&&!ticket&&
                    (tickets_.empty()||s.ticket.playerWire>tickets_.back().last)){
                const bool openNativeArm=!tickets_.empty()&&!tickets_.back().ended&&
                    tickets_.back().target==s.target&&tickets_.back().choice.mode==0;
                if(alternate||!requested||choice.mode==0||openNativeArm)choice.route=FrameRoute::AwaitTicket;
            }
        }
        frameTarget_=s.target;frameAction_=s.action;frameStage_=s.stage;frameChoice_=choice;
        return choice;
    }
};
inline bool SameAttackLease(Id leaseScope,const Stage& lease,Id scope,const Stage& incoming){
    return scope&&leaseScope==scope&&lease.target==incoming.target&&lease.action==incoming.action&&
        lease.victim==1&&incoming.victim==1&&lease.stage<=incoming.stage;
}
inline AttackRoutes attackRoutes;
}
