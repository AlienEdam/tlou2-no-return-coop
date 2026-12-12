// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_movement.hpp"
#include <array>
#include <charconv>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace standalone::tw_trace {
using Pose=tw_movement::Locator;
struct Scope {
    std::uint64_t hostBoot{}, guestBoot{}, node{}, sub{}, look{};
    std::uint32_t start{}, stream{};
    bool operator==(const Scope&) const=default;
    explicit operator bool() const {
        return hostBoot&&guestBoot&&hostBoot!=guestBoot&&node&&sub&&look&&stream;
    }
};

inline bool Valid(const Pose& pose) {
    return tw_movement::detail::Finite(pose.position)&&tw_movement::detail::StockSane(pose);
}

struct Observation {
    Pose body{},rig{};
    bool hasBody{},hasRig{};
    const Pose* Body()const{return hasBody?&body:nullptr;}
    const Pose* Rig()const{return hasRig?&rig:nullptr;}
};
template<class ReadBody,class ReadRig> Observation ReadPresentation(ReadBody&& readBody,ReadRig&& readRig){
    Observation result;
    if(!readBody(result.body))return {};
    result.hasRig=readRig(result.rig);
    Pose confirm;
    if(!readBody(confirm)||result.body.position!=confirm.position||result.body.rotation!=confirm.rotation)return {};
    result.hasBody=true;
    return result;
}

struct CopyPass {
    std::uint64_t tick{},serial{};
    unsigned pass{},lower{},upper{};
    bool inside{},issued{},completed{},hasRigBefore{},hasBody{},hasRig{};
    Pose target{},entry{},before{},rigBefore{},bodyAfter{},rigAfter{};
};
struct NativeCopyWriter {
    std::uint64_t tick{},serial{},callerReturnRva{},receiver{},jobHandle{};
    unsigned generation{},jobGeneration{},jobType{},lower{},upper{};
    bool alternative{},matchedAfterRefresh{};
    Pose target{},written{},afterRefresh{};
};
class CopyPassHistory {
    std::mutex lock_;
    std::array<CopyPass,32> rows_{};
    std::array<NativeCopyWriter,32> writers_{};
    std::uint64_t count_{},writerCount_{};
public:
    void Note(const CopyPass& row){
        std::unique_lock lock(lock_,std::try_to_lock);if(lock)rows_[count_++%rows_.size()]=row;
    }
    void NoteWriter(const NativeCopyWriter& writer){
        std::unique_lock g(lock_,std::try_to_lock);if(g)writers_[writerCount_++%writers_.size()]=writer;
    }
    std::string Json(){
        decltype(rows_) saved;decltype(writers_) writers;std::uint64_t count,writerCount;
        {std::lock_guard g(lock_);saved=rows_;count=count_;writers=writers_;writerCount=writerCount_;}
        std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);out<<"{\"total\":"<<count<<",\"events\":[";
        const auto pose=[&](const Pose& p,bool valid=true){
            if(!valid){out<<"null";return;}
            out<<'['<<p.position[0]<<','<<p.position[1]<<','<<p.position[2];
            for(float q:p.rotation)out<<','<<q;
            out<<']';
        };
        const auto first=count>(saved.size())?count-saved.size():0;
        for(auto n=first;n<count;++n){const auto& r=saved[n%saved.size()];if(n!=first)out<<',';
            out<<"{\"tick\":"<<r.tick<<",\"evaluationPass\":"<<r.pass<<",\"changedInside\":"<<(r.inside?"true":"false")
               <<",\"serial\":"<<r.serial<<",\"lowerSeq\":"<<r.lower<<",\"upperSeq\":"<<r.upper
               <<",\"setterIssued\":"<<(r.issued?"true":"false")<<",\"setterCompleted\":"<<(r.completed?"true":"false")
               <<",\"target\":";pose(r.target);out<<",\"entry\":";pose(r.entry);out<<",\"nativeExit\":";pose(r.before);
            out<<",\"rigBefore\":";pose(r.rigBefore,r.hasRigBefore);out<<",\"bodyAfter\":";pose(r.bodyAfter,r.hasBody);
            out<<",\"rigAfter\":";pose(r.rigAfter,r.hasRig);out<<'}';
        }
        out<<"],\"nativeWriterTotal\":"<<writerCount<<",\"nativeWriters\":[";
        const auto begin=writerCount>writers.size()?writerCount-writers.size():0;
        for(auto n=begin;n<writerCount;++n){const auto& w=writers[n%writers.size()];if(n!=begin)out<<',';
            out<<"{\"tick\":"<<w.tick<<",\"serial\":"<<w.serial<<",\"lowerSeq\":"<<w.lower<<",\"upperSeq\":"<<w.upper
               <<",\"callerReturnRva\":"<<w.callerReturnRva<<",\"receiverBody\":"<<w.receiver<<",\"generation\":"<<w.generation
               <<",\"jobType\":"<<w.jobType<<",\"alternative\":"<<(w.alternative?"true":"false")
               <<",\"jobHandle\":"<<w.jobHandle<<",\"jobGeneration\":"<<w.jobGeneration
               <<",\"matchedAfterRefresh\":"<<(w.matchedAfterRefresh?"true":"false")<<",\"target\":";pose(w.target);
            out<<",\"writtenBeforeRefresh\":";pose(w.written);out<<",\"afterRefresh\":";pose(w.afterRefresh);out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline CopyPassHistory copyPasses;

struct WitnessLife {
    std::uint64_t session{};
    std::uint32_t stream{},interval{};
    bool Continues(const WitnessLife& other) const {
        return session&&stream&&session==other.session&&stream==other.stream&&interval==other.interval;
    }
};
// Owned by the game-frame thread. Only sample a contact and its first ordinary
// frames. A different lease, stream or life cannot inherit the tail.
class ContactSampleWindow {
    std::uint64_t lease_{},session_{},lastHeld_{},lastRead_{};
    std::uint32_t stream_{},life_{};
    bool wasHeld_{};
public:
    bool Due(std::uint64_t lease,const WitnessLife& life,std::uint64_t now,bool held){
        if(!held&&!lastHeld_)return false;
        if(lease!=lease_||session_!=life.session||stream_!=life.stream||life_!=life.interval||
           now<lastRead_||(!held&&now-lastHeld_>150)){
            *this={};
        }
        if(!lease||!life.session||!life.stream||!now||(!held&&!lastHeld_))return false;
        lease_=lease;session_=life.session;stream_=life.stream;life_=life.interval;
        if(held)lastHeld_=now;
        const bool sample=held!=wasHeld_||!lastRead_||now-lastRead_>=40;
        wasHeld_=held;
        if(sample)lastRead_=now;
        return sample;
    }
};
struct Token {
    std::uint64_t id{}, lease{}, tick{}, pass{};
    std::size_t slot{};
    bool owner{};
    std::uint64_t look{};
    WitnessLife life{};
    explicit operator bool() const {return id!=0;}
};

class Recorder {
    struct Sample {
        Pose pose{};
        bool valid{};
        void Put(const Pose* p){valid=p&&Valid(*p);if(valid)pose=*p;}
    };
    struct Row {
        Scope scope{};
        std::uint64_t id{},tick{},uptimeMs{};
        std::uint32_t lo{},hi{};
        float fraction{};
        bool fresh{},buffered{},direct{};
        Sample target{},immediate{},post{},visual{},next{},nextVisual{};
    };
    // Both sides use the *sender's* sequence. The sender saves every endpoint
    // in a short window. The receiver takes a draw in its interior. A lost
    // packet or a slower rendering PC therefore need not select the same frame.
    static constexpr unsigned Stride=32, OwnerWidth=14, DrawFirst=3, DrawLast=9;
    enum class Activity:unsigned {Idle,Travel,Turn};
    struct Motion {
        Scope scope{};
        Pose anchor{};
        std::uint32_t travel{}, turn{}, firstBlock{};
        bool haveTravel{},haveTurn{};
        Activity Identify(const Scope& s,std::uint32_t seq,const Pose& pose){
            if(scope!=s){*this=Motion{};scope=s;anchor=pose;firstBlock=seq/Stride;return Activity::Idle;}
            float distance2{};
            for(unsigned i=0;i<3;++i){const float d=pose.position[i]-anchor.position[i];distance2+=d*d;}
            if(distance2>=.0025f){anchor.position=pose.position;travel=seq;haveTravel=true;}
            const float norm=std::sqrt(tw_movement::detail::Dot(pose.rotation,pose.rotation)*
                                       tw_movement::detail::Dot(anchor.rotation,anchor.rotation));
            if(norm>.001f&&std::abs(tw_movement::detail::Dot(pose.rotation,anchor.rotation))<norm*.99966f){
                anchor.rotation=pose.rotation;turn=seq;haveTurn=true;
            }
            if(haveTurn&&static_cast<std::uint32_t>(seq-turn)<Stride)return Activity::Turn;
            if(haveTravel&&static_cast<std::uint32_t>(seq-travel)<Stride)return Activity::Travel;
            return Activity::Idle;
        }
        bool KeepIdle(std::uint32_t seq) const{
            return seq/Stride==firstBlock||
                (haveTravel&&static_cast<std::uint32_t>(seq-travel)<Stride*3)||
                (haveTurn&&static_cast<std::uint32_t>(seq-turn)<Stride*3);
        }
    };
    // Keep recent turns and straight travel independently. A long pause or a
    // return to the hub cannot displace both banks with standing characters.
    template<std::size_t Idle,std::size_t Travel,std::size_t Turn,std::size_t Dodge=0>
    struct Bank {
        std::array<Row,Idle+Travel+Turn+Dodge> rows{};
        std::array<std::size_t,3> cursors{};
        std::size_t dodgeCursor{};
        Motion motion{};
        void Clear(){
            for(auto& row:rows)row.id=0;
            cursors={};dodgeCursor=0;motion={};
        }
        std::size_t Allocate(Activity value,bool keepDodge=false) {
            if constexpr(Dodge>0){
                if(keepDodge){
                    const auto slot=Idle+Travel+Turn+dodgeCursor;
                    dodgeCursor=(dodgeCursor+1)%Dodge;
                    return slot;
                }
            }
            constexpr std::array<std::size_t,3> offsets{0,Idle,Idle+Travel};
            constexpr std::array<std::size_t,3> lengths{Idle,Travel,Turn};
            const auto i=static_cast<std::size_t>(value);
            const auto slot=offsets[i]+cursors[i];
            cursors[i]=(cursors[i]+1)%lengths[i];
            return slot;
        }
    };
    mutable std::mutex mutex_;
    Bank<28,196,196,196> owners_;
    Bank<3,18,18> receivers_;
    std::uint64_t lastOwnerDodgeMs_{};
    std::uint32_t ownerDodgeRun_{};
    struct ContactObservation {
        Scope scope{};
        std::uint64_t uptime{},lease{};
        std::uint32_t seq{},life{};
        bool held{},competing{},placementAllowed{};
        Sample body{},rig{};
    };
    std::array<ContactObservation,256> contactRows_{};
    std::size_t contactCount_{},contactCursor_{};
    Token owner_{},remote_{},previous_{},previousOwner_{};
    Scope lastDrawScope_{};
    std::uint32_t lastBlock_{};
    std::uint64_t id_{},revision_{},savedRevision_{},lastSaveMs_{},ownerCount_{},drawCount_{},fallbackCount_{};
    std::uint64_t hostBoot_{},guestBoot_{};
    bool host_{};
    struct SetFailure {
        Scope scope{};
        std::uint64_t count{},lastTick{};
        std::uint32_t lastSeq{};
    };
    std::array<SetFailure,32> setFailures_{};
    std::uint64_t unscopedSetFailures_{};
    void FailedSet(const Scope& scope,std::uint32_t seq,std::uint64_t tick){
        ++revision_;
        for(auto& failure:setFailures_){
            if(!failure.count||failure.scope==scope){
                failure.scope=scope;++failure.count;failure.lastSeq=seq;failure.lastTick=tick;return;
            }
        }
        ++unscopedSetFailures_;
    }

    bool Same(const Token& a,const Token& b) const {
        return a&&b&&a.id==b.id&&a.lease==b.lease&&a.tick==b.tick&&a.owner==b.owner;
    }
    Row& Mutable(const Token& t){return t.owner?owners_.rows[t.slot]:receivers_.rows[t.slot];}
    Token New(Row& row,const Scope& scope,std::uint64_t lease,std::uint64_t tick,std::size_t slot,bool owner){
        row={};row.scope=scope;row.id=++id_;row.tick=tick;++revision_;
        return {row.id,lease,tick,0,slot,owner,scope.look};
    }
    bool Admitted(const Scope& scope) const {
        return bool(scope)&&(!hostBoot_||(scope.hostBoot==hostBoot_&&scope.guestBoot==guestBoot_));
    }
    struct Snapshot {
        std::vector<Row> owners,receivers;
        std::vector<ContactObservation> contacts;
        std::uint64_t hostBoot{},guestBoot{},unscopedSetFailures{};
        std::array<SetFailure,32> setFailures{};
        bool host{};
    };
    void Copy(Snapshot& s) const {
        s.hostBoot=hostBoot_;s.guestBoot=guestBoot_;s.host=host_;
        s.setFailures=setFailures_;s.unscopedSetFailures=unscopedSetFailures_;
        for(const auto& row:owners_.rows)if(row.id)s.owners.push_back(row);
        for(const auto& row:receivers_.rows)if(row.id)s.receivers.push_back(row);
        const auto first=(contactCursor_+contactRows_.size()-contactCount_)%contactRows_.size();
        for(std::size_t i=0;i<contactCount_;++i)s.contacts.push_back(contactRows_[(first+i)%contactRows_.size()]);
    }
    static void Number(std::ostream& out,float x) {
        // to_chars is locale-independent and retains enough digits to distinguish
        // centimetres even at the largest supported game coordinates.
        char buffer[40]{};
        const auto result=std::to_chars(buffer,buffer+sizeof(buffer),x,std::chars_format::general,9);
        out.write(buffer,static_cast<std::streamsize>(result.ptr-buffer));
    }
    static void Write(std::ostream& out,const Sample& sample){
        if(!sample.valid){out<<"null";return;}
        out<<'[';
        for(float x:sample.pose.position){Number(out,x);out<<',';}
        for(std::size_t i=0;i<4;++i){if(i)out<<',';Number(out,sample.pose.rotation[i]);}
        out<<']';
    }
    static std::string Encode(Snapshot& snapshot){
        const auto byId=[](const Row& a,const Row& b){return a.id<b.id;};
        std::sort(snapshot.owners.begin(),snapshot.owners.end(),byId);
        std::sort(snapshot.receivers.begin(),snapshot.receivers.end(),byId);
        std::vector<Scope> scopes;
        const auto index=[&](const Scope& scope){
            const auto found=std::find(scopes.begin(),scopes.end(),scope);
            if(found!=scopes.end())return static_cast<std::size_t>(found-scopes.begin());
            scopes.push_back(scope);return scopes.size()-1;
        };
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"schema\":2,";
        if(snapshot.hostBoot)out<<"\"role\":\""<<(snapshot.host?"host":"guest")
            <<"\",\"hostBoot\":\""<<snapshot.hostBoot<<"\",\"guestBoot\":\""<<snapshot.guestBoot<<"\",";
        out<<"\"owners\":[";
        bool first=true;
        for(const auto& row:snapshot.owners){
            if(!first)out<<',';
            first=false;
            out<<'['<<index(row.scope)<<','<<row.lo<<','<<row.tick<<','<<(row.fresh?1:0)<<',';
            Write(out,row.target);out<<',';Write(out,row.post);out<<',';Write(out,row.visual);
            out<<',';Write(out,row.next);out<<',';Write(out,row.nextVisual);out<<']';
        }
        out<<"],\"receivers\":[";first=true;
        for(const auto& row:snapshot.receivers){
            if(!first)out<<',';
            first=false;
            out<<'['<<index(row.scope)<<','<<row.lo<<','<<row.hi<<',';
            Number(out,row.fraction);
            out<<','<<row.tick<<','<<(row.buffered?1:0)<<','<<(row.direct?1:0)<<',';
            Write(out,row.target);out<<',';Write(out,row.immediate);out<<',';Write(out,row.post);
            out<<',';Write(out,row.visual);out<<',';Write(out,row.next);
            out<<',';Write(out,row.nextVisual);out<<']';
        }
        // The journal uses this PC's uptime. Keep the existing fixed-width pose
        // rows readable by earlier tools and use their sorted order for both lists.
        const auto times=[&](const std::vector<Row>& rows){
            out<<'[';
            for(std::size_t i=0;i<rows.size();++i){if(i)out<<',';out<<rows[i].uptimeMs;}
            out<<']';
        };
        out<<"],\"sampleUptimeMs\":{\"owners\":";times(snapshot.owners);
        out<<",\"receivers\":";times(snapshot.receivers);
        // Match these timed contact windows to the signed action history. The
        // sequence is the latest received owner state at the instant of the read.
        out<<"},\"partnerContactObservations\":[";first=true;
        for(const auto& d:snapshot.contacts){
            if(!first)out<<',';
            first=false;
            out<<'['<<index(d.scope)<<','<<d.uptime<<','<<d.lease<<','<<d.seq<<','<<d.life<<','
               <<int(d.held)<<','<<int(d.competing)<<','<<int(d.placementAllowed)<<',';
            Write(out,d.body);out<<',';Write(out,d.rig);out<<']';
        }
        out<<"],\"unscopedSetFailures\":"<<snapshot.unscopedSetFailures<<",\"setFailures\":[";first=true;
        for(const auto& f:snapshot.setFailures){
            if(!f.count)continue;
            if(!first)out<<',';
            first=false;
            out<<'['<<index(f.scope)<<','<<f.count<<','<<f.lastSeq<<','<<f.lastTick<<']';
        }
        out<<"],\"scopes\":[";first=true;
        for(const auto& s:scopes){
            if(!first)out<<',';
            first=false;
            // 64-bit IDs are strings so a JSON viewer cannot round them.
            out<<"[\""<<s.hostBoot<<"\",\""<<s.guestBoot<<"\",\""<<s.node<<"\",\""<<s.sub<<"\",\""
               <<s.look<<"\","<<s.start<<','<<s.stream<<']';
        }
        out<<"]}";return out.str();
    }
public:
    void StartSession(std::uint64_t hostBoot,std::uint64_t guestBoot,bool host){
        if(!hostBoot||!guestBoot||hostBoot==guestBoot)return;
        std::lock_guard lock(mutex_);
        if(hostBoot_==hostBoot&&guestBoot_==guestBoot&&host_==host)return;
        hostBoot_=hostBoot;guestBoot_=guestBoot;host_=host;
        owners_.Clear();receivers_.Clear();owner_={};remote_={};previous_={};previousOwner_={};
        lastOwnerDodgeMs_=0;ownerDodgeRun_=0;
        contactCount_=contactCursor_=0;
        lastDrawScope_={};ownerCount_=drawCount_=fallbackCount_=0;setFailures_={};unscopedSetFailures_=0;
        // Persist today's paired attempt even if no native movement follows.
        // An empty current run must never look like a previous successful one.
        ++revision_;savedRevision_=0;lastSaveMs_=0;
    }
    // Later ordinary travel must not evict the source packets needed to check
    // a dodge and its first ordinary step. The capture cadence stays the same.
    void RetainOwnerDodge(std::uint64_t hostBoot,std::uint64_t guestBoot,std::uint32_t run,std::uint64_t now){
        if(!hostBoot||!guestBoot||!run||!now)return;
        std::lock_guard lock(mutex_);
        if(hostBoot!=hostBoot_||guestBoot!=guestBoot_)return;
        lastOwnerDodgeMs_=now;ownerDodgeRun_=run;
    }
    void BeginTick(std::uint64_t lease,std::uint64_t tick){
        std::lock_guard lock(mutex_);
        owner_={};remote_={};
        if(previous_.lease!=lease||previous_.tick+1!=tick)previous_={};
        if(previousOwner_.lease!=lease||previousOwner_.tick+1!=tick)previousOwner_={};
    }
    void Owner(const Scope& scope,std::uint64_t lease,std::uint64_t tick,std::uint32_t seq,bool fresh,const Pose& sent,
               std::uint64_t liveSession=0,std::uint64_t uptimeMs=0){
        std::lock_guard lock(mutex_);
        owner_={};previousOwner_={};
        if(!Admitted(scope)||!lease||!tick||!Valid(sent))return;
        ++ownerCount_;if(!fresh)++fallbackCount_;
        const auto activity=owners_.motion.Identify(scope,seq,sent);
        if(seq%Stride>=OwnerWidth||(activity==Activity::Idle&&!owners_.motion.KeepIdle(seq)))return;
        const bool keepDodge=fresh&&lastOwnerDodgeMs_&&scope.start==ownerDodgeRun_&&
            uptimeMs>=lastOwnerDodgeMs_&&uptimeMs-lastOwnerDodgeMs_<=1650;
        const auto slot=owners_.Allocate(activity,keepDodge);
        auto& row=owners_.rows[slot];owner_=New(row,scope,lease,tick,slot,true);
        owner_.life={liveSession,scope.stream,0};previousOwner_=owner_;
        row.lo=seq;row.fresh=fresh;row.uptimeMs=uptimeMs;row.target.Put(&sent);
    }
    // A previous observation must not survive a new native write, including a
    // synchronous attachment callback invoked from inside that write.
    void BeforeSet(std::uint64_t lease){
        std::lock_guard lock(mutex_);
        if(!lease||remote_.lease==lease)remote_={};
        if(!lease||previous_.lease==lease)previous_={};
    }
    void Hold(std::uint64_t lease){BeforeSet(lease);}
    void ObserveContact(const Scope& scope,std::uint64_t lease,std::uint64_t now,std::uint32_t seq,std::uint32_t life,
                      bool held,bool competing,bool placementAllowed,const Observation& actual){
        if(!actual.Body()||!Valid(*actual.Body()))return;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock||!Admitted(scope)||!lease||!now)return;
        auto& row=contactRows_[contactCursor_];
        row={scope,now,lease,seq,life,held,competing,placementAllowed};
        row.body.Put(actual.Body());row.rig.Put(actual.Rig());
        contactCursor_=(contactCursor_+1)%contactRows_.size();
        if(contactCount_<contactRows_.size())++contactCount_;
        ++revision_;
    }
    void Receiver(const Scope& scope,std::uint64_t lease,std::uint64_t tick,const tw_movement::Display& draw,
                  const Pose* immediate,bool sourceInterpolated=false,bool setSucceeded=true,
                  std::uint64_t liveSession=0,std::uint32_t lifeStart=0,std::uint64_t uptimeMs=0){
        std::lock_guard lock(mutex_);
        remote_={};previous_={};
        if(!Admitted(scope)||!lease||!tick||!draw.locatorValid)return;
        if(!setSucceeded){FailedSet(scope,draw.sourceSeq,tick);return;}
        if(!Valid(draw.locator))return;
        ++drawCount_;
        const auto activity=receivers_.motion.Identify(scope,draw.sourceSeq,draw.locator);
        const auto phase=draw.sourceSeq%Stride,block=draw.sourceSeq/Stride;
        if(phase<DrawFirst||phase>DrawLast||(lastDrawScope_==scope&&lastBlock_==block)||
           (activity==Activity::Idle&&!receivers_.motion.KeepIdle(draw.sourceSeq)))return;
        lastDrawScope_=scope;lastBlock_=block;
        const auto slot=receivers_.Allocate(activity);
        auto& row=receivers_.rows[slot];remote_=New(row,scope,lease,tick,slot,false);
        remote_.life={liveSession,scope.stream,lifeStart};previous_=remote_;
        row.lo=draw.sourceSeq;row.hi=draw.upperSeq;row.fraction=draw.fraction;row.uptimeMs=uptimeMs;
        row.buffered=draw.buffered;row.direct=sourceInterpolated;row.target.Put(&draw.locator);row.immediate.Put(immediate);
    }
    Token Attachment(bool owner,std::uint64_t lease){
        std::lock_guard lock(mutex_);
        const auto& current=owner?owner_:remote_;
        if(!current||current.lease!=lease)return {};
        auto entry=current;entry.pass=0;return entry;
    }
    Token ObservePost(const Token& entry){
        if(!entry)return {};
        std::lock_guard lock(mutex_);
        auto& current=entry.owner?owner_:remote_;
        if(!Same(entry,current))return {};
        ++current.pass;return current;
    }
    void Post(const Token& token,const Pose* body,const Pose* visible){
        if(!token)return;
        std::lock_guard lock(mutex_);
        const auto& current=token.owner?owner_:remote_;
        if(!Same(token,current)||!token.pass||token.pass!=current.pass)return;
        auto& row=Mutable(token);row.post.Put(body);row.visual.Put(visible);++revision_;
    }
    Token Previous(std::uint64_t lease,std::uint64_t tick) const{
        std::lock_guard lock(mutex_);
        return previous_.lease==lease&&previous_.tick+1==tick?previous_:Token{};
    }
    Token PreviousOwner(std::uint64_t lease,std::uint64_t tick) const{
        std::lock_guard lock(mutex_);
        return previousOwner_.lease==lease&&previousOwner_.tick+1==tick?previousOwner_:Token{};
    }
    void Next(const Token& token,const WitnessLife& life,const Pose* body,const Pose* visual){
        if(!token)return;
        std::lock_guard lock(mutex_);
        auto& previous=token.owner?previousOwner_:previous_;
        if(!Same(token,previous)||!previous.life.Continues(life))return;
        auto& row=Mutable(previous);
        row.next.Put(body);row.nextVisual.Put(visual);
        previous={};++revision_;
    }
    std::string Summary() const{
        std::uint64_t owners{},fallbacks{},draws{},rows{};
        {std::lock_guard lock(mutex_);owners=ownerCount_;fallbacks=fallbackCount_;draws=drawCount_;rows=id_;}
        return "{\"schema\":2,\"ownerFrames\":"+std::to_string(owners)+",\"fallbackFrames\":"+
            std::to_string(fallbacks)+",\"remoteFrames\":"+std::to_string(draws)+
            ",\"sampledRows\":"+std::to_string(rows)+"}";
    }
    std::string Json(bool* host=nullptr) const{
        Snapshot s;s.owners.reserve(owners_.rows.size());s.receivers.reserve(receivers_.rows.size());
        s.contacts.reserve(contactRows_.size());
        {std::lock_guard lock(mutex_);Copy(s);}
        if(host)*host=s.host;
        return Encode(s);
    }
    bool TakeJson(std::string& output,std::uint64_t nowMs,bool force=false,bool* host=nullptr){
        // Only the normal status worker writes the sidecar. Game/animation
        // callbacks never allocate, stream JSON, or perform file I/O.
        {
            std::lock_guard lock(mutex_);
            if(savedRevision_==revision_||(!force&&lastSaveMs_&&nowMs-lastSaveMs_<4000))return false;
        }
        Snapshot s;s.owners.reserve(owners_.rows.size());s.receivers.reserve(receivers_.rows.size());
        s.contacts.reserve(contactRows_.size());
        {
            std::lock_guard lock(mutex_);
            if(savedRevision_==revision_)return false;
            Copy(s);savedRevision_=revision_;lastSaveMs_=nowMs;
        }
        if(host)*host=s.host;
        output=Encode(s);return true;
    }
    void RetrySave(){
        std::lock_guard lock(mutex_);savedRevision_=0;lastSaveMs_=0;
    }
};
inline Recorder tape;
} // namespace standalone::tw_trace

