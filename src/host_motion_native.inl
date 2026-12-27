// Included in enemies after SetFrameLocator. The guest roster supplies the handle,
// independently of whether the animation receiver has ever accepted a clip.
namespace host_root {
using namespace host_motion;
using Map=enemy_animation::Map;
// The opening action can end while stock is still carrying this body. The
// service sample only filters work. Never rely on it for a write decision.
inline std::atomic<std::uintptr_t> shieldCandidate{};
inline void NoteShield(bool host,const shield_trace::Held& h){
    shieldCandidate.store(!host&&h.state==shield_trace::Yes&&h.zero==shield_trace::No?h.victim.live:0);
}
inline bool StockShield(const Map& m,bool human){
    namespace mem=native_join::native;
    if(shieldCandidate.load()!=m.actor||!m.actor||!shield_trace::verified||native_join::practiceProfile)return false;
    const auto seat=mem::Seat(0);
    const auto player=mem::Resolve(seat);
    if(!player||player==m.actor)return false;
    const auto h=shield_trace::Holder(player);
    return h.state==shield_trace::Yes&&h.zero==shield_trace::No&&h.family==(human?2u:1u)&&h.id==m.id&&
        h.victim.live==m.actor&&h.victim.slot==m.handle&&h.victim.generation==m.generation&&
        mem::Seat(0)==seat&&mem::Resolve(seat)==player&&shieldCandidate.load()==m.actor;
}
struct Body {
    nr_enemy::Key key{};
    std::uint64_t scope{},hostBoot{},guestBoot{},peer{},handle{};
    unsigned generation{},slot{};bool human{};
    dog::Token dog{};
    bool operator==(const Body&)const=default;
};
// Store successful submissions separately from selections. A later owner
// can revoke the selection before any native write takes place.
struct RootReturn {
    Time scope{},entity{},from{},frame{};
    unsigned generation{};
    Time ticket{};
    const char* before{};
    const char* after{};
};
struct PairSource {
    const char* writer{};
    Time action{},generation{},instance{};
    bool verified{},defending{},otherPlayer{};
    Time claim{},episode{},move{};
    pair_direction::Performers actors{};
    host_timing::PairWriter authority{};
    PairSource(const char* name=nullptr,Time id=0,Time gen=0,Time object=0):
        writer(name),action(id),generation(gen),instance(object){}
};
struct State {
    PairSource pairOwner{};
    std::array<RootReturn,128> handbacks{};
    Time nextHandback{};
    std::mutex mutex;
    Body body{};
    dog::Pairing canine{};
    History stream;
    carry::Return released{};
    infected_matcher::History matcherInputs;
    Time matcherSpatial{},matcherMotion{};
    HumanStance stance{};
    std::uint64_t motionEpoch{};
    Render render;
    host_timing::Playback timed;
    host_timing::MotionMeter meter;
    host_timing::FootReader feet;
    bool timedFrame{},ordinaryTiming{},afterProtectedDraw{};
    Time spatialEpoch{};
    std::uint32_t lastSubmittedCapture{};
    unsigned sourceGeneration{},sourceSkeleton{};
    std::uint64_t lastSequence{},look{},boundAt{},written{},writtenFrame{},teleports{},births{};
    std::uint64_t lastDraw{},missed{},maxMissed{},maxAge{},requested{},reacquired{},yields{},ends{},offerFrame{},offers{},duplicates{};
    std::array<std::uint64_t,std::size(PhaseNames)> phases{};std::array<Time,2> offerWires{};
    Owner latestOwner=Owner::Unknown;
    Site lastSite=Site::None;
    Pose lastSubmitted{};Source chosenSource{};
    Time observedFrame{},refusals{},guestLook{},rigAt{};unsigned refusedSender{},receiverSkeleton{};
    const char* displayedWriter="unobserved";
    const char* returnWriter{};
    Time returnFrame{};
    const char* observedWriter="unobserved";std::array<float,3> proposed{};
    std::array<float,4> proposedRotation{};Time proposalFrame{};
    std::optional<Pose> beforeJump;
    bool outage{},wasOwned{},awaitOrdinary{};Time signedEnds{},lastEndWire{},firstOrdinaryDraw{};
    enum Reset : unsigned { Binding=1,Generation=2,SignedBirth=4,Relocation=8,Expired=16,Handback=32,Reacquired=64 };
    Time resetFrame{};unsigned resetMask{};
    void NoteReset(Time frame,Reset reason){
        if(frame!=resetFrame){resetFrame=frame;resetMask=0;}
        resetMask|=reason;
        if(reason==Binding||reason==Generation||reason==SignedBirth||reason==Relocation){
            ++spatialEpoch;released={};pairOwner={};returnWriter=nullptr;
        }
    }
    void NewBody(Body next,Time now,Reset reason=Binding){
        resetMask=0;NoteReset(OrdinaryFrame(),reason);
        body=next;canine={};released={};stance={};boundAt=now;stream.Reset();render={};timed.Reset();host_timing::retired.Add(timed.handback);timed={};meter={};feet={};afterProtectedDraw=timedFrame=ordinaryTiming=false;lastSubmittedCapture=0;sourceGeneration=sourceSkeleton=0;
        lastSequence=look=written=writtenFrame=teleports=births=lastDraw=missed=maxMissed=maxAge=requested=reacquired=yields=ends=offerFrame=offers=duplicates=0;
        phases={};latestOwner=Owner::Unknown;lastSite=Site::None;beforeJump.reset();outage=wasOwned=awaitOrdinary=false;signedEnds=lastEndWire=firstOrdinaryDraw=0;
        chosenSource={};offerWires={};observedFrame=refusals=guestLook=rigAt=refusedSender=receiverSkeleton=0;
        displayedWriter="unobserved";returnWriter=nullptr;returnFrame=0;
        observedWriter="unobserved";proposed={};proposedRotation={};proposalFrame=0;lastSubmitted={};
    }
};
inline std::array<State,encounter_join::MaxEnemies> slots;
// Write under the slot's existing lock. No cross-enemy lock on animation workers.
inline std::atomic<Time> returnCount{};
inline std::string ReturnStatus(){
    std::array<RootReturn,128> copy{};
    const auto count=returnCount.load(),first=count>copy.size()?count-copy.size():0;
    for(auto& slot:slots){
        std::unique_lock lock(slot.mutex,std::try_to_lock);
        if(!lock)continue;
        for(const auto& row:slot.handbacks)if(row.ticket>first&&row.ticket<=count)
            copy[(row.ticket-1)%copy.size()]=row;
    }
    std::ostringstream out;out<<'[';
    bool comma=false;
    for(auto i=first;i<count;++i){
        const auto& r=copy[i%copy.size()];
        if(!r.ticket)continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"scope\":"<<r.scope<<",\"id\":"<<r.entity<<",\"generation\":"<<r.generation
           <<",\"displayedFrame\":"<<r.from<<",\"frame\":"<<r.frame<<",\"writerBefore\":\""<<r.before
           <<"\",\"writerAfter\":\""<<r.after<<"\"}";
    }
    return out.str()+"]";
}

inline std::array<std::atomic<Body>,encounter_join::MaxEnemies> bodies;
struct RigBinding { Time rig{},actor{};bool operator==(const RigBinding&)const=default; };
inline std::array<std::atomic<RigBinding>,encounter_join::MaxEnemies> rigs{};
struct RigBucket {std::array<std::atomic<Time>,(encounter_join::MaxEnemies+63)/64> bits{};};
inline std::array<RigBucket,256> rigIndex{};
inline RigBucket& Bucket(Time rig){return rigIndex[((rig>>5)^(rig>>15))%rigIndex.size()];}
// Roster is the sole publisher. Verify the destination's current rig again at commit.
inline void BindRig(unsigned slot,RigBinding next){
    const auto old=rigs[slot].load();if(old==next)return;
    const Time bit=Time{1}<<(slot%64);
    if(old.rig)Bucket(old.rig).bits[slot/64].fetch_and(~bit);
    rigs[slot].store(next);
    if(next.rig)Bucket(next.rig).bits[slot/64].fetch_or(bit);
}
inline bool Enabled(){return requestHostMotion.load(std::memory_order_relaxed)&&!enemy_animation::host&&!native_join::practiceProfile;}
inline bool LegacyHuman(const Body& b){return b.human&&!host_timing::humanAllStates.load(std::memory_order_relaxed);}
inline bool Matched(const Body& b){return matchedTiming.load(std::memory_order_relaxed)||(b.human&&host_timing::humanAllStates.load(std::memory_order_relaxed));}
inline bool HumanCandidate(const nr_enemy::View& v){
    if(host_timing::humanAllStates.load(std::memory_order_relaxed))return true; // Roster verifies the live actor family before publishing a body.
    if(!humanFreeMotion.load(std::memory_order_relaxed)||!human_clip::stockMode.load(std::memory_order_relaxed)||
       v.slot>=enemy_motion::humanSamples.size())return false;
    const auto s=enemy_motion::humanSamples[v.slot].load();
    return v.key&&s.id==v.key.id&&s.scope==scopeVersion.load()&&s.generation&&s.tick;
}
inline bool Eligible(const nr_enemy::View& v){
    if(v.enrolledHandle&&boss_schedule::ScriptPlacement(v.key.id))return false;
    if(dog::Recipe(v.key.spawner))return v.slot<dog::entries.size()&&dog::entries[v.slot].load().life.Matches(v);
    return v.key&&v.paired&&v.peerId&&v.alive&&v.peerAlive&&!v.friendly&&!v.killed&&!v.peerKilled&&!v.guestDeathReported&&
        (infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(v.key.spawner))||HumanCandidate(v));
}
// Only a previously bound living guest can bridge a confirmed host death.
inline bool DeathHandoff(const Body& b,const nr_enemy::View& v){
    return b.human&&host_timing::humanAllStates.load()&&b.handle&&b.generation&&b.peer&&
        v.key==b.key&&v.slot==b.slot&&v.paired&&v.peerId==b.peer&&v.alive&&!v.killed&&!v.friendly&&v.peerKilled&&!v.peerAlive;
}
inline bool Matches(const Body& b,const nr_enemy::View& v){
    if(dog::Recipe(v.key.spawner)){
        const auto e=dog::Get(b.dog);
        return e.token&&v.slot==b.slot&&b.slot==b.dog.slot&&e.life.Matches(v)&&!e.life.host&&
            e.life.room.hostBoot==b.hostBoot&&e.life.room.guestBoot==b.guestBoot&&e.life.scope==b.scope&&
            e.life.handle==b.handle&&e.life.generation==b.generation&&b.peer==v.peerId&&b.key==v.key;
    }
    return !b.dog&&v.slot==b.slot&&v.key==b.key&&v.peerId==b.peer&&v.AdmitsBody(b.key.id,b.handle,b.generation)&&
        (Eligible(v)||DeathHandoff(b,v));
}
inline std::optional<Map> Resolve(const Body& b){
    if(!b.handle||!b.generation||!b.scope||b.scope!=scopeVersion.load())return {};
    const native_join::native::Handle h{b.handle,b.generation,0};
    const auto actor=native_join::native::Resolve(h);
    const auto who=guest_combat::Identify(actor);
    std::uint64_t look{};
    if(who.id!=b.key.id||who.handle!=h||!who.Matches(actor)||(b.human&&enemy_animation::Family(actor)!=2))return {};
    nr_enemy::Read(actor+0x180,look);
    if(b.dog){
        const auto e=dog::Get(b.dog);
        if(!e.token||e.life.actor!=actor||e.life.look!=look||!dog_native::Stable(e.life))return {};
    }
    return Map{actor,who.id,look,b.key.spawner,b.scope,b.generation,b.key.occurrence,b.peer,b.handle};
}
inline void Publish(unsigned slot,Body next,Time us){
    auto& state=slots[slot];std::lock_guard guard(state.mutex);
    if(state.body==next)return;
    state.NewBody(next,us);bodies[slot].store(next);
}
template<class Adapter>
inline void Roster(Adapter& native,const nr_enemy::Link& link,std::uint64_t scope,bool active){
    const auto us=enemy_animation::Micros();
    std::array<nr_enemy::View,encounter_join::MaxEnemies> roster{};
    if(active)book.VisitAnimationRoster([&](const nr_enemy::View& v,bool gone){if(!gone&&(Eligible(v)||DeathHandoff(bodies[v.slot].load(),v)))roster[v.slot]=v;});
    for(unsigned i=0;i<roster.size();++i){
        const auto& v=roster[i];auto prior=bodies[i].load();Body next{};
        if(v.key){
            if(prior.hostBoot==link.hostBoot&&prior.guestBoot==link.joinBoot&&prior.scope==scope&&Matches(prior,v)){
                if(const auto live=Resolve(prior)){
                    Time rig{};nr_enemy::Read(live->actor+0x1c0,rig);BindRig(i,{rig,live->actor});continue;
                }
            }
            if(v.peerKilled){Publish(i,{},us);BindRig(i,{});continue;}
            if(dog::Recipe(v.key.spawner)){
                const auto e=dog::entries[i].load();
                const Body candidate{v.key,scope,link.hostBoot,link.joinBoot,v.peerId,e.life.handle,e.life.generation,i,false,e.token};
                if(Matches(candidate,v)&&Resolve(candidate))next=candidate;
            }else if(v.enrolledHandle){
                // Never reacquire a named slot by ID. Resolve only its original handle.
                Body enrolled{v.key,scope,link.hostBoot,link.joinBoot,v.peerId,v.enrolledHandle,v.enrolledGeneration,i,false};
                if(const auto m=Resolve(enrolled)){
                    enrolled.human=enemy_animation::Family(m->actor)==2;
                    if(enrolled.human?HumanCandidate(v):infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(v.key.spawner)))
                        next=enrolled;
                }
            }else if(const auto binding=native.RootIdentity(v.key.id);binding.id==v.key.id&&binding.actor){
                const auto m=enemy_animation::Mapping(binding,v.key,scope,v.peerId);
                const bool human=HumanCandidate(v)&&enemy_animation::Family(m.actor)==2;
                if(m.handle&&(human||infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(v.key.spawner)))&&
                   guest_combat::Identify(m.actor).Matches(m.actor))
                    next={v.key,scope,link.hostBoot,link.joinBoot,v.peerId,m.handle,m.generation,i,human};
            }
        }
        if(next!=prior)Publish(i,next,us);
        RigBinding binding{};
        if(const auto m=Resolve(next)){binding.actor=m->actor;nr_enemy::Read(m->actor+0x1c0,binding.rig);}
        BindRig(i,binding);
    }
}
inline void Receive(const nr_enemy::Sample& sample,std::uint64_t scope,Time received,const infected_matcher::Intent* intent){
    using infected_matcher::Step;
    const bool trace=intent&&infected_matcher::enabled.load(std::memory_order_relaxed);
    const auto refusal=[&](Step why){if(trace)infected_matcher::Note(why);};
    nr_enemy::View view{};
    if(!Enabled()||!sample.sourceGeneration||!book.TryLocal(sample.targetId,view)||!view.key||view.slot>=slots.size()||
       view.peerId!=sample.sourceId||view.key.spawner!=sample.spawner||view.key.occurrence!=sample.occurrence){
        refusal(Step::GuestMotionRejectedBinding);return;
    }
    auto& s=slots[view.slot];std::lock_guard guard(s.mutex);
    if(!Matches(s.body,view)||s.body.scope!=scope||s.body.hostBoot!=sample.hostBoot||s.body.guestBoot!=sample.joinBoot||
       s.body.key.run!=sample.run||s.body.key.encounter!=sample.encounter||
       received<s.boundAt||received-s.boundAt<Time(sample.age)*1000){refusal(Step::GuestMotionRejectedRoomOrAge);return;}
    // A packet can arrive after the script published its binding and before
    // the next roster pass. Do not seed history for an expired local life.
    if(s.body.dog){
        const auto e=dog::Get(s.body.dog);
        if(!e.token||!sample.sourceId||!sample.targetId||!sample.capturedUs||!sample.sourceSkeleton||
           sample.sourceSkeleton!=e.life.visible||sample.attack.episode||!Resolve(s.body)||
           (s.sourceGeneration&&s.sourceGeneration!=sample.sourceGeneration)){
            ++dog::refused;return;
        }
    }
    if(view.enrolledHandle){
        if(!Resolve(s.body)){
            s.NewBody({},received);bodies[view.slot].store({});
            refusal(Step::GuestMotionRejectedLife);return;
        }
        if(s.sourceGeneration&&s.sourceGeneration!=sample.sourceGeneration){
            refusal(Step::GuestMotionRejectedLife);return;
        }
    }
    const auto epoch=channel.MotionEpoch();
    if(s.motionEpoch!=epoch){
        if(s.body.dog)s.canine={};
        s.stream.Reset();s.render={};s.timed.Reset();host_timing::retired.Add(s.timed.handback);s.timed={};s.meter={};s.feet={};s.afterProtectedDraw=s.timedFrame=false;s.beforeJump.reset();s.lastSequence=0;s.motionEpoch=epoch;s.stance={};
    }
    if(sample.sequence<=s.lastSequence){refusal(Step::GuestMotionRejectedSequence);return;}
    if(view.peerKilled&&(!s.sourceGeneration||s.sourceGeneration!=sample.sourceGeneration)){refusal(Step::GuestMotionRejectedLife);return;}
    if(s.sourceGeneration&&s.sourceGeneration!=sample.sourceGeneration){
        const auto floor=s.lastSequence;
        s.NewBody(s.body,received,State::Generation);s.lastSequence=floor;s.stream.Reset(floor);
    }
    if(LegacyHuman(s.body)){
        const auto stance=sample.attack.episode?HumanStance::Protected:sample.humanStance;
        if(stance!=s.stance){
            s.stance=stance;s.stream.Reset(s.lastSequence);s.render={};s.timed.clock={};s.timed.OwnerTookOver(true);
            s.timedFrame=false;s.beforeJump.reset();++s.spatialEpoch;
        }
    }
    const auto old=s.stream.Latest();
    if(old&&s.beforeJump&&nr_enemy::Distance2(old->pose,sample.pose)<=16.f&&nr_enemy::Distance2(*s.beforeJump,sample.pose)>16.f){
        s.stream.Reset(s.lastSequence);s.timed.Reset();if(LegacyHuman(s.body))s.timed.OwnerTookOver(true);s.feet={};s.meter.next=0;s.afterProtectedDraw=false;
        if(Matched(s.body)){s.render={};s.timedFrame=false;}s.beforeJump.reset();++s.teleports;s.NoteReset(OrdinaryFrame(),State::Relocation);
    }else if(old&&nr_enemy::Distance2(old->pose,sample.pose)>16.f)s.beforeJump=old->pose;
    else s.beforeJump.reset();
    if(s.stream.Push({sample.pose,sample.sequence,received,Time(sample.age)*1000,sample.capturedUs})){
        s.timed.clock.Packet(*s.stream.Latest());
        if(s.timed.locomotion.Active())s.timed.locomotion.Push(*s.stream.Latest());
        if(!s.body.human&&!s.body.dog&&infected_matcher::enabled.load(std::memory_order_relaxed)){
            if(s.matcherSpatial!=s.spatialEpoch||s.matcherMotion!=epoch||s.look!=sample.look||
               s.sourceSkeleton!=sample.sourceSkeleton)s.matcherInputs={};
            s.matcherSpatial=s.spatialEpoch;s.matcherMotion=epoch;
            s.matcherInputs.Push({sample.sequence,received-Time(sample.age)*1000,sample.capturedUs,
                                  intent?*intent:infected_matcher::Intent{},nr_enemy::GroundSpeed(sample)});
            if(trace)infected_matcher::Note(Step::GuestMotionAccepted);
        }else refusal(Step::GuestMotionRejectedBinding);
        if(view.enrolledHandle)bossCensus.Observe(scope,{view.key.id,view.enrolledHandle,view.enrolledGeneration},
            view.key.spawner,[&](boss_infected::Motion& m){
                if(!m.received){m.received=GetTickCount64();m.host=sample.pose.position;m.age=sample.age;}
            });
        s.lastSequence=sample.sequence;s.look=sample.look;s.sourceGeneration=sample.sourceGeneration;s.sourceSkeleton=sample.sourceSkeleton;
    }else refusal(Step::GuestMotionRejectedRoot);
}
inline void Birth(const nr_enemy::View& v,Time us){
    if(!Enabled()||!v.key||v.slot>=slots.size())return;
    auto& s=slots[v.slot];std::lock_guard guard(s.mutex);
    if(Matches(s.body,v)){s.stream.Reset(s.lastSequence);s.render={};s.timed.Reset();if(LegacyHuman(s.body))s.timed.OwnerTookOver(true);s.feet={};s.meter.next=0;s.afterProtectedDraw=s.timedFrame=false;s.boundAt=us;s.beforeJump.reset();++s.births;s.NoteReset(OrdinaryFrame(),State::SignedBirth);}
}
// Still on its chain: leave every write to the map.
inline bool Chained(const Body& b){
    return !boss_infected::MayMove(b.key.spawner,scopeVersion.load(),{b.key.id,b.handle,b.generation});
}
inline bool ForActor(std::uintptr_t actor,Body& body,Map& map){
    if(!Enabled()||!actor)return false;
    const auto who=guest_combat::Identify(actor);nr_enemy::View v{};
    if(!who.id)return false;
    if(!book.TryLocal(who.id,v)||!v.key){
        for(auto& cell:bodies){
            const auto b=cell.load();
            if(b.handle&&b.key.id==who.id&&b.handle==who.handle.slot&&b.scope==scopeVersion.load()){
                if(Chained(b))return false;
                body=b;
                if(const auto live=Resolve(b);live&&live->actor==actor)map=*live;
                return true;
            }
        }
        return false;
    }
    if(v.slot>=bodies.size())return false;
    if(!boss_infected::MayMove(v.key.spawner,scopeVersion.load(),{v.key.id,who.handle.slot,who.handle.generation}))return false;
    body=bodies[v.slot].load();
    if(!infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(v.key.spawner))&&
       !body.dog&&!(body.human&&body.key==v.key&&HumanCandidate(v)))return false;
    const auto m=Resolve(body);
    if(m&&m->actor==actor&&Matches(body,v))map=*m;
    return (!body.human&&!body.dog)||map.actor!=0; // A known infected must never fall through to a competing ordinary writer.
}
inline bool ForRig(Time rig,Body& b,Map& m){
    if(!Enabled()||!rig)return false;
    const auto& bucket=Bucket(rig);
    for(unsigned word=0;word<bucket.bits.size();++word){
        auto mask=bucket.bits[word].load();
        while(mask){
            const auto slot=64u*word+static_cast<unsigned>(std::countr_zero(mask));mask&=mask-1;
            const auto saved=rigs[slot].load();if(saved.rig!=rig)continue;
            b=bodies[slot].load();if(Chained(b))continue;
            const auto current=Resolve(b);Time measured{};
            if(current&&nr_enemy::Read(current->actor+0x1c0,measured)&&measured==rig){m=*current;return true;}
        }
    }
    return false;
}
using Controller=enemy_motion::RootAction(*)(std::uintptr_t,std::uint64_t,std::uint32_t);
inline std::atomic<Controller> controller{},dogController{};
inline constexpr char Directing[]="confirmed guest melee pair";
inline constexpr char ByEnemy[]="bystander enemy";
inline constexpr char PairedProtection[]="paired melee protection";
inline constexpr char GrabRoot[]="grab root";
inline constexpr char VisualOwner[]="visual phase";
inline constexpr char DefenseOwner[]="defense phase";
inline constexpr char ParticipantOwner[]="native participant";
inline constexpr char NativeSigned[]="native signed action";
// An observer can change while the same guest controller is still writing.
// Keep the writer on the displayed pose. Use the live proposal only as proof
// that two observations describe that same writer, never as a movement grant.
using PairWriter=host_timing::PairWriter;
using PairTarget=pair_direction::Target;
inline bool ControllerOwner(const PairSource& a){return !a.writer||a.writer==ParticipantOwner;}
inline bool WindowOwner(const PairSource& a){
    return a.writer==VisualOwner||a.writer==DefenseOwner||(a.writer==PairedProtection&&a.episode);
}
inline PairWriter Writer(const PairSource& a){
    if(ControllerOwner(a))return {PairWriter::Controller,a.action,a.generation,a.instance};
    if(WindowOwner(a))return {a.defending?PairWriter::Defense:PairWriter::Visual,a.action};
    if(a.writer==Directing)return {PairWriter::Directed,a.action};
    if(a.writer==ByEnemy)return {PairWriter::Partner,a.action};
    if(a.writer==GrabRoot)return {PairWriter::Grab,a.action};
    if(a.writer==PairedProtection)return {PairWriter::Joint,a.action};
    return {PairWriter::Signed,a.action,a.generation,a.instance};
}
inline pair_direction::Performers Participants(const r97_melee::VisualPhase& phase){
    return {phase.enemyActor,phase.playerActor,phase.playerId,phase.playerGeneration,phase.name};
}
inline void IdentifyPair(PairSource& source,const Body& b,const Map& m,Time now){
    const auto proposal=pair_direction::channel.Current(m.scope).proposal;
    if(!proposal.Matches(m,b.key.book,now)||source.defending)return;
    if(ControllerOwner(source)&&(!source.action||!proposal.actors.Controls({source.instance,source.generation})))return;
    if(WindowOwner(source)&&!proposal.actors.SamePair(source.actors))return;
    if(source.writer==Directing&&source.action!=proposal.number)return;
    source.claim=proposal.number;source.actors=proposal.actors;source.verified=true;
}
template<class Action> PairSource ControllerSource(const Body& b,const Map& m,Time now,const char* writer,const Action& action){
    PairSource source{writer,action.slot,action.generation,action.instance};
    if constexpr(requires{action.otherPlayer;})source.otherPlayer=action.otherPlayer;
    if constexpr(requires{action.name;})source.move=action.name;
    else source.move=action.move;
    if(!b.human&&!source.otherPlayer)IdentifyPair(source,b,m,now);
    return source;
}
inline PairSource WindowSource(const Body& b,const Map& m,Time now,const char* writer,const r97_melee::VisualPhase& phase,bool defense){
    PairSource a{writer,phase.episode};
    a.episode=phase.episode;a.defending=defense;a.actors=Participants(phase);
    IdentifyPair(a,b,m,now);
    return a;
}
inline bool SameWriter(const PairSource& a,const PairSource& b){
    if(a.defending!=b.defending||a.otherPlayer!=b.otherPlayer)return false;
    if(a.claim&&b.claim&&a.claim!=b.claim)return false;
    if(a.actors.player&&b.actors.player&&!a.actors.SamePair(b.actors))return false;
    if(a.verified&&b.verified&&(a.actors.playerAction!=b.actors.playerAction||
       a.actors.enemyAction!=b.actors.enemyAction))return false;
    if(ControllerOwner(b)&&a.authority.kind==PairWriter::Controller&&a.authority.slot&&
       a.authority!=Writer(b))return false;
    if(Writer(a)==Writer(b))return true;
    if(ControllerOwner(a)&&ControllerOwner(b))return false;
    const auto aliases=[](const PairSource& p){return ControllerOwner(p)||WindowOwner(p)||p.writer==Directing;};
    if(!aliases(a)||!aliases(b)||a.defending)return false;
    // A visual poll or an approval can be the first proof for a native
    // controller. Conversely a native fallback must still verify that slot.
    if(ControllerOwner(a))return b.verified&&b.actors.Controls({a.instance,a.generation});
    if(ControllerOwner(b))return b.verified&&a.claim==b.claim;
    if(a.claim&&a.claim==b.claim)return true;
    return WindowOwner(a)&&b.writer==Directing&&b.verified&&a.actors.SamePair(b.actors);
}
// Inspect has verified the living body. Keep the existing owner priority.
inline std::optional<Owner> Observed(const Body& b,const Map& m,Time now,PairSource* source){
    const auto protect=[&](const char* reason,Time action=0){
        if(source)*source={reason,action};
        return Owner::Signed;
    };
    const auto owns=[&](const auto& window,r97_melee::VisualPhase& phase){
        return window.MayOwn(m.actor)&&window.Read(false,m.scope,now,phase)&&phase.enemyActor==m.actor&&
            phase.enemyGeneration==m.generation&&phase.hostId==m.peerId&&phase.guestId==m.id&&
            phase.spawner==m.spawner&&phase.ordinal==m.occurrence;
    };
    if(const auto claim=pair_direction::GuestRoot(m,now)){
        if(source){*source={Directing,claim};IdentifyPair(*source,b,m,now);}
        return Owner::Signed;
    }
    if(b.human&&!LegacyHuman(b)&&r97_melee::Owns(m.scope,m.id,now))return protect("human melee ownership");
    if(const auto lease=bystander::Enemy(m.actor))return protect(ByEnemy,lease->action);
    if(playback_options::Holds(m.actor,now))return protect("playback hold");
    const auto window=[&](const char* writer,const r97_melee::VisualPhase& phase,bool defending){
        if(source)*source=WindowSource(b,m,now,writer,phase,defending);
        return Owner::Signed;
    };
    Time action{};
    paired_melee::Confirmation proof{};
    if(paired_melee::channel.Protect(m,now,&action,&proof))
        return proof.phase.episode?window(PairedProtection,proof.phase,proof.defending):protect(PairedProtection,action);
    if(r97_melee::OwnsGrabRoot(m.scope,m.id,m.actor,m.generation,now,&action))return protect(GrabRoot,action);
    r97_melee::VisualPhase phase{};
    if(owns(r97_melee::visual,phase))return window(VisualOwner,phase,false);
    if(owns(r97_melee::defense,phase))return window(DefenseOwner,phase,true);
    return {};
}
inline void TraceExit(const State& s,Time us){
    const auto& b=s.body;const auto& a=s.pairOwner;
    if(!s.timed.pair.held||!b.handle||b.dog)return;
    enemy_motion::journal.PairEdge(b.key.id,b.handle,b.generation,OrdinaryFrame(),us,"root release",
        a.writer?a.writer:"attached controller",a.action,a.move,b.peer,b.key.spawner,b.key.occurrence);
}
// A new owner also revokes a selection already handed to a movement writer.
// This applies while held, after release and after the first successful write.
inline void NewPair(State& s){
    const auto& p=s.timed.pair;
    if(!p.held&&!p.released&&!s.timed.handback.directed)return;
    if(p.held)TraceExit(s,enemy_animation::Micros());
    s.timed.DiscardPair();s.pairOwner={};s.returnWriter=nullptr;s.timedFrame=false;
    ++s.render.serial;
}
inline void Release(State& s,Time us){
    if(!s.timed.pair.held)return;
    TraceExit(s,us);
    s.timed.ReleasePair(us,s.pairOwner.authority);s.returnWriter=nullptr;++s.render.serial;
}
inline void WindowEdge(State& s,const r97_melee::VisualPhase& phase,bool defense,bool opening,Time now,Time us){
    const auto& b=s.body;
    const Map m{phase.enemyActor,b.key.id,0,b.key.spawner,b.scope,b.generation,b.key.occurrence,b.peer,b.handle};
    const auto window=WindowSource(b,m,now,defense?DefenseOwner:VisualOwner,phase,defense);
    if(opening){
        if(!s.timed.pair.held||!SameWriter(s.pairOwner,window))NewPair(s);
        return;
    }
    if(!WindowOwner(s.pairOwner)||s.pairOwner.defending!=defense||s.pairOwner.action!=phase.episode)return;
    // Losing the visual query alone cannot end a verified physical pair.
    if(window.verified&&SameWriter(s.pairOwner,window))return;
    Release(s,us);
}
template<class Apply>
void WithPairBody(Time scope,PairTarget t,pair_direction::Binding binding,Apply apply){
    if(!Enabled()||!t)return;
    const auto v=book.TrialView(t.spawner,t.occurrence);
    if(!v.key||v.slot>=slots.size()||v.key.id!=t.guestId||v.peerId!=t.hostId)return;
    auto& s=slots[v.slot];std::lock_guard guard(s.mutex);
    const auto& b=s.body;
    if(b.dog||b.scope!=scope||b.key!=v.key||b.peer!=t.hostId||b.generation!=binding.generation||
       (binding.handle&&binding.handle!=b.handle)||(binding.book&&binding.book!=b.key.book))return;
    apply(s);
}
// The hit observer can see the next pair before the visual poll. Its own
// counter can also restart during one uninterrupted controller or window.
inline void LocalEdge(State& s,const guest_combat::Fight& fight){
    const auto& a=s.pairOwner;
    if(s.timed.pair.held&&!a.otherPlayer&&a.defending!=fight.offensive){
        if(a.verified){
            const auto& b=s.body;
            const auto live=pair_direction::channel.Current(b.scope).proposal;
            const Map m{a.actors.enemy,b.key.id,0,b.key.spawner,b.scope,b.generation,b.key.occurrence,b.peer,b.handle};
            if(live.Matches(m,b.key.book,fight.at)&&live.number==a.claim&&live.actors.SamePair(a.actors)&&
               live.actors.playerId==fight.local.id&&live.actors.playerGeneration==fight.local.handle.generation&&
               live.actors.move==fight.move&&live.actors.playerAction==a.actors.playerAction&&
               live.actors.enemyAction==a.actors.enemyAction)return;
        }
        if(a.actors.playerId==fight.local.id&&a.actors.playerGeneration==fight.local.handle.generation&&
           a.actors.move==fight.move)return;
        if(ControllerOwner(a)&&!a.verified&&a.move==fight.move)return;
    }
    NewPair(s);
}
inline void LocalFight(Time scope,const guest_combat::Fight& f){
    WithPairBody(scope,{f.key.spawner,f.key.occurrence,f.victim.id,f.hostId},
        {f.victim.handle.slot,f.victim.handle.generation,f.key.book},[&](State& s){LocalEdge(s,f);});
}
inline void LeaseChanged(const bystander::Lease& lease,bool opening){
    const auto& t=lease.stage.target;
    if(!opening)enemy_motion::journal.PairEdge(lease.enemyId,lease.infectedHandle.slot,lease.infectedHandle.generation,
        OrdinaryFrame(),enemy_animation::Micros(),"bystander release",bystander::WriterName(lease.writer),
        lease.action,lease.enemyMove,lease.enemyId==t.host?t.guest:t.host,t.spawner,t.occurrence,lease.infected);
    WithPairBody(lease.scope,{t.spawner,t.occurrence,t.guest,t.host},
        {lease.infectedHandle.slot,lease.infectedHandle.generation,0},[&](State& s){
            if(opening)NewPair(s);
            else if(s.pairOwner.writer==ByEnemy&&s.pairOwner.action==lease.action)Release(s,enemy_animation::Micros());
        });
}
inline void JointPair(const paired_melee::Local& local){
    const auto& t=local.pair;
    WithPairBody(local.version,{t.spawner,t.ordinal,t.guestId,t.hostId},{0,local.generation,0},NewPair);
}
inline void TraceWindowExit(const r97_melee::VisualPhase& p,const char* writer){
    enemy_motion::journal.PairEdge(p.host?p.hostId:p.guestId,0,p.enemyGeneration,OrdinaryFrame(),enemy_animation::Micros(),
        "window release",writer,p.episode,p.name,p.host?p.guestId:p.hostId,p.spawner,p.ordinal,p.enemyActor);
}
inline void PhaseChanged(const r97_melee::VisualPhase& p,bool defense,bool opening){
    WithPairBody(p.scope,{p.spawner,p.ordinal,p.guestId,p.hostId},{0,p.enemyGeneration,0},[&](State& s){
        WindowEdge(s,p,defense,opening,GetTickCount64(),enemy_animation::Micros());
    });
}
// Only one physical guest can occupy the local seat. Its controller may
// identify the target before either the visual poll or the role tracks do.
struct NativeTarget {
    Time scope{};
    PairTarget target{};
    pair_direction::Binding binding{};
    PairWriter writer{};
};
inline std::atomic<NativeTarget> nativeTarget{};
template<class Visit>
void PhysicalEdges(Time scope,const pair_direction::Source& prior,const pair_direction::Observation& sample,Time now,Visit visit){
    using pair_direction::Read;
    if(sample.state==Read::Unknown)return;
    const auto& seat=prior.seat;
    const bool start=sample.state==Read::Paired;
    if(start&&seat.claim.Life()==sample.target&&seat.binding==sample.binding&&prior.actors.SamePair(sample.actors)&&
       prior.actors.playerAction==sample.actors.playerAction&&prior.actors.enemyAction==sample.actors.enemyAction)return;
    if(seat.binding)visit(seat.claim.Life(),seat.binding,false,nullptr);
    else if(!start){
        r97_melee::VisualPhase p{};
        if(r97_melee::visual.Any()&&r97_melee::visual.Read(false,scope,now,p))
            visit(PairTarget{p.spawner,p.ordinal,p.guestId,p.hostId},pair_direction::Binding{0,p.enemyGeneration,0},false,nullptr);
        auto last=nativeTarget.load();
        if(last.scope==scope&&last.binding&&nativeTarget.compare_exchange_strong(last,{}))
            visit(last.target,last.binding,false,&last.writer);
    }
    if(start)visit(sample.target,sample.binding,true,nullptr);
}
inline void PhysicalEdge(State& s,bool starting,Time us,const pair_direction::Performers& actors,const PairWriter* native){
    const auto& old=s.pairOwner;
    if(starting){
        if(s.timed.pair.held&&!old.defending&&!old.otherPlayer){
            if(ControllerOwner(old)&&actors.Controls({old.instance,old.generation}))return;
            if(WindowOwner(old)&&actors.SamePair(old.actors)&&actors.move==old.actors.move)return;
        }
        NewPair(s);return;
    }
    if(native&&(!ControllerOwner(old)||Writer(old)!=*native))return;
    if(s.timed.pair.held&&!old.defending&&!old.otherPlayer&&
       (ControllerOwner(old)||WindowOwner(old)||old.writer==Directing)){
        Release(s,us);s.timed.pair.physicalExit=true;
    }
}
inline void PhysicalSample(Time scope,const pair_direction::Source& prior,const pair_direction::Observation& sample,Time now){
    PhysicalEdges(scope,prior,sample,now,[&](PairTarget t,pair_direction::Binding binding,bool start,const PairWriter* native){
        WithPairBody(scope,t,binding,[&](State& s){PhysicalEdge(s,start,enemy_animation::Micros(),sample.actors,native);});
    });
}
inline void PairFrame(State& s,PairSource source){
    const auto& old=s.pairOwner;
    auto& pair=s.timed.pair;
    if(pair.physicalExit&&WindowOwner(source)&&!source.defending&&
       (old.writer==Directing||(WindowOwner(old)&&old.action==source.action)))
        return; // The outgoing window may still be protecting the same root.
    const auto incoming=Writer(source);
    const auto& drawn=pair.displayed;
    const bool differentSlot=drawn.frame&&drawn.source.kind==PairWriter::Controller&&
        ControllerOwner(source)&&drawn.source!=incoming;
    if(!pair.held||differentSlot||!SameWriter(old,source))NewPair(s);
    // The first authority is stable only across verified aliases. Retain the
    // exact selected source independently so a later draw records its slot.
    source.authority=pair.held?old.authority:incoming;
    if(ControllerOwner(source)&&!source.otherPlayer&&!s.body.human&&s.body.scope&&s.body.handle&&
       (!pair.held||!ControllerOwner(old)||Writer(old)!=incoming)){
        const auto& b=s.body;
        nativeTarget.store({b.scope,{b.key.spawner,b.key.occurrence,b.key.id,b.peer},
                            {b.handle,b.generation,b.key.book},incoming});
    }
    s.timed.BeginPair(source.authority);pair.selected=incoming;s.pairOwner=source;
}
inline Owner Inspect(const Body& b,const Map& m,std::uint64_t now,bool* ordinaryTiming=nullptr,bool* terminal=nullptr,PairSource* source=nullptr,bool* timingUnknown=nullptr){
    const auto protect=[&](const char* reason,Time action=0,Time generation=0){
        if(source)*source={reason,action,generation};
        return Owner::Signed;
    };
    const auto route=channel.Raw();
    if(!m.actor||!worldActive||!native_join::shared.actorAllowed||!Enabled()||!enemy_animation::nativeCommands||
       route.host||!route.Fresh(now)||route.hostBoot!=b.hostBoot||route.joinBoot!=b.guestBoot||route.run!=b.key.run||
       route.encounter!=b.key.encounter||!(channel.PeerCapabilities()&nr_enemy::CapAuthority)||
       bodies[b.slot].load()!=b||Resolve(b)!=m)return Owner::Identity;
    if(Chained(b))return Owner::Attached;
    const auto view=book.TrialAt(b.slot);
    if(!Matches(b,view))return Owner::Identity;
    if(terminal)*terminal=DeathHandoff(b,view);
    const auto life=b.dog?(dog::Live(b.dog,m.actor)?enemy_death::Life::Alive:enemy_death::Life::Unknown):
        enemy_death::retail::ReadBound(enemy_animation::game,m.actor,m.id,m.generation);
    if(life!=enemy_death::Life::Alive)return life==enemy_death::Life::Dead?Owner::Dead:Owner::Unknown;
    const auto physics=ReadPuppetPhysics(m.actor);
    if(!physics)return Owner::Unknown;
    if(physics->motion==standalone::retail::motion_writer::PhysicsDriven)return Owner::Physics;
    if(!b.human){
        const hostage::Life captiveLife{b.key.spawner,b.key.occurrence,b.peer,b.key.id};
        const auto holds=[&](const carry::Guard& g){return g.Matches(b.scope,captiveLife,b.key.book,b.handle,b.generation,now);};
        if(holds(carry::own.load())||holds(carry::other.load())||holds(carry::returning.load()))return protect("verified captive");
    }
    if(const auto owner=Observed(b,m,now,source))return *owner;
    if(const auto physical=readPhysicalAction.load())if(const auto pair=physical(m);pair.attached){
        if(source)*source=ControllerSource(b,m,now,nullptr,pair);
        return Owner::Attached;
    }
    if(!IndependentRootSpace(m.actor))return Owner::Space;
    if(b.dog&&(!enemy_animation::GuestControls(m)||r97_melee::Owns(m.scope,m.id,now)))return Owner::Attached;
    const auto reader=b.dog?dogController.load():controller.load();
    if(!reader)return Owner::Unknown;
    const auto native=reader(m.actor,m.id,m.generation);
    if(native.reason==enemy_motion::RootAuthority::Participant){
        if(source)*source=ControllerSource(b,m,now,ParticipantOwner,native);
        return Owner::Signed;
    }
    if(native.reason==enemy_motion::RootAuthority::Signed){
        if(source)*source={NativeSigned,native.slot?native.slot:native.move,native.generation,native.instance};
        return Owner::Signed;
    }
    if(native.Unknown())return Owner::Unknown;
    if(b.dog&&native.reason!=enemy_motion::RootAuthority::AI)return Owner::Attached;
    if(thrown_stun::guest.Holds({m.scope,m.actor,m.id,m.generation},OrdinaryFrame()))return Owner::Reaction;
    if(native.move&&r97_melee::RecordedInfectedReaction(native.move))return Owner::Reaction;
    Track t{};t.key=b.key;
    const auto stun=r15_awareness::channel.authority.ReadGuestState(route,m.scope,PuppetStunBinding(m,t),now);
    if(stun&&stun->stun==r20_awareness::Stun::Active)return Owner::Reaction;
    if(LegacyHuman(b)){
        Track track{};
        if(native.reason!=enemy_motion::RootAuthority::AI||!LookupTrack(m,now,track)||track.admission.Holding()||
           track.rosterSlot!=b.slot||!human_root::Free(m,track,now))return Owner::Attached;
        const auto lease=book.TryTrialAt(b.slot);
        const bool following=lease.key==track.key&&lease.following&&lease.peerId==m.peerId;
        if(HumanStanceAt(b.slot,m.actor,m.scope,m.id,m.generation,now,following)!=HumanStance::Free)return Owner::Attached;
        auto& s=slots[b.slot];std::lock_guard guard(s.mutex);
        const auto* latest=s.stream.Latest();
        if(s.body!=b||s.stance!=HumanStance::Free||!latest||Age(*latest,enemy_animation::Micros())>FreshUs)return Owner::Attached;
    }
    if(ordinaryTiming){
        // A live solo action also owns its existing timing. The stricter reader
        // detects a player's selected target before a physical attachment starts.
        *ordinaryTiming=native.reason==enemy_motion::RootAuthority::AI;
        if(b.human&&!LegacyHuman(b)){
            const auto strict=readRootController.load();
            if(!strict)return Owner::Unknown;
            const auto current=strict(m.actor,m.id,m.generation);
            if(current.Unknown())return Owner::Unknown;
            if(current.reason==enemy_motion::RootAuthority::Participant)return protect("strict human participant");
            *ordinaryTiming=true;
            return Owner::Ordinary;
        }
        if(*ordinaryTiming&&!b.dog&&Matched(b)){
            const auto inspect=readRootController.load();
            const auto strict=inspect?inspect(m.actor,m.id,m.generation):enemy_motion::RootAction{};
            if(timingUnknown)*timingUnknown=strict.Unknown()&&!(terminal&&*terminal);
            *ordinaryTiming=strict.reason==enemy_motion::RootAuthority::AI;
            if(b.human&&!*ordinaryTiming)return Owner::Attached;
        }
    }
    return Owner::Ordinary;
}
struct Stamp {Time frame{},us{};};
inline std::atomic<std::uint64_t> fallsHeld{};
inline std::atomic<Stamp> presentation{};
inline bool Acquired(Owner o){return o==Owner::Signed||o==Owner::Reaction||o==Owner::Attached||o==Owner::Physics;}
// The first native writer or animation job selects the clock for this render.
// An intervening owner change revokes that choice, including within a render.
inline Choice Select(State& s,Time frame,Owner owner,bool ordinary,Time present,Time us,bool terminal=false,const PairSource& source={},
                     unsigned dogCapture=0,Time arrived=0){
    if(s.body.dog){
        if(owner!=Owner::Ordinary||!ordinary||terminal){
            s.canine.Relinquish(us);s.stream.Reset(s.lastSequence);s.render={};return {};
        }
        return s.canine.Select(s.stream,frame,us,dogCapture,arrived);
    }
    const auto signedBy=source.writer;
    s.render.signedBy=owner==Owner::Signed?signedBy:nullptr;
    s.timed.CheckChannel(pair_direction::channel.Epoch());
    const bool pair=owner==Owner::Signed&&signedBy&&(signedBy==Directing?
        pair_direction::channel.MayOwn(s.body.key.id):!s.body.human&&(
        signedBy==ByEnemy||signedBy==PairedProtection||
        signedBy==GrabRoot||signedBy==VisualOwner||
        signedBy==DefenseOwner||signedBy==ParticipantOwner||
        signedBy==NativeSigned));
    const bool takesRoot=Acquired(owner)||(owner==Owner::Ordinary&&!ordinary);
    if(takesRoot||terminal||owner==Owner::Dead)s.returnWriter=nullptr;
    if(terminal||owner==Owner::Dead)s.released={};
    if(terminal||owner==Owner::Dead||owner==Owner::Physics){
        TraceExit(s,us);
        s.timed.DiscardPair();s.pairOwner={};
    }else if(pair||(!s.body.human&&owner==Owner::Attached)){
        PairFrame(s,source);
    }else if(takesRoot||owner==Owner::Space){
        TraceExit(s,us);
        if(s.timed.pair.held||s.timed.pair.released||s.timed.handback.directed)s.timed.DiscardPair();
        s.pairOwner={};
    }else if(owner==Owner::Ordinary){
        Release(s,us);s.pairOwner={};
    }
    if(terminal&&owner==Owner::Ordinary){
        s.timed.locomotion.Clear();
        // Stock will take this body on death. Use the freshest verified endpoint,
        // even if a held living clip is still behind it on the matched clock.
        s.ordinaryTiming=s.timedFrame=false;
        const auto* last=s.stream.Latest();
        const auto choice=last&&Age(*last,us)<=FreshUs?s.stream.AtCapture(last->captured,us):Choice{};
        if(s.render.frame!=frame||s.render.owner!=owner||s.render.choice.upper.sequence!=choice.upper.sequence)++s.render.serial;
        s.render.frame=frame;s.render.owner=owner;s.render.choice=choice;
        return choice;
    }
    const bool matched=Matched(s.body);
    s.ordinaryTiming=ordinary&&owner==Owner::Ordinary;
    if(LegacyHuman(s.body)&&owner==Owner::Ordinary&&s.timed.protectedOwner&&!s.timed.pair.held&&!s.timed.pair.released){
        // Let the existing ordinary correction close a large separation. A free-mode
        // admission must start from the immediately preceding visible rig.
        const auto* latest=s.stream.Latest();
        if(!latest||!s.timed.handback.CanResume(frame,us,latest->pose))return {};
    }
    if(matched&&s.ordinaryTiming){
        if(s.render.frame!=frame||!s.timedFrame||s.render.owner!=owner){
            if(s.timed.protectedOwner&&!s.timed.pair.released&&!s.returnWriter&&s.timed.handback.drawFrame){
                s.returnWriter=s.displayedWriter;s.returnFrame=s.timed.handback.drawFrame;
            }
            s.render.choice=s.body.human?s.timed.Select(s.stream,frame,present,us,LegacyHuman(s.body)):
                s.timed.SelectLocomotion(s.stream,frame,present,us);
            s.render.frame=frame;s.render.owner=owner;++s.render.serial;s.timedFrame=true;
        }
        return s.render.choice;
    }
    if(matched){
        if(s.timedFrame){s.render.frame=0;s.timedFrame=false;}
        s.timed.OwnerTookOver(takesRoot&&!s.timed.pair.released);
    }
    return s.render.Select(s.stream,frame,owner,present,us);
}
inline Time PresentationTime(Time frame,Time us){
    const auto start=presentation.load();
    return start.frame==frame?(std::min)(us,start.us):us;
}
inline void ClipStored(Time scope,Time spawner,unsigned occurrence,Time id,Time peer,unsigned gen,Time binding,Time stream,std::uint32_t stamp){
    if(!Enabled())return;
    nr_enemy::View v{};
    if(!book.TryLocal(id,v)||!Eligible(v)||v.slot>=slots.size()||v.key.spawner!=spawner||v.key.occurrence!=occurrence||v.peerId!=peer)return;
    auto& s=slots[v.slot];std::lock_guard guard(s.mutex);
    if(Matched(s.body)&&s.body.scope==scope&&s.body.generation==gen&&Matches(s.body,v)&&s.motionEpoch==channel.MotionEpoch())
        s.timed.clock.Clip(binding,stream,stamp);
}
inline void Shown(Time scope,Time spawner,unsigned occurrence,Time id,Time peer,unsigned gen,Time frame,std::uint32_t stamp){
    nr_enemy::View v{};
    if(!Enabled()||!book.TryLocal(id,v)||!Eligible(v)||v.slot>=slots.size()||v.key.spawner!=spawner||v.key.occurrence!=occurrence||v.peerId!=peer)return;
    auto& s=slots[v.slot];std::lock_guard guard(s.mutex);
    if(!s.timedFrame||s.render.owner!=Owner::Ordinary||s.render.frame!=frame||s.lastDraw>=frame||
       s.body.scope!=scope||s.body.generation!=gen||!Matches(s.body,v)||s.motionEpoch!=channel.MotionEpoch())return;
    s.timed.CheckChannel(pair_direction::channel.Epoch());
    if(s.timed.Confirm(s.stream,s.render.choice,frame,stamp))++s.render.serial;
}
inline bool NativeHumanStage(std::uintptr_t actor,Time id,unsigned gen,bool requireOrdinary){
    Body b{};Map m{};
    if(!ForActor(actor,b,m)||!b.human||!m.actor||m.id!=id||m.generation!=gen)return requireOrdinary;
    bool ordinary{},terminal{};
    const auto owner=Inspect(b,m,GetTickCount64(),&ordinary,&terminal);
    if(requireOrdinary){
        if(!host_timing::humanAllStates.load())return true;
        auto& s=slots[b.slot];
        std::unique_lock lock(s.mutex,std::try_to_lock);
        if(!lock||s.body!=b||s.motionEpoch!=channel.MotionEpoch())return true;
        const auto* sample=s.stream.Latest();
        return !HumanHandoffPose(owner,ordinary,terminal,sample,enemy_animation::Micros());
    }
    return Acquired(owner)||owner==Owner::Dead||owner==Owner::Space;
}
inline Time ReplayClock(std::uintptr_t actor,Time id,unsigned gen,bool& projected){
    projected=false;
    Body b{};Map m{};
    if(!ForActor(actor,b,m)||!Matched(b)||!m.actor||m.id!=id||m.generation!=gen)return 0;
    PairSource signedBy{};
    bool ordinary=false,terminal=false;const auto owner=Inspect(b,m,GetTickCount64(),&ordinary,&terminal,&signedBy);
    const auto frame=OrdinaryFrame(),us=enemy_animation::Micros();
    if(!frame)return 0;
    auto& s=slots[b.slot];std::lock_guard lock(s.mutex);
    if(s.body!=b||s.motionEpoch!=channel.MotionEpoch())return 0;
    const auto choice=Select(s,frame,owner,ordinary,PresentationTime(frame,us),us,terminal,signedBy);
    if(!s.timedFrame||!choice.Ready())return 0;
    projected=!b.human && s.timed.locomotion.Projected();
    return static_cast<Time>(host_timing::Near(s.timed.clock.latest,choice.capture));
}
// The animation clock can select a position before any writer runs. Keep
// that selection independent of the seed until a real submission succeeds.
inline bool PrepareReturn(State& s,Choice& choice,Time us){
    auto& pair=s.timed.pair;
    if(!choice.Ready()||!pair.released)return false;
    if(us<*pair.released){choice={};return false;}
    if(!pair.Fresh(us)){
        if(pair.seed.frame)++s.timed.handback.missing;
        pair={};return false;
    }
    choice.pose=pair.seed.pose;return true;
}
inline void WrittenReturn(State& s,Time us){
    const auto seed=s.timed.pair.seed;
    if(!seed.frame)return;
    auto& h=s.timed.handback;
    h.drawFrame=seed.frame;h.drawUs=seed.us;h.origin=h.drawn=seed.pose;
    h.start=h.last=us;h.directed=h.active=true;++h.started;
    s.timed.pair={};s.render.choice.pose=seed.pose;
    s.returnWriter=seed.writer;s.returnFrame=seed.frame;
}
template<class Write> bool Drive(const Body& b,const Map& m,Site site,std::uint64_t now,Write write){
    if(b.dog||!m.actor||b.slot>=slots.size()||!root_write::Current(root_write::Writer::EnemyWorld,native_join::native::Resolve({m.handle,m.generation,0})==m.actor,m.actor))return false;
    const auto frame=OrdinaryFrame(),us=enemy_animation::Micros();if(!frame)return false;
    PairSource signedBy{};
    bool ordinary=false,terminal=false;const auto owner=Inspect(b,m,now,&ordinary,&terminal,&signedBy);auto& s=slots[b.slot];Choice selected{};
    unsigned generation{};Time birth{},selection{},spatialEpoch{};
    carry::Return before{};
    bool sampleRig{},returning{};
    {std::lock_guard lock(s.mutex);
     sampleRig=s.body==b&&(!s.rigAt||s.guestLook!=m.look||(us>s.rigAt&&us-s.rigAt>=1000000));
     if(sampleRig)s.rigAt=us;}
    const auto guestSkeleton=sampleRig?r97_commands::ReceiverSkeleton(m.actor):0u;
    {
        std::lock_guard guard(s.mutex);
        if(s.body!=b||s.motionEpoch!=channel.MotionEpoch())return false;
        s.guestLook=m.look;if(guestSkeleton)s.receiverSkeleton=guestSkeleton;
        const auto previous=s.render.choice.phase;
        selected=Select(s,frame,owner,ordinary,PresentationTime(frame,us),us,terminal,signedBy);
        if(selected.phase==Phase::Expired&&previous!=Phase::Expired)s.NoteReset(frame,State::Expired);
        s.chosenSource=selected.upper;selection=s.render.serial;before=s.released;
        if(s.timedFrame&&s.ordinaryTiming&&!terminal)returning=PrepareReturn(s,selected,us);
        generation=s.sourceGeneration;birth=s.boundAt;spatialEpoch=s.spatialEpoch;s.latestOwner=owner;
        if(Acquired(owner)&&!s.wasOwned){++s.yields;s.wasOwned=true;}
        if(owner==Owner::Ordinary&&s.wasOwned){++s.ends;s.wasOwned=false;s.awaitOrdinary=true;s.NoteReset(frame,State::Handback);}
    }
    if(!selected.Ready())return false;
    const auto current=[&]{
        if(OrdinaryFrame()!=frame||!root_write::Current(root_write::Writer::EnemyWorld,native_join::native::Resolve({m.handle,m.generation,0})==m.actor,m.actor))return false;
        PairSource liveSignedBy{};
        bool liveOrdinary=false,liveTerminal=false;const auto liveOwner=Inspect(b,m,GetTickCount64(),&liveOrdinary,&liveTerminal,&liveSignedBy);
        if(liveOwner!=Owner::Ordinary||liveTerminal!=terminal||(Matched(b)&&liveOrdinary!=ordinary)){
            std::lock_guard guard(s.mutex);
            if(s.body==b && s.render.frame==frame)Select(s,frame,liveOwner,liveOrdinary,us,us,liveTerminal,liveSignedBy);
            return false;
        }
        const bool held=!liveTerminal&&StockShield(m,b.human);
        std::lock_guard guard(s.mutex);
        if(s.body!=b||s.motionEpoch!=channel.MotionEpoch()||s.sourceGeneration!=generation||s.boundAt!=birth||s.render.frame!=frame||
           s.render.owner!=Owner::Ordinary||s.render.serial!=selection||s.spatialEpoch!=spatialEpoch||!s.stream.Latest())return false;
        // A physical hold can outlast the opening and any signed win. Leave
        // the clock running, but restart placement even after a missed sample.
        if(held){
            s.released.Restart();
            if(s.timed.pair.released){s.timed.DiscardPair();++s.render.serial;}
            return false;
        }
        if(returning&&(s.timed.pairEpoch!=pair_direction::channel.Epoch()||
                      !s.timed.pair.Fresh(enemy_animation::Micros())))return false;
        return s.released==before;
    };
    auto after=before;
    if(before.active||before.frame==frame){
        if(!current())return false;
        RootPose live{};
        if(!enemy_animation::ReadRoot(m.actor,live))return false;
        selected.pose=after.Next(frame,selected.pose,carry::Compact({live.position,live.rotation}));
    }
    const RootPose pose{{selected.pose.position[0],selected.pose.position[1],selected.pose.position[2],1.f},selected.pose.rotation};
    shield_trace::Ordinary request(b.human&&ordinary&&owner==Owner::Ordinary?m.actor:0);
    if(!ordinary_transition::SubmitHostRoot(m,frame,pose,current,write))return false;
    {
        std::lock_guard guard(s.mutex);
        // The native call completed before a concurrent retirement. Do not submit stock twice.
        if(s.body!=b)return true;
        if(s.awaitOrdinary||s.returnWriter||(returning&&s.spatialEpoch==spatialEpoch&&s.render.serial==selection))
            enemy_motion::journal.PairEdge(b.key.id,b.handle,b.generation,frame,enemy_animation::Micros(),"hand-back",
                SiteNames[static_cast<unsigned>(site)],s.timed.pair.owner.slot,0,b.peer,b.key.spawner,b.key.occurrence);
        if(returning&&s.spatialEpoch==spatialEpoch&&s.render.serial==selection)WrittenReturn(s,us);
        if(before.active&&s.released==before&&s.spatialEpoch==spatialEpoch)s.released=after;
        if(s.writtenFrame==frame&&s.lastSite==site)++s.duplicates;
        s.writtenFrame=frame;s.lastSite=site;s.lastSubmitted=selected.pose;s.lastSubmittedCapture=selected.capture;++s.written;
        if(s.awaitOrdinary){s.firstOrdinaryDraw=frame;s.awaitOrdinary=false;}
        if(s.returnWriter&&s.spatialEpoch==spatialEpoch&&s.render.serial==selection){
            s.handbacks[s.nextHandback++%s.handbacks.size()]={b.scope,b.key.id,s.returnFrame,frame,b.generation,++returnCount,
                s.returnWriter,SiteNames[static_cast<unsigned>(site)]};
            s.returnWriter=nullptr;
        }
        s.observedFrame=frame;s.observedWriter=SiteNames[static_cast<unsigned>(site)];
    }
    if(!b.human)infected_render::journal.Writer({m.scope,m.spawner,m.occurrence},frame,m.id,m.peerId,m.generation,"host stream",selected.pose.position);
    ordinary_transition::journal.Root(m,frame,SiteNames[static_cast<unsigned>(site)],
        0,ordinary_transition::Position(pose.position),{},selected.pose.position);
    return true;
}
inline void Offer(Time scope,Time spawner,unsigned occurrence,Time host,Time guest,Time wireNumber,bool owner,bool end){
    if(!Enabled())return;
    for(auto& cell:bodies){
        const auto b=cell.load();
        if(!b.handle||b.scope!=scope||b.key.spawner!=spawner||b.key.occurrence!=occurrence||b.peer!=host||b.key.id!=guest)continue;
        auto& s=slots[b.slot];std::lock_guard guard(s.mutex);
        if(s.body==b&&s.offerWires[owner]!=wireNumber){
            s.offerWires[owner]=wireNumber;
            if(end){s.lastEndWire=wireNumber;++s.signedEnds;}else ++s.offers;
        }
        return;
    }
}
inline void AnimationRefusal(Time scope,Time spawner,unsigned occurrence,Time id,unsigned gen,unsigned sender,unsigned receiver){
    if(!Enabled())return;
    for(auto& cell:bodies){
        const auto b=cell.load();
        if(!b.handle||b.scope!=scope||b.key.spawner!=spawner||b.key.occurrence!=occurrence||(id&&b.key.id!=id)||(gen&&gen!=b.generation))continue;
        auto& s=slots[b.slot];std::lock_guard lock(s.mutex);
        if(s.body==b){++s.refusals;s.refusedSender=sender;s.receiverSkeleton=receiver;}
        return;
    }
}
inline void Proposal(const Body& b,const RootPose& p){
    auto& s=slots[b.slot];std::lock_guard lock(s.mutex);
    if(s.body==b){s.proposalFrame=OrdinaryFrame();s.proposed={p.position[0],p.position[1],p.position[2]};s.proposedRotation=p.rotation;}
}
inline void ObservedWrite(const enemy_motion::WriterCall& w){
    if(w.actor.host)return;
    if(w.actor.kind!=enemy_motion::Human && w.actor.kind!=enemy_motion::Dog && w.firstFrame==w.lastFrame){
        const bool streamed=w.replaced && w.disposition && std::string_view(w.disposition)=="host body setter";
        infected_render::journal.Writer({scopeVersion.load(),w.actor.spawner,w.actor.occurrence},w.lastFrame,
            w.actor.guestId,w.actor.hostId,w.actor.generation,streamed?"host stream":w.replaced?w.disposition:w.site,w.after);
    }
    if(!Enabled())return;
    nr_enemy::View v{};
    if(!book.TryLocal(w.actor.guestId,v)||!v.key)return;
    auto& s=slots[v.slot];std::lock_guard lock(s.mutex);
    if(s.body.key!=v.key||s.body.generation!=w.actor.generation||s.body.handle!=w.actor.handle)return;
    s.observedFrame=w.lastFrame;s.observedWriter=w.replaced&&w.disposition?w.disposition:w.site;
    if(w.replaced&&boss_infected::Known(v.key.id))
        bossCensus.Observe(s.body.scope,{v.key.id,s.body.handle,s.body.generation},v.key.spawner,[&](boss_infected::Motion& m){
            if(!m.afterAt&&m.received&&wave_spawns::ValidPoint(w.before)&&wave_spawns::ValidPoint(w.after)){
                m.beforeAt=m.afterAt=GetTickCount64();m.before=w.before;m.after=w.after;
                m.owner=OwnerNames[static_cast<unsigned>(s.latestOwner)];
            }
        });
    if(w.stockProposal)s.proposed=*w.stockProposal;
    else if(w.submitted)s.proposed=*w.submitted;
}
inline void Draw(const nr_enemy::View& v,enemy_motion::Draw& d,const Pose* drawn=nullptr){
    if(!Enabled()||d.actor.host||!v.key||v.slot>=slots.size())return;
    auto& s=slots[v.slot];std::lock_guard lock(s.mutex);
    if(s.body.key!=v.key||s.body.generation!=d.actor.generation||(d.actor.handle&&s.body.handle!=d.actor.handle))return;
    const auto& sample=s.chosenSource;const auto frame=d.frame;
    const bool selected=s.render.frame==frame;
    const auto phase=selected?s.render.choice.phase:Phase::Missing;
    const auto owner=selected?s.render.owner:(d.alive?Owner::Identity:Owner::Dead);
    const bool wrote=s.writtenFrame==frame;
    const bool missing=d.alive&&!Acquired(owner)&&owner!=Owner::Physics&&(!wrote||!d.rig);
    const bool newDraw=frame>s.lastDraw;
    if(newDraw){
        s.missed+=s.lastDraw?frame-s.lastDraw-1:0;s.maxMissed=(std::max)(s.maxMissed,s.missed);
        if(missing){if(!s.outage)++s.requested;s.outage=true;++s.missed;}
        else {if(s.outage&&wrote){++s.reacquired;s.outage=false;s.NoteReset(frame,State::Reacquired);}s.missed=0;}
        s.maxMissed=(std::max)(s.maxMissed,s.missed);s.lastDraw=frame;
        if(owner==Owner::Ordinary)++s.phases[static_cast<unsigned>(phase)];
    }
    const auto age=sample.sequence?Age(sample,enemy_animation::Micros()):0;s.maxAge=(std::max)(s.maxAge,age);
    const char* writer=s.observedFrame==frame?s.observedWriter:wrote?SiteNames[static_cast<unsigned>(s.lastSite)]:"unobserved";
    d.hostRoot={OwnerNames[static_cast<unsigned>(owner)],writer,PhaseNames[static_cast<unsigned>(phase)],
        {sample.sequence,sample.captured,sample.received,age,s.maxAge,s.missed,s.maxMissed,s.requested,s.reacquired,
        s.offers,s.yields,s.ends,s.duplicates,s.refusals,s.sourceGeneration,s.look,s.guestLook,s.sourceSkeleton,
        s.receiverSkeleton,s.refusedSender,s.births,s.teleports,s.signedEnds,s.offerWires[1],s.offerWires[0],s.lastEndWire,s.firstOrdinaryDraw,selected?s.render.choice.lowerSequence:0,s.resetFrame==frame?s.resetMask:0},s.phases,s.proposed,s.lastSubmitted.position,
        s.proposedRotation,s.lastSubmitted.rotation,s.proposalFrame==frame,wrote};
    if(v.enrolledHandle&&boss_infected::Known(v.key.id))
        bossCensus.Observe(s.body.scope,{v.key.id,s.body.handle,s.body.generation},v.key.spawner,[&](boss_infected::Motion& m){
            if(!m.afterAt)m.owner=OwnerNames[static_cast<unsigned>(owner)];
            if(!d.body||!wave_spawns::ValidPoint(*d.body))return;
            if(!m.beforeAt&&!wrote){m.beforeAt=GetTickCount64();m.before=*d.body;}
            if(wrote&&m.received&&!m.afterAt){m.afterAt=GetTickCount64();m.after=*d.body;}
        });
    if(owner==Owner::Signed)d.hostRoot.signedBy=s.render.signedBy;
    auto& metrics=d.hostRoot.timing;auto& blend=s.timed.handback;
    metrics.matched=Matched(s.body);
    if(!d.alive){TraceExit(s,d.us);s.timed.DiscardPair();s.pairOwner={};s.returnWriter=nullptr;++s.render.serial;}
    const bool pairDraw=selected&&(owner==Owner::Signed||owner==Owner::Attached)&&s.timed.pair.held;
    if(!newDraw&&d.alive&&d.visible&&drawn&&pairDraw)
        s.timed.pair.Draw(frame,d.us,*drawn,writer);
    if(newDraw){
        const bool ordinary=selected&&s.ordinaryTiming;
        if(d.alive&&d.visible&&drawn&&nr_enemy::Valid(*drawn)){
            if(ordinary&&wrote&&s.afterProtectedDraw&&blend.drawFrame+1==frame)
                metrics.step=host_timing::Distance(blend.drawn,*drawn);
            if(pairDraw||!s.timed.pair.held)s.timed.Draw(frame,d.us,*drawn,writer);
            s.displayedWriter=writer;
            if(ordinary){
                s.meter.Add({frame,d.us,drawn->position},metrics);
                s.feet.Read(d.actor.rigAddress,frame,drawn->position[1],metrics);
            }else{s.meter.next=0;s.feet.frame=0;}
        }else{s.meter.next=0;s.feet.frame=0;}
        s.afterProtectedDraw=Acquired(owner)||(selected&&owner==Owner::Ordinary&&!s.ordinaryTiming);
    }
    if(wrote&&selected&&s.ordinaryTiming&&drawn&&d.alive&&d.visible){
        metrics.body=s.lastSubmittedCapture;
        metrics.delay=s.timed.clock.DelayAt(d.us,*metrics.body);
        if(nr_enemy::Distance2(*drawn,s.lastSubmitted)<=.000001f&&host_timing::Angle(*drawn,s.lastSubmitted)<.01&&
           d.animation.drawn.sequence&&(d.animation.hostJobs||d.animation.heldJobs)&&d.animation.clock){
            metrics.animation=static_cast<std::uint32_t>(d.animation.clock);
            metrics.difference=static_cast<std::int32_t>(*metrics.body-*metrics.animation);
        }
    }
    metrics.moving=s.meter.moving;metrics.stalls=s.meter.stalls;
    metrics.started=blend.started;metrics.finished=blend.finished;metrics.cut=blend.cut;
    metrics.large=blend.large;metrics.missing=blend.missing;
}
#include "dog_root.inl"
inline bool Present(const Body& b,const Map& m,std::uint64_t now){
    return Drive(b,m,Site::Presenter,now,[&](const RootPose& pose,const auto& current){return SetFrameLocator(m,pose,current);});
}
inline void Frame(std::uint64_t now){
    presentation.store({OrdinaryFrame(),enemy_animation::Micros()});
    for(auto& cell:bodies){
        const auto b=cell.load();
        const auto m=Resolve(b);
        if(!m)continue;
        if(!b.dog)Present(b,*m,now);
        else if(DogFollow(b,*m,OrdinaryFrame()))++dog::followed;
        nr_enemy::View v{};
        if(book.TryLocal(b.key.id,v)&&v.key==b.key&&Eligible(v)&&fall_guard::Keep(base,m->actor,
            [](std::uintptr_t at,auto& value){return nr_enemy::Read(at,value);},
            [](std::uintptr_t at,float value){return native_join::native::Write(at,value);}))++fallsHeld;
    }
}
}
