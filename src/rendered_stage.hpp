#pragma once
#include "melee_trace_pose.hpp"
#include "tw_player_trace.hpp"
#include <algorithm>
#include <atomic>
#include <optional>
#include <map>

namespace standalone::rendered_stage {
using Id=std::uint64_t;
enum class Pass:unsigned {Infected,Physical,Partner};
inline constexpr const char* PassNames[]{"infected-pose-0x10","physical-attachments","partner-attachments"};
struct Stage {
    Id scope{},wire{},episode{},move{},spawner{},host{},guest{};
    unsigned phase{},occurrence{};
    bool playerChannel{},owner{},ended{};
    bool contactStage{},infectedSwing{};
    bool SameRoute(const Stage& b)const{
        return scope==b.scope&&spawner==b.spawner&&occurrence==b.occurrence&&host==b.host&&guest==b.guest;
    }
};
struct Binding {
    std::uintptr_t actor{},slot{};
    unsigned generation{};
    bool operator==(const Binding&)const=default;
};
struct Visibility {
    bool known{},visible{};
    std::uint8_t mask{},views{};
    std::int64_t lastFrame{},frame{};
};
// Retail is-object-visible? queries all views and also accepts a recent render frame.
inline Visibility ObjectVisibility(std::uint8_t mask,std::uint8_t views,std::int64_t last,std::int64_t frame){
    return {true,(mask&views)!=0||last>=frame,mask,views,last,frame};
}
struct ConcealedModel {
    Id scope{},id{},slot{},model{},rig{};
    unsigned generation{};
    std::uint8_t mask{},views{};
    bool Matches(const ConcealedModel& next)const{
        return scope&&id&&slot&&model&&rig&&generation&&scope==next.scope&&id==next.id&&slot==next.slot&&
               generation==next.generation&&model==next.model&&rig==next.rig;
    }
    std::uint8_t Restore(const ConcealedModel& current,const Visibility& before,const Visibility& after)const{
        if(!Matches(current)||!before.known||!after.known||before.mask||after.mask||
           before.visible||after.visible||!views||before.views!=views||after.views!=views)return 0;
        return mask & views;
    }
};
struct Participant {
    Binding binding{};
    Id id{};
    std::uintptr_t model{},rig{};
    tw_trace::Observation pose{};
    Visibility visibility{};
    Id visibilityRequestTick{},visibilityRequestCaller{};bool requestedVisible{};
};
// Controller role and definition clip at an actual NPC post-pose callback. A
// definition clip alone does not establish an evaluated clip contribution.
struct SwingDraw {
    Id render{},actor{},generation{},move{},actionGeneration{},definitionClip{};
    int role{-1};
    bool controllerKnown{};
    tw_trace::Pose rig{};
};
struct Sample {
    Id tick{};
    Pass pass{};
    std::uintptr_t mappedBody{};
    Participant infected{},physical{},partner{};
    bool nativePair{};
    std::uintptr_t tracedParticipant{};
    SwingDraw swingDraw{};
    bool freePlayer{};
};
struct Request {Id ticket{};Stage stage{};Binding binding{};};
class Journal {
    static constexpr unsigned Limit=256, Lanes=64;
    struct Row {
        Stage stage{};Id ticket{},start{},through{},samples{};
        std::array<Id,3> counts{};
        Sample first{},last{};
        std::optional<Sample> relocated,hidden;
    };
    struct Lane {Id ticket{},expires{};Binding binding{};std::array<Id,3> next{};};
    using ActionKey=std::array<Id,8>;
    using Room=std::array<Id,4>;
    struct Point {Stage stage{};Id at{};Sample sample{};const char* decision{};const char* reason{};Id decisionTick{};};
    struct Whole {
        Point first{},contact{},release{},firstFree{};
        Binding enemy{};
        const char* contactBasis{};const char* outcome{};const char* reason{};
        Id decisionPhase{},decisionWire{},decisionTick{},starts{},lastStart{},lastWire{},wireBeforeRelease{};
        std::map<Id,Point> phases;
        std::map<Id,SwingDraw> swingDraws;
    };
    struct Damage {Room room{};Id spawner{},occurrence{},host{},guest{},hit{},episode{},phase{},wire{},tick{},writes{};};
    // Bound storage per signed action, independently of render tickets and repeat traffic.
    static constexpr size_t ActionLimit=4096;
    std::map<ActionKey,Whole> actions_;
    std::map<Id,Room> rooms_;
    std::map<std::array<Id,9>,Damage> damage_;
    Id overflow_{},damageOverflow_{},phaseCount_{};
    static ActionKey Key(const Stage& s){return {s.scope,s.spawner,s.occurrence,s.host,s.guest,s.playerChannel,s.owner,s.episode};}
    void StageOpened(const Stage& stage,Id tick){
        const auto key=Key(stage);
        if(!actions_.contains(key)&&actions_.size()>=ActionLimit){++overflow_;return;}
        auto& a=actions_[key];
        if(!a.first.at)a.first={stage,tick};
        if(!stage.ended&&!a.phases.contains(stage.wire)){
            if(phaseCount_<ActionLimit*4){a.phases.emplace(stage.wire,Point{stage,tick});++phaseCount_;}
            else ++overflow_;
        }
        if(stage.ended&&!a.release.at){a.wireBeforeRelease=a.lastWire;a.release={stage,tick};}
        if(!stage.ended&&stage.contactStage&&!a.contact.at){
            a.contact={stage,tick};a.contactBasis="signed paired stage";
        }
        a.lastWire=stage.wire;
    }
    void SaveWhole(const Stage& stage,Id tick,const Sample& s){
        const auto it=actions_.find(Key(stage));if(it==actions_.end())return;
        auto& a=it->second;
        if(a.enemy.slot&&s.infected.binding.slot&&(a.enemy.slot!=s.infected.binding.slot||
            a.enemy.generation!=s.infected.binding.generation))return;
        if(s.infected.binding.actor)a.enemy=s.infected.binding;
        if(!stage.ended&&s.nativePair&&!a.contact.sample.nativePair){
            a.contact={stage,tick,s};a.contactBasis="native paired roles";
        }
        if(stage.ended&&stage.playerChannel&&s.freePlayer&&!a.firstFree.at&&a.release.sample.tick&&
           s.pass==(stage.owner?Pass::Physical:Pass::Partner)){
            const auto& prior=stage.owner?a.release.sample.physical:a.release.sample.partner;
            const auto& current=stage.owner?s.physical:s.partner;
            if(current.binding==prior.binding&&current.pose.hasRig&&current.visibility.frame>prior.visibility.frame&&
               current.visibility.visible&&s.infected.pose.hasRig)a.firstFree={stage,tick,s};
        }
        const auto phase=a.phases.find(stage.wire);
        if(stage.infectedSwing&&s.pass==Pass::Infected&&s.swingDraw.render&&
           (phase!=a.phases.end()||stage.wire==a.release.stage.wire))
            a.swingDraws.try_emplace(stage.wire,s.swingDraw);
        if(!stage.ended&&phase!=a.phases.end()&&(!phase->second.sample.tick||
            (s.nativePair&&!phase->second.sample.nativePair)))phase->second.sample=s;
        for(auto* p:{&a.first,&a.contact,&a.release})
            if(p->at&&p->stage.wire==stage.wire&&!p->sample.tick)p->sample=s;
    }
    std::mutex lock_;
    std::array<Row,Limit> rows_{};
    std::array<Lane,Lanes> lanes_{};
    Id serial_{};
    std::atomic<Id> until_{};
    Row& Entry(Id ticket){return rows_[(ticket-1)%Limit];}
    static void PoseJson(std::ostream& s,const tw_trace::Pose* p){
        if(!p){s<<"null";return;}
        s<<'['<<p->position[0]<<','<<p->position[1]<<','<<p->position[2];
        for(float q:p->rotation)s<<','<<q;
        s<<']';
    }
    static void ActorJson(std::ostream& out,const Participant& p){
        out<<"{\"id\":"<<p.id<<",\"resolvedBody\":"<<p.binding.actor<<",\"handle\":"<<p.binding.slot
           <<",\"generation\":"<<p.binding.generation<<",\"model\":"<<p.model<<",\"rig\":"<<p.rig
           <<",\"bodyXYZQuat\":";PoseJson(out,p.pose.Body());out<<",\"renderedXYZQuat\":";PoseJson(out,p.pose.Rig());
        const auto& v=p.visibility;
        out<<",\"objectVisible\":"<<(v.known?(v.visible?"true":"false"):"null");
        if(v.known)out<<",\"viewMask\":"<<unsigned(v.mask)<<",\"activeViews\":"<<unsigned(v.views)
                      <<",\"lastVisibleFrame\":"<<v.lastFrame<<",\"renderFrame\":"<<v.frame;
        if(p.visibilityRequestTick)out<<",\"lastSetVisibleTick\":"<<p.visibilityRequestTick
            <<",\"lastSetVisibleCallerRva\":"<<p.visibilityRequestCaller<<",\"requestedVisible\":"<<(p.requestedVisible?"true":"false");
        out<<"}";
    }
    static void SampleJson(std::ostream& out,const Sample& s){
        if(!s.tick){out<<"null";return;}
        out<<"{\"tick\":"<<s.tick<<",\"after\":\""<<PassNames[static_cast<unsigned>(s.pass)]
           <<"\",\"nativePairedRoles\":"<<(s.nativePair?"true":"false")<<",\"mappedBody\":"<<s.mappedBody<<",\"infected\":";ActorJson(out,s.infected);
        out<<",\"physical\":";ActorJson(out,s.physical);out<<",\"partner\":";ActorJson(out,s.partner);out<<"}";
    }
public:
    void Route(Id scope,Id host,Id guest,Id run,Id encounter){
        if(!scope||!host||!guest||!run||!encounter)return;
        const Room room{host,guest,run,encounter};
        std::lock_guard g(lock_);if(rooms_.contains(scope))return;
        if(rooms_.size()>=4||actions_.size()>=ActionLimit||phaseCount_>=ActionLimit*4||damage_.size()>=ActionLimit){
            for(auto it=rooms_.begin();it!=rooms_.end();){
                if(it->second==room){++it;continue;}
                const auto oldScope=it->first;const auto oldRoom=it->second;
                std::erase_if(actions_,[&](const auto& action){
                    if(action.first[0]!=oldScope)return false;
                    phaseCount_-=action.second.phases.size();return true;
                });
                std::erase_if(damage_,[&](const auto& hit){return hit.second.room==oldRoom;});
                it=rooms_.erase(it);
            }
        }
        if(rooms_.size()<ActionLimit)rooms_.emplace(scope,room);else ++overflow_;
    }
    template<class Link,class Move> void Decision(const Link& link,const Move& m,Id now,const char* branch,const char* why){
        std::lock_guard g(lock_);
        const Room room{link.hostBoot,link.joinBoot,link.run,link.encounter};
        // A decision on a superseded phase may arrive after its successor.
        for(auto it=rooms_.rbegin();it!=rooms_.rend();++it){
            if(it->second!=room)continue;
            const Stage stage{it->first,m.serial,m.episode,m.name,m.spawner,m.hostId,m.guestId,m.phase.index,m.ordinal,true,false,m.ended};
            auto found=actions_.find(Key(stage));if(found==actions_.end())continue;
            auto& a=found->second;
            const auto p=a.phases.find(m.serial);
            Point* point=m.ended?&a.release:p!=a.phases.end()?&p->second:nullptr;
            if(point&&point->stage.wire==m.serial&&point->decisionTick<=now){
                point->decision=branch;point->reason=why;point->decisionTick=now;
            }
            if(std::string_view(branch)=="started"&&m.serial>a.lastStart){++a.starts;a.lastStart=m.serial;}
            if(m.serial>=a.decisionWire){a.outcome=branch;a.reason=why;a.decisionPhase=m.phase.index;a.decisionWire=m.serial;a.decisionTick=now;}
            return;
        }
    }
    template<class Scope,class Target> void Debit(const Scope& route,const Target& target,Id serial,Id episode,Id phase,Id wire,Id tick,bool write){
        if(!serial||!route||!target)return;
        melee_trace::DebitWindow(melee_trace::currentScope.load(),target.hostId,target.guestId);
        melee_trace::Edge(melee_trace::Wound,write?1:0,serial,0,{target.hostId,target.guestId,episode,phase,wire});
        const Room room{route.hostBoot,route.guestBoot,route.run,route.encounter};
        const std::array<Id,9> key{room[0],room[1],room[2],room[3],target.spawner,target.occurrence,target.hostId,target.guestId,serial};
        std::lock_guard g(lock_);
        if(!damage_.contains(key)&&damage_.size()>=ActionLimit){++damageOverflow_;return;}
        auto& d=damage_[key];const auto writes=d.writes+unsigned(write);
        d={room,target.spawner,target.occurrence,target.hostId,target.guestId,serial,episode,phase,wire,tick,writes};
    }
    std::string WholeJson(){
        decltype(actions_) actions;decltype(damage_) damage;decltype(rooms_) rooms;Id overflow,damageOverflow;
        {std::lock_guard g(lock_);actions=actions_;damage=damage_;rooms=rooms_;overflow=overflow_;damageOverflow=damageOverflow_;}
        std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
        const auto route=[&](const Room& r){out<<"\"hostBoot\":"<<r[0]<<",\"guestBoot\":"<<r[1]<<",\"run\":"<<r[2]<<",\"encounter\":"<<r[3];};
        const auto point=[&](const Point& p,const Whole& a){
            if(!p.at){out<<"null";return;}
            out<<"{\"wireSerial\":"<<p.stage.wire<<",\"phase\":"<<p.stage.phase<<",\"move\":"<<p.stage.move
               <<",\"tick\":"<<p.at;
            if(p.decision)out<<",\"decision\":\""<<p.decision<<"\",\"reason\":\""<<p.reason<<"\",\"decisionTick\":"<<p.decisionTick;
            if(p.stage.infectedSwing){
                out<<",\"firstInfectedSwingDraw\":";
                const auto it=a.swingDraws.find(p.stage.wire);
                if(it==a.swingDraws.end())out<<"null";
                else{
                    const auto& d=it->second;
                    out<<"{\"render\":"<<d.render<<",\"actorId\":"<<d.actor<<",\"bodyGeneration\":"<<d.generation
                       <<",\"controllerKnown\":"<<(d.controllerKnown?"true":"false")<<",\"controllerMove\":";
                    if(d.controllerKnown)out<<d.move;else out<<"null";
                    out<<",\"actionGeneration\":"<<d.actionGeneration<<",\"infectedRole\":";
                    if(d.role>=0)out<<d.role;else out<<"null";
                    out<<",\"definitionRoleClip\":";if(d.definitionClip)out<<d.definitionClip;else out<<"null";
                    out<<",\"renderedXYZQuat\":";PoseJson(out,&d.rig);out<<'}';
                }
            }
            out<<",\"sample\":";SampleJson(out,p.sample);out<<'}';
        };
        out<<"{\"overflow\":"<<overflow<<",\"damageOverflow\":"<<damageOverflow<<",\"actions\":[";
        bool comma=false;
        for(const auto& [key,a]:actions){
            if(comma)out<<',';comma=true;const auto& s=a.first.stage;
            out<<'{';route(rooms[s.scope]);out<<",\"scope\":"<<s.scope<<",\"spawner\":"<<s.spawner
               <<",\"occurrence\":"<<s.occurrence<<",\"hostId\":"<<s.host<<",\"guestId\":"<<s.guest
               <<",\"episode\":"<<s.episode<<",\"channel\":\""<<(s.playerChannel?"player":"infected")
               <<"\",\"owner\":"<<(s.owner?"true":"false")<<",\"first\":";point(a.first,a);
            out<<",\"contact\":";point(a.contact,a);out<<",\"release\":";point(a.release,a);out<<",\"firstFree\":";point(a.firstFree,a);
            out<<",\"wireBeforeRelease\":"<<a.wireBeforeRelease;
            out<<",\"contactBasis\":\""<<(a.contactBasis?a.contactBasis:"no signed contact or observed paired roles")
               <<"\",\"lastDecision\":\""<<(a.outcome?a.outcome:"unconfirmed")<<"\",\"reason\":\""<<(a.reason?a.reason:"no decision observed")
               <<"\",\"decisionWire\":"<<a.decisionWire<<",\"decisionTick\":"<<a.decisionTick<<",\"decisionPhase\":"<<a.decisionPhase<<",\"nativeStarts\":"<<a.starts
               <<",\"phases\":[";bool next=false;for(const auto& [index,p]:a.phases){if(next)out<<',';next=true;point(p,a);}out<<"]}";
        }
        out<<"],\"damage\":[";comma=false;
        for(const auto& [key,d]:damage){
            if(comma)out<<',';comma=true;out<<'{';route(d.room);
            out<<",\"spawner\":"<<d.spawner<<",\"occurrence\":"<<d.occurrence<<",\"hostId\":"<<d.host<<",\"guestId\":"<<d.guest
               <<",\"hitSerial\":"<<d.hit<<",\"episode\":"<<d.episode<<",\"phase\":"<<d.phase<<",\"wireSerial\":"<<d.wire
               <<",\"tick\":"<<d.tick<<",\"writes\":"<<d.writes<<'}';
        }
        out<<"]}";return out.str();
    }
    bool Hot(Id now)const{return now&&now<=until_.load(std::memory_order_relaxed);}
    Id Watch(const Stage& s,Id now){
        if(!s.scope||!s.wire||!s.episode||!s.host||!s.guest||!s.spawner||!now)return 0;
        std::lock_guard g(lock_);
        Lane* selected=nullptr;
        Lane* oldest=&lanes_.front();
        Binding known{};
        for(auto& lane:lanes_){
            if(lane.expires<oldest->expires)oldest=&lane;
            if(!lane.ticket||Entry(lane.ticket).ticket!=lane.ticket||Entry(lane.ticket).stage.scope!=s.scope){
                if(!selected)selected=&lane;
                continue;
            }
            const auto& old=Entry(lane.ticket).stage;
            if(!old.SameRoute(s))continue;
            if(lane.binding.slot)known=lane.binding;
            if(old.owner==s.owner&&old.playerChannel==s.playerChannel){
                if(old.wire==s.wire)return lane.ticket;
                selected=&lane;break;
            }
        }
        if(!selected)selected=oldest;
        StageOpened(s,now);
        const auto ticket=++serial_;
        if(selected->ticket&&Entry(selected->ticket).ticket==selected->ticket)Entry(selected->ticket).through=now;
        auto& row=Entry(ticket);row={};row.stage=s;row.ticket=ticket;row.start=now;
        // This is only an observation horizon. Actions and network scheduling do not consult it.
        const auto expires=now+(s.ended?125u:15000u);
        *selected={ticket,expires,known,{}};
        until_.store((std::max)(expires,until_.load()),std::memory_order_relaxed);
        return ticket;
    }
    template<class Filter,class Read> void Observe(Id scope,Id now,Pass pass,Filter filter,Read read){
        if(!scope||!Hot(now))return;
        const auto index=static_cast<unsigned>(pass);
        std::array<Request,Lanes> work;unsigned size=0;
        {
            std::unique_lock g(lock_,std::try_to_lock);if(!g)return;
            for(auto& lane:lanes_){
                if(!lane.ticket||now>lane.expires||now<lane.next[index])continue;
                const auto& row=Entry(lane.ticket);
                if(row.ticket!=lane.ticket||row.stage.scope!=scope||now<row.start||!filter(row.stage))continue;
                lane.next[index]=row.stage.ended&&row.stage.playerChannel?now+1:now+65;work[size++]={lane.ticket,row.stage,lane.binding};
            }
        }
        for(unsigned i=0;i<size;++i){
            const auto& req=work[i];Sample sample{};
            if(!read(req,sample))continue;
            sample.tick=now;sample.pass=pass;
            if(melee_trace::memory.load()){
                const auto& s=req.stage;
                const Participant* player=s.playerChannel?(s.owner?&sample.physical:&sample.partner):
                    sample.tracedParticipant&&sample.tracedParticipant==sample.physical.binding.actor?&sample.physical:
                    sample.tracedParticipant&&sample.tracedParticipant==sample.partner.binding.actor?&sample.partner:nullptr;
                const unsigned role=pass==Pass::Infected?1u:0u;
                const auto* actor=role?&sample.infected:player;
                if(actor&&actor->pose.hasRig&&actor->visibility.known&&actor->visibility.frame>0&&
                    (role||((pass==Pass::Physical)==(player==&sample.physical)))){
                    melee_trace::Key key{s.scope,s.wire,s.episode,s.move,s.spawner,s.host,s.guest,s.occurrence,s.playerChannel};
                    const auto mask=static_cast<melee_trace::H>(s.ended?melee_trace::Last:melee_trace::Entry);
                    melee_trace::View v{key,actor->binding.actor,actor->id,actor->binding.generation};
                    melee_trace::View known{};
                    if(melee_trace::windows[role].Get(known)&&known.key.scope==s.scope&&known.key.wire==s.wire&&
                       known.actor==v.actor&&known.generation==v.generation){
                        v=known;v.key.episode=s.episode;
                    }
                    if(!v.key.ticket&&(!known.key.scope||known.key.scope!=s.scope||known.key.wire<s.wire||
                            (known.key.wire==s.wire&&known.key.channel==key.channel&&s.ended&&!(known.mask&melee_trace::Last)))){
                        v.slot=actor->binding.slot;v.mask=mask;v.start=now;v.through=now+125;
                        melee_trace::windows[role].Put(v);
                    }
                    const auto renderId=static_cast<Id>(actor->visibility.frame);
                    if(v.mask&melee_trace::OrdinaryDraw)
                        melee_trace::ExistingDraw(role,s.scope,v.actor,v.id,static_cast<unsigned>(v.generation),renderId,actor->pose.rig,now);
                    else melee_trace::Draw(v,role,renderId,actor->pose.rig,static_cast<melee_trace::H>(mask|v.mask),now);
                }
            }
            std::unique_lock g(lock_,std::try_to_lock);if(!g)continue;
            auto& row=Entry(req.ticket);
            if(row.ticket!=req.ticket||row.through)continue;
            const auto& enemy=sample.infected.binding;
            auto lane=std::find_if(lanes_.begin(),lanes_.end(),[&](const Lane& value){return value.ticket==req.ticket;});
            if(lane==lanes_.end())continue;
            if(lane->binding.slot&&enemy.slot&&(lane->binding.slot!=enemy.slot||lane->binding.generation!=enemy.generation))continue;
            if(enemy.actor){
                if(!row.relocated&&((lane->binding.actor&&lane->binding.actor!=enemy.actor)||
                   (sample.mappedBody&&sample.mappedBody!=enemy.actor)))row.relocated=sample;
                lane->binding=enemy;
            }
            if(!row.hidden&&sample.infected.visibility.known&&!sample.infected.visibility.visible)row.hidden=sample;
            SaveWhole(row.stage,row.start,sample);
            if(!row.samples)row.first=sample;
            if(sample.tick>=row.last.tick)row.last=sample;
            ++row.samples;++row.counts[index];
        }
    }
    std::string Json(){
        std::vector<Row> snapshot;
        snapshot.reserve(Limit);
        {std::lock_guard g(lock_);const auto count=(std::min)(serial_,Id{Limit});
         for(Id n=serial_-count+1;n<=serial_;++n)snapshot.push_back(Entry(n));}
        std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);out<<'[';
        bool first=true;
        for(const auto& r:snapshot){
            if(!first)out<<',';
            first=false;const auto& s=r.stage;
            out<<"{\"receipt\":"<<r.ticket<<",\"scope\":"<<s.scope<<",\"wireSerial\":"<<s.wire<<",\"episode\":"<<s.episode
               <<",\"phase\":"<<s.phase<<",\"move\":"<<s.move<<",\"spawner\":"<<s.spawner<<",\"occurrence\":"<<s.occurrence
               <<",\"hostId\":"<<s.host<<",\"guestId\":"<<s.guest<<",\"channel\":\""<<(s.playerChannel?"player":"infected")
               <<"\",\"owner\":"<<(s.owner?"true":"false")<<",\"release\":"<<(s.ended?"true":"false")
               <<",\"stageTick\":"<<r.start<<",\"supersededTick\":"<<r.through<<",\"samples\":"<<r.samples
               <<",\"postPassCounts\":["<<r.counts[0]<<','<<r.counts[1]<<','<<r.counts[2]<<"],\"first\":";
            SampleJson(out,r.first);out<<",\"last\":";SampleJson(out,r.last);
            if(r.relocated){out<<",\"firstRelocation\":";SampleJson(out,*r.relocated);}
            if(r.hidden){out<<",\"firstHidden\":";SampleJson(out,*r.hidden);}
            out<<'}';
        }
        out<<']';return out.str();
    }
};
inline Journal journal;
}
