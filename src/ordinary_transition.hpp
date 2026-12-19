#pragma once
#include "commands.hpp"
#include "ordinary_frame.hpp"
#include "infected_binding_trace.hpp"
#include "enemy_motion_journal.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <limits>
#include <map>
#include <optional>
#include <sstream>
#include <vector>

namespace standalone::ordinary_transition {
using Id=std::uint64_t;
using XYZ=std::array<float,3>;

inline float Distance(const XYZ& a,const XYZ& b){
    float n=0;for(unsigned i=0;i<3;++i)n+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(n);
}
template<class V> XYZ Position(const V& v){return {v[0],v[1],v[2]};}
struct WriterSample {
    const char* name{};Id caller{},actor{},previousAddress{},tick{},frame{};
    std::optional<XYZ> bodyBefore,bodyAfter,rigBefore,rigAfter;
};
struct GapWriters {
    Id afterFrame{},count{};
    WriterSample first{},last{},largest{},relocation{},firstRigChange{};
    float metres{};
    void Observe(const WriterSample& w){
        if(!afterFrame)return;
        if(!count++)first=w;
        last=w;
        if(w.previousAddress)relocation=w;
        if(w.rigBefore&&w.rigAfter){
            const float step=Distance(*w.rigBefore,*w.rigAfter);
            if(!firstRigChange.name&&step>.001f)firstRigChange=w;
            if(!largest.name||step>metres){largest=w;metres=step;}
        }
    }
};
struct FrameRow {
    Id frame{},epoch{},limbUs{},rootUs{};
    Id postTick{};
    unsigned sequence{};
    const char* producer{};const char* caller{};const char* owner{};const char* draw{};const char* root{};
    std::optional<XYZ> stock,wire,chosen,body,rig;
    std::array<std::optional<XYZ>,4> posePass{}; // around stock 0x10, after placement, after actual WriteLocals
    const char* rigWriter{};
    GapWriters gap{};
    bool advancedHeldPose{},postObserved{};const char* navigation{};Id navigationUs{},wireUs{};
    bool StockNavigation()const{return navigation&&std::string_view(navigation)=="stock navigation";}
    bool Good()const{return draw&&sequence&&epoch&&chosen&&rig&&Distance(*chosen,*rig)<=.3f&&
        (!StockNavigation()||!wire||Distance(*wire,*rig)<=.3f);}
};
struct Row {
    r97_commands::Actor actor{};
    const char* decision{};const char* caller{};const char* owner{};
    Id touched{},epoch{},latestFrame{};
    std::array<FrameRow,4> pending{};
    FrameRow good{},last{},before{},divergent{},after{};
    FrameRow previousPost{};
    GapWriters between{};
    bool authorityHost{};
    float maxDrift{};Id driftFrames{};
};
class Journal {
    std::mutex lock_;
    std::array<Row,128> rows_{};
    Id serial_{};
    std::atomic<Id> addressMask_{};
    static Id Bit(Id actor){return Id{1}<<(((actor>>4)^(actor>>12))&63);}
    std::atomic<Id> busy_{};
    using Occurrence=std::array<Id,7>;
    struct Summary {
        Id host{},guest{},lastFrame{},lease{},handle{},generation{},streak{},longest{},driftSamples{};
        std::array<Id,8> decisions{};
        float drift{},step{};
        FrameRow from{},to{};
        Id stepId{},stepHandle{},stepGeneration{};
    };
    using Summaries=std::map<Occurrence,Summary>;
    Summaries summaries_;
    Id overflow_{};
    static Occurrence Key(Id scope,Id hostBoot,Id guestBoot,Id run,Id encounter,Id spawner,Id occurrence){
        return {scope,hostBoot,guestBoot,run,encounter,spawner,occurrence};
    }
    static Occurrence Key(const r97_commands::Actor& a){
        return Key(a.key.scope,a.room.hostBoot,a.room.guestBoot,a.room.run,a.room.encounter,a.key.spawner,a.key.occurrence);
    }
    Summary* Enroll(const Occurrence& key,Id host,Id guest){
        if(!key[0]||!key[1]||!key[2]||!key[3]||!key[4]||!key[5])return nullptr;
        if(summaries_.size()>=4096&&!summaries_.contains(key)){++overflow_;return nullptr;}
        auto& s=summaries_[key];if(host)s.host=host;if(guest)s.guest=guest;return &s;
    }
    static bool Same(const r97_commands::Actor& a,const r97_commands::Actor& b){
        return a.key==b.key&&a.actor==b.actor&&a.id==b.id&&a.peerId==b.peerId&&a.room==b.room&&
            a.look==b.look&&a.nativeHandle==b.nativeHandle&&a.generation==b.generation;
    }
    static const char* RigWriter(const FrameRow& previous,const FrameRow& f){
        const char* writer=nullptr;
        const auto moved=[](const std::optional<XYZ>& a,const std::optional<XYZ>& b){return a&&b&&*a!=*b;};
        const auto& pass=f.posePass;
        if(moved(pass[3],f.rig))writer="after evaluated core replay";
        else if(moved(pass[2],pass[3]))writer="evaluated core replay";
        else if(!pass[3]&&moved(pass[2],f.rig))writer="after ordinary placement";
        else if(moved(pass[1],pass[2]))writer="ordinary body placement";
        else if(!pass[2]&&moved(pass[1],f.rig))writer="other post-job presentation";
        else if(moved(pass[0],pass[1]))writer="retail animation job 0x10";
        else if(previous.frame+1==f.frame&&moved(previous.rig,pass[0]))writer="between evaluated jobs";
        // Only attribute the step when the measured call brackets BOTH observed endpoints.
        const auto& w=f.gap.largest;
        if(previous.frame+1==f.frame&&f.gap.afterFrame==previous.frame&&previous.rig&&pass[0]&&f.rig&&
           w.rigBefore&&w.rigAfter&&f.gap.metres>.001f&&Distance(*previous.rig,*w.rigBefore)<.001f&&
           Distance(*pass[0],*w.rigAfter)<.001f&&Distance(*f.rig,*pass[0])<.001f)writer=w.name;
        return writer;
    }
    static void Finish(Row& r,FrameRow f,Summaries& summaries){
        if(!f.postObserved)return;
        auto it=summaries.find(Key(r.actor));
        const auto& previous=r.previousPost;
        f.rigWriter=RigWriter(previous,f);
        if(it!=summaries.end()&&previous.rig&&f.rig&&previous.frame+1==f.frame){
            const float delta=Distance(*previous.rig,*f.rig);
            auto& s=it->second;
            if(!s.to.frame||delta>s.step){
                s.step=delta;s.from=previous;s.to=f;s.stepId=r.actor.id;
                s.stepHandle=r.actor.nativeHandle;s.stepGeneration=r.actor.generation;
            }
        }
        r.previousPost=f;
        const auto frame=f.frame;
        if(r.divergent.frame){if(frame>r.divergent.frame&&!r.after.frame)r.after=f;return;}
        if(f.Good())r.good=f;
        else if(r.good.frame&&frame>r.good.frame){
            const auto& expected=f.StockNavigation()?(f.wire?f.wire:r.good.chosen):(f.chosen?f.chosen:r.good.chosen);
            const bool spatial=f.rig&&expected&&Distance(*f.rig,*expected)>.3f;
            const bool stock=f.draw&&std::string_view(f.draw)=="stock job";
            if(spatial||stock){r.before=r.last.frame?r.last:r.good;r.divergent=f;}
        }
        r.last=f;
    }
    // The job, navigation output and evaluated rig can arrive in either order on one frame.
    static void FinishThrough(Row& r,Id through,Summaries& summaries){
        for(;;){
            FrameRow* next=nullptr;
            for(auto& f:r.pending)if(f.frame&&f.frame<=through&&(!next||f.frame<next->frame))next=&f;
            if(!next)return;
            Finish(r,*next,summaries);*next={};
        }
    }
    FrameRow& At(Row& r,Id frame){
        if(frame>r.latestFrame){
            r.latestFrame=frame;if(frame>=r.pending.size())FinishThrough(r,frame-r.pending.size(),summaries_);
        }
        auto& f=r.pending[frame%r.pending.size()];
        if(f.frame!=frame){f={};f.frame=frame;f.epoch=r.epoch;f.producer=r.decision;f.caller=r.caller;f.owner=r.owner;}
        return f;
    }
    template<class Update> void Note(Id scope,std::uintptr_t body,Id id,unsigned gen,Id frame,Update update){
        if(!frame||!body)return;
        std::unique_lock guard(lock_,std::try_to_lock);if(!guard){++busy_;return;}
        Row* found=nullptr;
        for(auto& r:rows_)if(r.actor.key.scope==scope&&r.actor.actor==body&&r.actor.id==id&&r.actor.generation==gen&&(!found||r.touched>found->touched))found=&r;
        if(found&&(frame>=found->latestFrame||found->latestFrame-frame<found->pending.size()))update(*found,At(*found,frame));
    }
    struct RecoveryRow {
        Id scope{},id{},spawner{},occurrence{},generation{},frame{},at{},navFrame{},navAt{};
        unsigned rootState{},navState{};
        std::array<Id,4> stamps{};
        const char* branch{};
    };
    static constexpr size_t RecoveryLimit=4096;
    std::vector<RecoveryRow> recoveries_;
    Id recoveryOverflow_{};
    struct RigChange {
        const char* writer{};Id caller{},nextFrame{},nextCaller{};
        const char* nextWriter{};float nextStep{};
    };
    std::map<std::array<Id,4>,RigChange> recoveryWriters_;
    static void Write(std::ostream& o,const FrameRow& f){
        if(!f.frame){o<<"null";return;}
        const auto xyz=[&](const std::optional<XYZ>& p){if(!p)o<<"null";else o<<'['<<(*p)[0]<<','<<(*p)[1]<<','<<(*p)[2]<<']';};
        const char* draw=f.draw?f.draw:"no ordinary job observed";
        o<<"{\"frame\":"<<f.frame<<",\"producer\":\""<<(f.producer?f.producer:"unobserved")
         <<"\",\"caller\":\""<<(f.caller?f.caller:"unobserved")<<"\",\"owner\":\""<<(f.owner?f.owner:"unknown")
         <<"\",\"epoch\":"<<f.epoch<<",\"commandSequence\":"<<f.sequence<<",\"limbDisplayUs\":"<<f.limbUs
         <<",\"draw\":\""<<draw<<"\",\"rootBranch\":\""<<(f.root?f.root:"no ordinary root observed")
         <<"\",\"rootSourceUs\":"<<f.rootUs<<",\"heldPoseRootAdvanced\":"<<(f.advancedHeldPose?"true":"false")
         <<",\"navigationBranch\":\""<<(f.navigation?f.navigation:"unobserved")<<"\",\"navigationSourceUs\":"<<f.navigationUs<<",\"wireSourceUs\":"<<f.wireUs
         <<",\"stockXYZ\":";xyz(f.stock);o<<",\"wireXYZ\":";xyz(f.wire);o<<",\"chosenXYZ\":";xyz(f.chosen);
        o<<",\"beforeNativeRigXYZ\":";xyz(f.posePass[0]);o<<",\"afterNativeRigXYZ\":";xyz(f.posePass[1]);
        o<<",\"afterBodyPlacementRigXYZ\":";xyz(f.posePass[2]);o<<",\"afterCoreRigXYZ\":";xyz(f.posePass[3]);
        o<<",\"lastRigWriter\":\""<<(f.rigWriter?f.rigWriter:"unresolved or stationary")<<'"';
        if(f.gap.afterFrame){
            const auto sample=[&](const WriterSample& w){
                if(!w.name){o<<"null";return;}
                o<<"{\"writer\":\""<<w.name<<"\",\"callerReturnRva\":"<<w.caller<<",\"bodyAddress\":"<<w.actor
                 <<",\"previousAddress\":"<<w.previousAddress<<",\"tick\":"<<w.tick<<",\"frame\":"<<w.frame<<",\"bodyBefore\":";
                xyz(w.bodyBefore);o<<",\"bodyAfter\":";xyz(w.bodyAfter);o<<",\"rigBefore\":";xyz(w.rigBefore);
                o<<",\"rigAfter\":";xyz(w.rigAfter);o<<'}';
            };
            o<<",\"gapWriters\":{\"afterFrame\":"<<f.gap.afterFrame<<",\"count\":"<<f.gap.count<<",\"first\":";sample(f.gap.first);
            o<<",\"last\":";sample(f.gap.last);o<<",\"largestMeasured\":";sample(f.gap.largest);
            o<<",\"relocation\":";sample(f.gap.relocation);o<<'}';
        }
        o<<",\"postBodyXYZ\":";xyz(f.body);o<<",\"postRigXYZ\":";xyz(f.rig);o<<'}';
    }
public:
    template<class Link> void Member(Id scope,const Link& link,Id spawner,Id occurrence,Id host,Id guest){
        std::lock_guard g(lock_);Enroll(Key(scope,link.hostBoot,link.joinBoot,link.run,link.encounter,spawner,occurrence),host,guest);
    }
    template<class Link,class M> void Admission(const Link& link,const M& m,Id pass,Id lease,ordinary_binding::Decision d){
        const auto key=Key(m.scope,link.hostBoot,link.joinBoot,link.run,link.encounter,m.spawner,m.occurrence);
        std::lock_guard g(lock_);auto* s=Enroll(key,m.peerId,m.id);if(!s)return;
        ++s->decisions[static_cast<unsigned>(d)];
        const bool continued=s->lastFrame+1==pass&&s->lease==lease&&s->handle==m.handle&&s->generation==m.generation;
        s->streak=ordinary_binding::Held(d)?(continued?s->streak+1:1):0;
        s->longest=(std::max)(s->longest,s->streak);
        s->lastFrame=pass;s->lease=lease;s->handle=m.handle;s->generation=m.generation;
    }
    void Publish(std::span<const r97_commands::Actor> actors,Id scope,std::span<const ordinary_animation::Slot> roster,const char* unavailable,bool host=false){
        std::lock_guard guard(lock_);
        for(const auto& a:actors){
            if(!a.ordinaryTwin||a.human||!a.room||!a.nativeHandle)continue;
            Enroll(Key(a),host?a.id:a.peerId,host?a.peerId:a.id);
            auto it=std::find_if(rows_.begin(),rows_.end(),[&](const Row& r){
                auto previous=r.actor;previous.actor=a.actor;
                return r.touched&&r.authorityHost==host&&Same(previous,a);
            });
            if(it==rows_.end()){
                it=std::min_element(rows_.begin(),rows_.end(),[](const auto& x,const auto& y){return x.touched<y.touched;});
                FinishThrough(*it,(std::numeric_limits<Id>::max)(),summaries_);
                *it={};it->actor=a;it->authorityHost=host;
            }else if(it->actor.actor!=a.actor){
                WriterSample w{"verified body relocation",0,a.actor,it->actor.actor,GetTickCount64(),Frame()};
                it->between.Observe(w);
                it->actor=a;
            }
            it->touched=++serial_;
        }
        Id mask=0;
        for(auto& r:rows_)if(r.actor.actor&&r.actor.key.scope==scope){
            mask|=Bit(r.actor.actor);
            const auto& a=r.actor;
            const auto it=std::find_if(roster.begin(),roster.end(),[&](const auto& s){return s.spawner==a.key.spawner&&s.ordinal==a.key.occurrence;});
            const bool mapped=std::any_of(actors.begin(),actors.end(),[&](const auto& live){return Same(live,a);});
            const bool local=it!=roster.end()&&it->state.life==ordinary_animation::Life::Local;
            r.decision=unavailable?unavailable:it!=roster.end()?it->state.cause:"absent from producer roster";
            r.caller=local?"Group::Tick/GuestVictim":mapped?"enemies::Script/HostRootFamily":"enemies::Script/SetActors omission";
            r.owner=local?"local":mapped&&!unavailable?(host?"host native":"host ordinary"):"unmapped";
            const auto frame=Frame();
            if(frame&&(frame>=r.latestFrame||r.latestFrame-frame<r.pending.size())){auto& f=At(r,frame);f.producer=r.decision;f.caller=r.caller;f.owner=r.owner;}
        }
        addressMask_.store(mask,std::memory_order_relaxed);
    }
    bool MaybeAddress(Id actor)const{return actor&&(addressMask_.load(std::memory_order_relaxed)&Bit(actor));}
    enemy_motion::Context MotionContext(Id scope,Id actor,Id id,unsigned gen,Id frame){
        enemy_motion::Context ctx;
        if(!frame||!MaybeAddress(actor))return ctx;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard)return ctx;
        for(const auto& r:rows_){
            if(r.actor.key.scope!=scope||r.actor.actor!=actor||r.actor.id!=id||r.actor.generation!=gen)continue;
            const auto& f=r.pending[frame%r.pending.size()];
            for(unsigned back=0;back<r.pending.size()&&frame>back;++back){
                const auto& nav=r.pending[(frame-back)%r.pending.size()];
                if(nav.frame==frame-back&&nav.navigation){ctx.nav=nav.navigation;ctx.navFrame=nav.frame;break;}
            }
            if(f.frame!=frame)break;
            if(f.root)ctx.root=f.root;
            if(f.owner)ctx.owner=f.owner;
            ctx.stock=f.stock;ctx.beforeJob=f.posePass[0];
            if(f.postObserved){
                const auto& prior=r.pending[(frame-1)%r.pending.size()];
                if(const auto* writer=RigWriter(prior,f)){
                    ctx.writer=writer;
                    if(writer==f.gap.largest.name)ctx.callerRva=f.gap.largest.caller;
                }
            }
            break;
        }
        return ctx;
    }
    void Job(Id scope,std::uintptr_t actor,Id id,unsigned generation,Id frame,Id epoch,unsigned seq,Id time,const char* path){
        Note(scope,actor,id,generation,frame,[&](Row& r,FrameRow& f){r.epoch=f.epoch=epoch;f.sequence=seq;f.limbUs=time;f.draw=path;});
    }
    // Only completed guest placements use this path. Stock navigation and
    // observations of a previous placement still call Root directly.
    template<class M> void HostRoot(const M& m,Id frame,const char* branch,Id source,XYZ chosen,
                                    std::optional<XYZ> stock={},std::optional<XYZ> wire={},bool advanced=false,Id wireUs=0){
        HostWriteCompleted(m,frame);
        Root(m,frame,branch,source,chosen,stock,wire,advanced,wireUs);
    }
    template<class M> static void HostWriteCompleted(const M& m,Id frame){
        if(frame)infected_binding::journal.Root(m.scope,m.id,m.generation,frame);
    }
    template<class M> void Root(const M& m,Id frame,const char* branch,Id source,XYZ chosen,
                                std::optional<XYZ> stock={},std::optional<XYZ> wire={},bool advanced=false,Id wireUs=0){
        Note(m.scope,m.actor,m.id,m.generation,frame,[&](Row& r,FrameRow& f){
            f.root=branch;f.rootUs=source;f.chosen=chosen;f.advancedHeldPose=advanced;
            if(stock){f.stock=stock;f.navigation=branch;f.navigationUs=source;f.wire=wire;f.wireUs=wireUs;}
            else if(wire&&!f.wire){f.wire=wire;f.wireUs=wireUs;}
            if(stock&&wire){
                const float distance=Distance(*stock,*wire);++r.driftFrames;r.maxDrift=(std::max)(r.maxDrift,distance);
                auto it=summaries_.find(Key(r.actor));
                if(it!=summaries_.end()){++it->second.driftSamples;it->second.drift=(std::max)(it->second.drift,distance);}
            }
        });
    }
    template<class M> void Recovery(const M& m,Id frame,Id now,unsigned rootState,Id navFrame,Id navAt,
                                    unsigned navState,std::array<Id,4> stamps,const char* branch){
        std::lock_guard guard(lock_);
        if(recoveries_.size()==RecoveryLimit){++recoveryOverflow_;return;}
        recoveries_.push_back({m.scope,m.id,m.spawner,m.occurrence,m.generation,frame,now,navFrame,navAt,
                               rootState,navState,stamps,branch});
        const std::array<Id,4> key{m.scope,m.id,m.generation,frame};
        auto& change=recoveryWriters_[key];
        for(const auto& row:rows_)if(row.actor.key.scope==m.scope&&row.actor.actor==m.actor&&row.actor.id==m.id&&
                                       row.actor.generation==m.generation){
            const auto& f=row.pending[frame%row.pending.size()];
            if(f.frame==frame){
                FirstChange(row,f,change);
                NextRecoveryDraw(f,row.pending[(frame+1)%row.pending.size()],change);
            }
            break;
        }
    }
    static void FirstChange(const Row& r,const FrameRow& f,RigChange& change){
        if(change.writer)return;
        const auto& w=f.gap.firstRigChange;
        if(w.name){change.writer=w.name;change.caller=w.caller;return;}
        const auto moved=[](const auto& a,const auto& b){return a&&b&&Distance(*a,*b)>.001f;};
        if(r.previousPost.frame+1==f.frame&&moved(r.previousPost.rig,f.posePass[0]))change.writer="unresolved between jobs";
        else if(moved(f.posePass[0],f.posePass[1]))change.writer="retail animation job";
        else if(moved(f.posePass[1],f.posePass[2]))change.writer="ordinary body placement";
        else if(moved(f.posePass[2],f.posePass[3]))change.writer="evaluated core replay";
        else if(moved(f.posePass[3],f.rig))change.writer="unresolved after replay";
    }
    static void NextRecoveryDraw(const FrameRow& before,const FrameRow& after,RigChange& change){
        if(!before.frame||before.frame+1!=after.frame||!before.rig||!after.rig)return;
        change.nextFrame=after.frame;change.nextStep=Distance(*before.rig,*after.rig);
        change.nextCaller=0;
        const auto& gap=after.gap.firstRigChange;
        if(after.gap.afterFrame==before.frame&&gap.name&&gap.rigBefore&&Distance(*before.rig,*gap.rigBefore)<.001f){
            change.nextWriter=gap.name;change.nextCaller=gap.caller;
        }else{
            const auto& pass=after.posePass;
            const auto moved=[](const auto& a,const auto& b){return a&&b&&Distance(*a,*b)>.001f;};
            if(moved(before.rig,pass[0]))change.nextWriter="unresolved between jobs";
            else if(moved(pass[0],pass[1]))change.nextWriter="retail animation job";
            else if(moved(pass[1],pass[2]))change.nextWriter="ordinary body placement";
            else if(moved(pass[2],pass[3]))change.nextWriter="evaluated core replay";
            else change.nextWriter=change.nextStep>.001f?"unresolved before next draw":"stationary";
        }
    }
    std::string RecoveriesJson(){
        std::ostringstream out;out<<"{\"stateOrder\":[\"unknown\",\"free\",\"committed\"],\"events\":[";
        std::vector<RecoveryRow> rows;decltype(recoveryWriters_) writers;Id overflow{};
        {std::lock_guard guard(lock_);rows=recoveries_;writers=recoveryWriters_;overflow=recoveryOverflow_;}
        bool comma=false;
        for(const auto& e:rows){
            const auto& w=writers.at({e.scope,e.id,e.generation,e.frame});
            if(comma)out<<',';comma=true;
            out<<"{\"scope\":"<<e.scope<<",\"entity\":"<<e.id<<",\"spawner\":"<<e.spawner<<",\"occurrence\":"<<e.occurrence
               <<",\"generation\":"<<e.generation<<",\"frame\":"<<e.frame<<",\"tick\":"<<e.at
               <<",\"rootPerformer\":"<<e.rootState<<",\"navigationPerformer\":"<<e.navState<<",\"navigationFrame\":"<<e.navFrame
               <<",\"navigationTick\":"<<e.navAt<<",\"ownerWire\":"<<e.stamps[0]<<",\"ownerExpiry\":"<<e.stamps[1]
               <<",\"copyWire\":"<<e.stamps[2]<<",\"copyExpiry\":"<<e.stamps[3]<<",\"branch\":\""<<e.branch
               <<"\",\"firstRigWriter\":\""<<(w.writer?w.writer:"unobserved")<<"\",\"callerRva\":"<<w.caller
               <<",\"nextDrawFrame\":"<<w.nextFrame<<",\"nextDrawStepM\":";
            if(w.nextFrame)out<<w.nextStep;else out<<"null";
            out<<",\"nextDrawWriter\":\""<<(w.nextWriter?w.nextWriter:"unobserved")<<"\",\"nextDrawCallerRva\":"<<w.nextCaller<<'}';
        }
        out<<"],\"overflow\":"<<overflow<<'}';return out.str();
    }
    r97_commands::Actor Retained(Id scope,std::uintptr_t actor){
        std::unique_lock g(lock_,std::try_to_lock);if(!g){++busy_;return {};}
        const Row* result=nullptr;
        for(const auto& r:rows_)if(r.actor.key.scope==scope&&r.actor.actor==actor&&(!result||r.touched>result->touched))result=&r;
        return result?result->actor:r97_commands::Actor{};
    }
    bool Watching(Id scope,std::uintptr_t actor,std::uintptr_t handle,unsigned gen,Id id){
        std::unique_lock g(lock_,std::try_to_lock);if(!g){++busy_;return false;}
        return std::any_of(rows_.begin(),rows_.end(),[&](const Row& r){const auto& a=r.actor;
            return a.key.scope==scope&&a.actor==actor&&a.nativeHandle==handle&&a.generation==gen&&a.id==id;});
    }
    r97_commands::Actor ById(Id scope,Id id){
        if(!id)return {};
        std::unique_lock g(lock_,std::try_to_lock);if(!g){++busy_;return {};}
        const Row* found=nullptr;
        for(const auto& r:rows_)if(r.actor.key.scope==scope&&r.actor.id==id&&(!found||r.touched>found->touched))found=&r;
        return found?found->actor:r97_commands::Actor{};
    }
    Id OpenGap(Id scope,Id actor,Id id,unsigned generation){
        std::unique_lock g(lock_,std::try_to_lock);if(!g){++busy_;return 0;}
        for(const auto& r:rows_)if(r.actor.key.scope==scope&&r.actor.actor==actor&&r.actor.id==id&&
            r.actor.generation==generation)return r.between.afterFrame;
        return 0;
    }
    void Writer(const r97_commands::Actor& a,Id afterFrame,const WriterSample& w){
        if(!afterFrame)return;
        std::unique_lock g(lock_,std::try_to_lock);if(!g){++busy_;return;}
        for(auto& r:rows_)if(Same(r.actor,a)&&r.between.afterFrame==afterFrame){r.between.Observe(w);return;}
    }
    void BeginJob(Id scope,Id actor,Id id,unsigned gen,Id frame){
        Note(scope,actor,id,gen,frame,[](Row& r,FrameRow& f){
            if(r.between.afterFrame){f.gap=r.between;r.between={};}
        });
    }
    void PosePass(Id scope,std::uintptr_t actor,Id id,unsigned gen,Id frame,unsigned pass,XYZ point){
        if(pass<4)Note(scope,actor,id,gen,frame,[&](Row& r,FrameRow& f){
            if(pass==0&&r.between.afterFrame){f.gap=r.between;r.between={};}
            f.posePass[pass]=point;
        });
    }
    void Post(Id scope,std::uintptr_t actor,Id id,unsigned gen,Id frame,std::optional<XYZ> body,std::optional<XYZ> rig){
        Note(scope,actor,id,gen,frame,[&](Row& r,FrameRow& f){
            f.body=body;f.rig=rig;f.postTick=GetTickCount64();f.postObserved=true;
            const auto it=recoveryWriters_.find({scope,id,gen,frame});
            if(it!=recoveryWriters_.end()){
                FirstChange(r,f,it->second);
                NextRecoveryDraw(f,r.pending[(frame+1)%r.pending.size()],it->second);
            }
            if(!recoveryWriters_.empty()){
                auto prior=recoveryWriters_.find({scope,id,gen,frame-1});
                if(prior!=recoveryWriters_.end())NextRecoveryDraw(r.pending[(frame-1)%r.pending.size()],f,prior->second);
            }
            r.between={};r.between.afterFrame=frame;
        });
    }
    std::string Json(){
        std::vector<Row> copy;Summaries summaries;Id overflow;
        {std::lock_guard guard(lock_);for(const auto& r:rows_)if(r.touched)copy.push_back(r);summaries=summaries_;overflow=overflow_;}
        std::ostringstream o;o.imbue(std::locale::classic());o.precision(9);
        o<<"{\"busy\":"<<busy_.load()<<",\"actors\":[";bool comma=false;
        for(auto& r:copy){
            FinishThrough(r,(std::numeric_limits<Id>::max)(),summaries);
            if(comma)o<<',';comma=true;const auto& a=r.actor;
            o<<"{\"scope\":"<<a.key.scope<<",\"hostBoot\":"<<a.room.hostBoot<<",\"guestBoot\":"<<a.room.guestBoot
             <<",\"run\":"<<a.room.run<<",\"encounter\":"<<a.room.encounter<<",\"spawner\":"<<a.key.spawner
             <<",\"occurrence\":"<<a.key.occurrence<<",\"hostId\":"<<(r.authorityHost?a.id:a.peerId)<<",\"guestId\":"<<(r.authorityHost?a.peerId:a.id)
             <<",\"handle\":"<<a.nativeHandle<<",\"generation\":"<<a.generation<<",\"driftSamples\":"<<r.driftFrames
             <<",\"maxStockToHostMetres\":"<<r.maxDrift<<",\"lastGood\":";Write(o,r.good);
            o<<",\"before\":";Write(o,r.before);o<<",\"divergent\":";Write(o,r.divergent);o<<",\"after\":";Write(o,r.after);o<<'}';
        }
        o<<"],\"occurrenceOverflow\":"<<overflow<<",\"leaseOccurrences\":[";comma=false;
        for(const auto& [k,s]:summaries){
            if(comma)o<<',';comma=true;
            o<<"{\"scope\":"<<k[0]<<",\"hostBoot\":"<<k[1]<<",\"guestBoot\":"<<k[2]<<",\"run\":"<<k[3]
             <<",\"encounter\":"<<k[4]<<",\"spawner\":"<<k[5]<<",\"occurrence\":"<<k[6]
             <<",\"hostId\":"<<s.host<<",\"guestId\":"<<s.guest<<",\"admissions\":{";
            for(unsigned i=0;i<s.decisions.size();++i){
                if(i)o<<',';o<<'"'<<ordinary_binding::Name(static_cast<ordinary_binding::Decision>(i))<<"\":"<<s.decisions[i];
            }
            o<<"},\"longestHoldStreak\":"<<s.longest<<",\"driftSamples\":"<<s.driftSamples<<",\"maxStockToHostMetres\":";
            if(s.driftSamples)o<<s.drift;else o<<"null";
            o<<",\"largestRigStep\":";
            if(!s.to.frame)o<<"null";else{
                const auto& f=s.to;const char* writer=f.root?f.root:f.draw?f.draw:"unobserved";
                o<<"{\"metres\":"<<s.step<<",\"writer\":\""<<writer<<"\",\"rigWriter\":\""<<(f.rigWriter?f.rigWriter:"unresolved or stationary")<<"\",\"fromTick\":"<<s.from.postTick<<",\"toTick\":"<<f.postTick
                 <<",\"actorId\":"<<s.stepId<<",\"handle\":"<<s.stepHandle<<",\"generation\":"<<s.stepGeneration<<",\"from\":";
                Write(o,s.from);o<<",\"to\":";Write(o,f);o<<'}';
            }
            o<<'}';
        }
        o<<"]}";return o.str();
    }
};
inline Journal journal;

// The native writer can lose its transition row immediately after submission.
// Observe success here, before any retirement or optional journal lookup.
template<class M,class Pose,class Current,class Write>
bool SubmitHostRoot(const M& m,Id frame,const Pose& pose,const Current& current,Write& write){
    if(!current()||!write(pose,current))return false;
    Journal::HostWriteCompleted(m,frame);
    return true;
}
struct WriterBracket {
    r97_commands::Actor identity{};
    WriterSample sample{};
    Id open{};
    using Probe=void(*)(WriterBracket&,bool);
    inline static Probe probe{};
    WriterBracket(Id actor,const char* name,Id caller){
        if(!probe||!journal.MaybeAddress(actor))return;
        const auto error=GetLastError();
        sample.actor=actor;sample.name=name;sample.caller=caller;probe(*this,false);
        SetLastError(error);
    }
    ~WriterBracket(){
        if(!open)return;
        const auto error=GetLastError();probe(*this,true);SetLastError(error);
    }
};
inline thread_local bool ordinaryFrameSetter{};
}
