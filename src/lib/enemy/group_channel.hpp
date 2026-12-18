#pragma once
// Included by wire.hpp after Packet/Signer. Stable per-enemy slots prevent a
// different enemy's packet from replacing or refreshing another enemy's state.
class Channel {
    friend struct CameraReadFixture;
    struct Slot {Sample sample{};Clock at{};std::uint64_t serial{};};
    struct HitSlot {Hit hit{};Clock at{};};
    SRWLOCK lock_=SRWLOCK_INIT;Link link_{};
    std::array<Slot,128> outgoing_{},incoming_{};Clock peerAt_{};std::uint64_t offerSerial_{};
    // dev4. P1: its enemies' recent hits on P2's character, each sent in every pass for HitLifeMs.
    // P2: hits not yet applied, and the serials already taken, so a resent hit lands once.
    unsigned localCapabilities_{},peerCapabilities_{};bool peerOffered_{};
    std::atomic<std::uint64_t> motionEpoch_{1};
    std::atomic<Clock> humanRequestAt_{},matcherRequestAt_{},selectedRequestAt_{};
    Clock boundMotionAt_{},rootRequestAt_{};std::uint64_t rootRequestSerial_{};
    std::array<HitSlot,16> outHits_{};std::uint64_t hitSerial_{};unsigned outNext_{};
    std::array<Hit,32> inbox_{};unsigned inboxCount_{};std::uint64_t highestHit_{},seenHitBits_{};
    static bool SameEnemy(const Sample& a,const Sample& b){return a.spawner==b.spawner&&a.occurrence==b.occurrence;}
    static Slot* Find(std::array<Slot,128>& slots,const Sample& s){
        Slot* empty=nullptr;for(auto& slot:slots){if(slot.sample.spawner&&SameEnemy(slot.sample,s))return &slot;if(!slot.sample.spawner&&!empty)empty=&slot;}return empty;
    }
    void ClearHits(){outHits_={};outNext_=0;inbox_={};inboxCount_=0;highestHit_=seenHitBits_=0;peerCapabilities_=0;peerOffered_=false;boundMotionAt_=humanRequestAt_=matcherRequestAt_=selectedRequestAt_=rootRequestAt_=rootRequestSerial_=0;++motionEpoch_;}
public:
    std::atomic<std::uint64_t> received{},rejected{},sent{},captures{},capacityRejected{};
    // dev7: why packets were turned away, one count each (dev17 could only say how many).
    std::atomic<std::uint64_t> rejectForm{},rejectPeer{},rejectSession{},rejectLinkOff{},rejectLinkOld{},rejectRole{},rejectBoot{},rejectRun{},
        rejectEncounter{},rejectOfferOld{},rejectSample{};
    std::atomic<std::uint64_t> hitsQueued{},hitsQueueRefused{},hitsSent{},hitsReceived{},hitDuplicates{},hitInboxFull{};
    std::atomic<std::uint64_t> acceptedBoundMotion{},acceptedHumanMotion{};
    void LinkState(Link link){AcquireSRWLockExclusive(&lock_);if(!link.Same(link_)){outgoing_={};incoming_={};peerAt_=offerSerial_=0;ClearHits();}
        else if(link_.connected!=link.connected||link_.enabled!=link.enabled||link_.host!=link.host){
            boundMotionAt_=humanRequestAt_=matcherRequestAt_=selectedRequestAt_=rootRequestAt_=rootRequestSerial_=0;++motionEpoch_;
        }
        link_=link;ReleaseSRWLockExclusive(&lock_);}
    // dev5: a pairing change (join code) forgets everything about the old friend, even if the boot pair were reused:
    // enemy slots, queued and received hits, offers and peer capabilities. Counters are kept for the status file.
    void Reset(){AcquireSRWLockExclusive(&lock_);outgoing_={};incoming_={};peerAt_=offerSerial_=0;ClearHits();link_={};ReleaseSRWLockExclusive(&lock_);}
    Link TryContext(Clock now,bool* busy=nullptr){
        const bool acquired=TryAcquireSRWLockShared(&lock_)!=0;
        if(busy)*busy=!acquired;
        if(!acquired)return {};
        auto v=link_;v.connected&=peerAt_&&now&&::standalone::LocalObservationAge(now,peerAt_)<=PeerFreshMs;
        ReleaseSRWLockShared(&lock_);return v;
    }
    Link Context(Clock now){AcquireSRWLockShared(&lock_);auto v=link_;v.connected&=peerAt_&&now&&::standalone::LocalObservationAge(now,peerAt_)<=PeerFreshMs;ReleaseSRWLockShared(&lock_);return v;}
    // dev10: the link as set by the network thread, for enemy pose datagrams.
    Link Raw(){AcquireSRWLockShared(&lock_);const auto v=link_;ReleaseSRWLockShared(&lock_);return v;}
    void SetCapabilities(unsigned capabilities){AcquireSRWLockExclusive(&lock_);localCapabilities_=capabilities&CapKnown;ReleaseSRWLockExclusive(&lock_);}
    // What the other PC last offered for this link; nothing until it has offered.
    unsigned PeerCapabilities(){AcquireSRWLockShared(&lock_);const auto v=peerOffered_?peerCapabilities_:0u;ReleaseSRWLockShared(&lock_);return v;}
    std::uint64_t MotionEpoch()const{return motionEpoch_.load(std::memory_order_relaxed);}
    bool HasBoundMotion(Clock now,Clock maxAge){
        AcquireSRWLockShared(&lock_);
        const bool fresh=!link_.host&&link_.Fresh(now)&&boundMotionAt_&&now>=boundMotionAt_&&now-boundMotionAt_<=maxAge;
        ReleaseSRWLockShared(&lock_);return fresh;
    }
    bool WantsHumanMotion(Clock now){
        const auto at=humanRequestAt_.load(std::memory_order_relaxed);
        return at&&now>=at&&now-at<=PeerFreshMs;
    }
    bool WantsMatcher(Clock now)const{
        const auto at=matcherRequestAt_.load(std::memory_order_relaxed);
        return at&&now>=at&&now-at<=PeerFreshMs;
    }
    bool WantsSelected(Clock now)const{
        const auto at=selectedRequestAt_.load(std::memory_order_relaxed);
        return at&&now>=at&&now-at<=PeerFreshMs;
    }
    bool WantsBoundMotion(Clock now){
        AcquireSRWLockShared(&lock_);
        const bool wanted=link_.host&&rootRequestAt_&&now>=rootRequestAt_&&now-rootRequestAt_<=PeerFreshMs;
        ReleaseSRWLockShared(&lock_);return wanted;
    }
    void Capture(const Sample& sample,Clock at){if(!TryAcquireSRWLockExclusive(&lock_))return;
        if(Valid(sample)&&Fits(sample,link_)){
            if(auto* slot=Find(outgoing_,sample)){
                if(slot->sample.sequence<sample.sequence){
                    auto next=sample;const auto& prior=slot->sample;
                    // A normal pre-root job can arrive between the final-joint job and the network worker.
                    // Carry its signed attachment at its original time so repeated packets never renew it.
                    if(!next.attack.episode&&next.poseReady&&prior.attack.episode&&next.look==prior.look&&
                       next.capturedUs-prior.attack.capturedUs<=AttackCarryUs)next.attack=prior.attack;
                    *slot={next,at};++captures;
                }
            }else ++capacityRejected;
        }
        ReleaseSRWLockExclusive(&lock_);}
    void ClearCapture(){if(TryAcquireSRWLockExclusive(&lock_)){outgoing_={};ReleaseSRWLockExclusive(&lock_);}}
    std::optional<Sample> IncomingAt(unsigned index){if(index>=incoming_.size())return {};
        AcquireSRWLockShared(&lock_);const auto s=incoming_[index].sample;ReleaseSRWLockShared(&lock_);return Valid(s)?std::optional{s}:std::nullopt;}
    std::optional<Sample> Incoming(){return IncomingAt(0);}
    std::optional<Sample> IncomingFor(std::uint64_t spawner,std::uint16_t occurrence){
        AcquireSRWLockShared(&lock_);std::optional<Sample> result;
        for(const auto& slot:incoming_)if(slot.sample.spawner==spawner&&slot.sample.occurrence==occurrence&&Valid(slot.sample)){result=slot.sample;break;}
        ReleaseSRWLockShared(&lock_);return result;
    }
    // Optional draw evidence must never wait for the network worker.
    std::optional<Sample> TryMotionEvidence(std::uint64_t spawner,std::uint16_t occurrence){
        if(!TryAcquireSRWLockShared(&lock_))return {};
        std::optional<Sample> result;
        for(const auto& slot:incoming_)if(slot.sample.spawner==spawner&&slot.sample.occurrence==occurrence){
            if(slot.sample.poseReady&&Fits(slot.sample,link_)&&Valid(slot.sample))result=slot.sample;
            break;
        }
        ReleaseSRWLockShared(&lock_);return result;
    }
    bool Receive(const Packet& p,Clock now){
        namespace m=standalone::infected_matcher;
        const bool trace=(MatcherRequest(p.kind)||p.kind==Kind::MatcherMotion)&&m::enabled.load(std::memory_order_relaxed);
        Packet checked;if(!Decode(Encode(p),checked)){++rejected;++rejectForm;return false;}
        AcquireSRWLockExclusive(&lock_);
        bool accepted=link_.enabled&&link_.connected&&now>=link_.at&&now-link_.at<=LinkFreshMs&&p.host!=link_.host
            &&p.hostBoot==link_.hostBoot&&p.joinBoot==link_.joinBoot&&p.run==link_.run&&p.encounter==link_.encounter;
        if(!accepted){
            auto& why=!link_.enabled||!link_.connected?rejectLinkOff:now<link_.at||now-link_.at>LinkFreshMs?rejectLinkOld:p.host==link_.host?rejectRole
                :p.hostBoot!=link_.hostBoot||p.joinBoot!=link_.joinBoot?rejectBoot:p.run!=link_.run?rejectRun:rejectEncounter;
            ++why;
            if(trace)m::Note(!link_.enabled||!link_.connected?m::Step::WireBadLink:
                now<link_.at||now-link_.at>LinkFreshMs?m::Step::WireStaleLink:p.host==link_.host?m::Step::WireWrongRole:
                p.hostBoot!=link_.hostBoot||p.joinBoot!=link_.joinBoot?m::Step::WireWrongBoot:m::Step::WireWrongRoom);
        }
        bool duplicate=false;
        if(accepted&&p.kind==Kind::Offer){accepted=p.serial>offerSerial_;if(!accepted)++rejectOfferOld;if(accepted){offerSerial_=p.serial;peerCapabilities_=p.capabilities;peerOffered_=true;}}
        else if(accepted&&(p.kind==Kind::RootInterest||p.kind==Kind::HumanRootInterest||MatcherRequest(p.kind))){
            accepted=link_.host&&!p.host&&p.serial>rootRequestSerial_;
            if(trace&&!accepted)m::Note(m::Step::WireOldInterest);
            if(accepted){
                if(p.kind==Kind::HumanRootInterest)humanRequestAt_=now;
                if(MatcherRequest(p.kind))matcherRequestAt_=now;
                if(p.kind==Kind::MatcherStateInterest)selectedRequestAt_=now;
                rootRequestAt_=now;rootRequestSerial_=p.serial;
            }
        }
        else if(accepted&&p.kind==Kind::Hit){
            // A resent hit is not news: it neither renews the peer nor lands twice.
            const auto serial=p.hit.serial;
            if(serial<=highestHit_){
                const auto age=highestHit_-serial;
                duplicate=age>=64||(seenHitBits_&(1ULL<<age))!=0;
            }
            accepted=!duplicate;
            if(accepted){
                if(inboxCount_<inbox_.size()){
                    if(serial>highestHit_){const auto shift=serial-highestHit_;seenHitBits_=shift>=64?0:seenHitBits_<<shift;highestHit_=serial;}
                    seenHitBits_|=1ULL<<(highestHit_-serial);
                    inbox_[inboxCount_]=checked.hit;inbox_[inboxCount_].received=now;++inboxCount_;++hitsReceived;
                }else{accepted=false;++hitInboxFull;}
            }
        }
        else if(accepted){
            auto* slot=Find(incoming_,p.sample);accepted=slot&&p.serial>slot->serial&&p.sample.sequence>slot->sample.sequence&&p.sample.age<=SampleFreshMs;
            if(!accepted){++rejectSample;if(trace)m::Note(!slot?m::Step::WireNoSlot:
                p.sample.age>SampleFreshMs?m::Step::WireStaleMotion:m::Step::WireOldMotion);}
            if(accepted){
                const auto& prior=slot->sample;
                auto next=p.sample;
                const bool sameLook=prior.lookSinceSequence&&next.look==prior.look;
                next.lookSinceSequence=sameLook?prior.lookSinceSequence:next.sequence;
                next.lookSinceUs=sameLook?prior.lookSinceUs:(next.attack.episode?next.attack.capturedUs:next.capturedUs);
                next.received=now;slot->sample=next;slot->at=now;slot->serial=p.serial;
                if(Bound(p.kind)){
                    ++acceptedBoundMotion;
                    if(p.kind==Kind::HumanMotion)++acceptedHumanMotion;
                    if(now>=next.age)boundMotionAt_=(std::max)(boundMotionAt_,now-next.age);
                }
            }else if(!slot)++capacityRejected;
        }
        // Duplicate/stale samples never renew either the entity or peer lease.
        if(accepted)peerAt_=now;ReleaseSRWLockExclusive(&lock_);
        if(accepted)++received;else if(duplicate)++hitDuplicates;else ++rejected;return accepted;
    }
    Packet Offer(std::uint64_t serial){AcquireSRWLockShared(&lock_);const auto l=link_;const auto capabilities=localCapabilities_;ReleaseSRWLockShared(&lock_);
        Packet p{Kind::Offer,l.host,l.hostBoot,l.joinBoot,serial,l.run,l.encounter,{}};p.capabilities=capabilities;return p;}
    unsigned TakeMotion(std::array<Sample,128>& out,Clock now){
        unsigned count{};AcquireSRWLockExclusive(&lock_);
        if(link_.host&&link_.Fresh(now))for(auto& slot:outgoing_){
            if(!slot.at||now<slot.at||now-slot.at>SampleFreshMs||slot.serial==slot.sample.sequence||
               !slot.sample.poseReady||!Fits(slot.sample,link_))continue;
            out[count]=slot.sample;out[count++].age=static_cast<unsigned>(now-slot.at);slot.serial=slot.sample.sequence;
        }
        ReleaseSRWLockExclusive(&lock_);return count;
    }
    std::optional<Packet> OutgoingAt(unsigned index,std::uint64_t serial,Clock now){
        if(index>=outgoing_.size())return {};AcquireSRWLockShared(&lock_);const auto l=link_;auto slot=outgoing_[index];ReleaseSRWLockShared(&lock_);
        if(!l.host||!l.Fresh(now)||!slot.at||now<slot.at||now-slot.at>SampleFreshMs||!Valid(slot.sample)||!Fits(slot.sample,l))return {};
        const auto& sample=slot.sample;
        const auto kind=WantsBoundMotion(now)&&sample.sourceId&&sample.targetId&&sample.sourceGeneration?Kind::BoundMotion:Kind::Observation;
        if(!sample.look&&kind==Kind::Observation)return {};
        slot.sample.age=static_cast<unsigned>(now-slot.at);return Packet{kind,true,l.hostBoot,l.joinBoot,serial,l.run,l.encounter,slot.sample};
    }
    std::optional<Packet> Outgoing(std::uint64_t serial,Clock now){return OutgoingAt(0,serial,now);}
    // P1, script thread: one of its enemies hit P2's character here. Only while this link is live and P1 allows hits.
    bool QueueHit(std::uint64_t spawner,std::uint16_t occurrence,float amount,Clock now,bool grab=false,const Link* expected=nullptr,bool ranged=false,std::uint64_t* queuedSerial=nullptr,HitAttack attack={}){
        AcquireSRWLockExclusive(&lock_);Hit h;h.spawner=spawner;h.occurrence=occurrence;h.amount=amount;h.grab=grab;h.ranged=ranged;h.serial=hitSerial_+1;
        h.attack=attack;
        const bool ok=(!expected||expected->Same(link_))&&link_.host&&link_.Fresh(now)&&(localCapabilities_&CapHits)&&Valid(h);
        if(ok){hitSerial_=h.serial;outHits_[outNext_++%outHits_.size()]={h,now};}
        ReleaseSRWLockExclusive(&lock_);
        if(queuedSerial)*queuedSerial=ok?h.serial:0;
        if(ok)++hitsQueued;else ++hitsQueueRefused;return ok;
    }
    // P1, network thread: every hit younger than HitLifeMs, with its age, for this pass.
    template<class Emit> void OutgoingHits(Clock now,Emit&& emit){
        AcquireSRWLockShared(&lock_);const auto l=link_;const auto hits=outHits_;ReleaseSRWLockShared(&lock_);
        if(!l.host||!l.Fresh(now))return;
        for(const auto& slot:hits){
            if(!slot.at||now<slot.at||now-slot.at>HitLifeMs)continue;
            Packet p{Kind::Hit,true,l.hostBoot,l.joinBoot,0,l.run,l.encounter,{}};p.hit=slot.hit;p.hit.age=static_cast<unsigned>(now-slot.at);
            if(emit(p))++hitsSent;
        }
    }
    // P2, script thread: the hits waiting to be applied, oldest first.
    template<class Ready> unsigned DrainReadyHits(std::array<Hit,32>& out,unsigned maximum,Ready ready){
        AcquireSRWLockExclusive(&lock_);unsigned count{},keep{};
        for(unsigned i=0;i<inboxCount_;++i){
            if(count<maximum&&count<out.size()&&ready(inbox_[i]))out[count++]=inbox_[i];
            else inbox_[keep++]=inbox_[i];
        }
        inboxCount_=keep;ReleaseSRWLockExclusive(&lock_);return count;
    }
    unsigned DrainHits(std::array<Hit,32>& out,unsigned maximum=32){
        return DrainReadyHits(out,maximum,[](const Hit&){return true;});
    }
};
