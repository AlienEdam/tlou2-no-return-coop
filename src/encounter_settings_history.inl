// Included inside encounter_scaling after Settings. Game-thread rule reads and the network
// pump contribute to the same bounded encounter history without retaining any network address.
struct PhaseSample {
    Id first{},last{},firstRules{},lastRules{};Settings firstValues{},values{};
    void Note(Id now,Settings s,Id rules){
        if(!first){first=now;firstRules=rules;firstValues=s;}
        last=now;lastRules=rules;values=s;
    }
};
struct ExchangeEvidence {
    std::array<PhaseSample,3> phases{};
    Settings hostValues{};bool hostKnown{};
};
enum class Consumer : unsigned {Capture,Assault,Rate,Cap,Clock,Boss,Holdout,Count};
inline constexpr std::array consumerNames{"captureGroup","assaultWave","huntedRate","huntedActiveCap","reinforcementTick","bossHealth","holdoutWave"};
struct Consumption {
    Id first{},last{},lastScaled{},reads{};
    double firstFactor{},factor{},input{},result{},scaledFactor{},scaledInput{},scaledResult{};
};
struct EncounterKey {Id host{},guest{},seq{},attempt{},sub{};bool operator==(const EncounterKey&)const=default;};
struct HoldoutGroup { Id tick{},authored{},factor{},planned{}; };
struct SettingsRecord {
    Id holdoutTarget{},appliedTarget{},targetTick{},groupCount{};
    std::array<HoldoutGroup,32> groups{};
    EncounterKey key{};bool localHost{},localCap{},peerCap{},everPaired{},closed{};
    bool sawLocalCap{},sawPeerCap{};
    Id began{},ended{},leaseBegin{},leaseLoss{},leaseUntil{};
    const char* link{"waiting"};
    ExchangeEvidence exchange{};
    Settings effective{},lastAgreement{};
    std::array<Consumption,static_cast<unsigned>(Consumer::Count)> reads{};
};
inline void WriteSettings(std::ostream& out,Settings s){
    out<<"{\"CaptureEnemies\":"<<s.capture<<",\"AssaultEnemiesPerWave\":"<<s.assault
       <<",\"HoldoutEnemiesPerWave\":"<<s.holdout
       <<",\"HuntedSpawnRate\":"<<s.rate<<",\"HuntedActiveEnemyCap\":"<<s.cap<<",\"BossHealth\":"<<s.boss<<'}';
}
class EncounterHistory {
    std::mutex lock_;
    std::deque<SettingsRecord> rows_;
    Id dropped_{};
    std::atomic<Id> holdoutMisses_{};
    std::array<boss_setup::Sample,32> setups_{};
    Id setupCount_{};
    std::array<boss_setup::Sample,2> decisions_{};
    void Attach(boss_setup::Sample& sample){
        if(sample.attached||!sample.key||rows_.empty()||rows_.back().closed)return;
        const auto& k=sample.key;
        if(rows_.back().key!=EncounterKey{k.host,k.guest,k.start,k.attempt,k.sub})return;
        sample.attached=true;
        if(sample.decided)ConsumeLocked(Consumer::Boss,sample.factor,double(sample.maximum),double(sample.afterMax),sample.tick);
    }
    void ConsumeLocked(Consumer kind,double factor,double input,double result,Id now){
        if(rows_.empty()||rows_.back().closed)return;
        auto& c=rows_.back().reads[static_cast<unsigned>(kind)];
        if(!c.reads){c.first=now;c.firstFactor=factor;}
        ++c.reads;c.last=now;c.factor=factor;c.input=input;c.result=result;
        if(factor!=1){c.lastScaled=now;c.scaledFactor=factor;c.scaledInput=input;c.scaledResult=result;}
    }
public:
    // Zero skips a repeated setter on this exact attempt. One runs stock.
    unsigned Setup(boss_setup::Sample s,boss_setup::Agreement agreement,bool active,unsigned courtFactor=0){
        std::lock_guard g(lock_);
        auto& decision_=decisions_[s.route==boss_rooms::Duo&&s.target==boss_rooms::duo[1].source];
        if(s.key&&s.key==decision_.key&&s.route==decision_.route&&s.target==decision_.target&&active&&
           s.slot==decision_.slot&&s.generation==decision_.generation){
            ++decision_.duplicates;
            for(auto& prior:setups_)if(prior.tick==decision_.tick&&prior.key==decision_.key&&prior.target==s.target)
                prior.duplicates=decision_.duplicates;
            return 0;
        }
        const auto result=boss_setup::Decide(s,agreement,active,courtFactor);
        if(s.decided)decision_=s;
        auto& saved=setups_[setupCount_++%setups_.size()];saved=s;Attach(saved);
        return result;
    }
    void ResetSetup(){std::lock_guard g(lock_);decisions_={};}
    bool Readback(boss_setup::Key key,Id route,Id target,Id maximum,Id hp,float a,float b,Id now){
        std::unique_lock g(lock_,std::defer_lock);
        if(route==boss_rooms::Court){if(!g.try_lock())return false;}
        else g.lock();
        for(Id i=0;i<setupCount_&&i<setups_.size();++i){
            auto& s=setups_[(setupCount_-1-i)%setups_.size()];
            if(s.key!=key||s.route!=route||s.target!=target||s.afterMax!=maximum||s.afterHp!=hp)continue;
            if(!s.readAt){
                s.readAt=now;s.validRead=std::isfinite(a)&&std::isfinite(b)&&a>0&&b>=0&&b<=a;
                if(s.validRead){s.observedMax=a;s.observedHp=b;}
            }
            break;
        }
        return true;
    }
    void Network(EncounterKey key,bool host,bool localCap,bool peerCap,const char* admission,
                 const ExchangeEvidence& exchange,Settings applied,Id expiry,Id now){
        std::lock_guard g(lock_);
        if(!rows_.empty()){
            auto& prior=rows_.back();
            if(key.seq&&!prior.closed&&prior.key.seq==key.seq&&prior.localHost==host&&prior.key.attempt==key.attempt&&prior.key.sub==key.sub&&
               (!key.host||key.host==prior.key.host)&&(!key.guest||key.guest==prior.key.guest))key=prior.key;
            if(prior.key!=key&&!prior.closed){
                prior.closed=true;prior.ended=now;
                if(!key.seq&&!expiry&&prior.leaseUntil){
                    prior.leaseLoss=(std::min)(now,prior.leaseUntil);prior.leaseUntil=0;prior.effective=applied;
                    prior.link=admission;prior.localCap=localCap;prior.peerCap=peerCap;
                }
            }
            if(!key.seq)return;
        }
        if(!key.seq)return;
        if(rows_.empty()||rows_.back().key!=key||rows_.back().closed){
            if(rows_.size()==32){rows_.pop_front();++dropped_;}
            auto& row=rows_.emplace_back();row.key=key;row.began=now;row.localHost=host;
            if(key.sub)for(auto& sample:setups_)Attach(sample);
        }
        auto& r=rows_.back();r.localCap=localCap;r.peerCap=peerCap;
        r.sawLocalCap|=localCap;r.sawPeerCap|=peerCap;r.link=admission;
        if(exchange.hostKnown){r.exchange.hostValues=exchange.hostValues;r.exchange.hostKnown=true;}
        for(unsigned i=0;i<exchange.phases.size();++i){
            const auto& sample=exchange.phases[i];if(!sample.last)continue;
            auto& kept=r.exchange.phases[i];if(!kept.first)kept=sample;
            kept.last=sample.last;kept.lastRules=sample.lastRules;kept.values=sample.values;
        }
        if(expiry){if(!r.leaseUntil)r.leaseBegin=now;r.lastAgreement=applied;r.everPaired=true;}
        else if(r.leaseUntil)r.leaseLoss=(std::min)(now,r.leaseUntil);
        r.leaseUntil=expiry;r.effective=applied;
    }
    void Holdout(Id target,HoldoutGroup group,Id now,Id applied=0){
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g||rows_.empty()||rows_.back().closed){++holdoutMisses_;return;}
        auto& record=rows_.back();
        if(group.tick)record.groups[record.groupCount++%record.groups.size()]=group;
        else{record.holdoutTarget=target;record.appliedTarget=applied;record.targetTick=now;}
    }
    void Consume(Consumer kind,double factor,double input,double result,Id now){
        std::lock_guard g(lock_);
        ConsumeLocked(kind,factor,input,result,now);
    }
    void Json(std::ostream& out){
        std::deque<SettingsRecord> rows;Id dropped{};
        decltype(setups_) samples;Id count{};
        {std::lock_guard g(lock_);rows=rows_;dropped=dropped_;samples=setups_;count=setupCount_;}
        out<<",\"bossRoutes\":[";
        bool firstRoute=true;
        for(const auto& room:boss_rooms::rooms)if(room.Setup()){
            const auto sub=room.sub;
            const auto& r=boss_setup::Route(sub);
            if(!firstRoute)out<<',';
            firstRoute=false;
            out<<"{\"sub\":"<<sub<<",\"resolved\":"<<r.resolved.load()<<",\"installed\":"<<r.installed.load()
               <<",\"refused\":"<<r.refused.load()<<"}";
        }
        out<<"],\"setupEntries\":"<<count<<",\"bossSetups\":[";
        const auto begin=count>samples.size()?count-samples.size():0;
        for(auto i=begin;i<count;++i){if(i!=begin)out<<',';boss_setup::Write(out,samples[i%samples.size()]);}
        out<<']';
        out<<",\"holdoutSampleMisses\":"<<holdoutMisses_.load()<<",\"historyDropped\":"<<dropped<<",\"encounters\":[";
        bool comma=false;
        for(const auto& r:rows){
            if(comma)out<<',';comma=true;
            out<<"{\"hostBoot\":"<<r.key.host<<",\"guestBoot\":"<<r.key.guest<<",\"encounterSeq\":"<<r.key.seq
               <<",\"localHost\":"<<r.localHost<<",\"localCapable\":"<<r.localCap<<",\"peerCapable\":"<<r.peerCap
               <<",\"sawLocalCapability\":"<<r.sawLocalCap<<",\"sawPeerCapability\":"<<r.sawPeerCap
               <<",\"admission\":\""<<r.link<<"\",\"beginTick\":"<<r.began<<",\"endTick\":"<<r.ended
               <<",\"configuredHost\":";
            if(r.exchange.hostKnown)WriteSettings(out,r.exchange.hostValues);else out<<"null";
            constexpr std::array phases{"offer","echo","confirmation"};
            for(unsigned i=0;i<phases.size();++i){
                const auto& p=r.exchange.phases[i];out<<",\""<<phases[i]<<"\":";
                if(!p.first){out<<"null";continue;}
                out<<"{\"firstTick\":"<<p.first<<",\"lastTick\":"<<p.last<<",\"firstRules\":"<<p.firstRules
                   <<",\"lastRules\":"<<p.lastRules<<",\"firstValues\":";WriteSettings(out,p.firstValues);out<<",\"values\":";
                WriteSettings(out,p.values);out<<'}';
            }
            out<<",\"leaseBegin\":"<<r.leaseBegin<<",\"leaseLoss\":"<<r.leaseLoss<<",\"leaseUntil\":"<<r.leaseUntil
               <<",\"lastAgreement\":";if(r.everPaired)WriteSettings(out,r.lastAgreement);else out<<"null";
            out<<",\"effective\":";WriteSettings(out,r.effective);
            if(r.targetTick||r.groupCount){
                out<<",\"holdoutPlan\":{\"setupKillTarget\":";
                if(r.targetTick)out<<r.holdoutTarget;else out<<"null";
                out<<",\"appliedKillTarget\":";
                if(r.targetTick)out<<r.appliedTarget;else out<<"null";
                out<<",\"targetTick\":"<<r.targetTick<<",\"totalGroups\":"<<r.groupCount<<",\"groups\":[";
                const Id first=r.groupCount>(Id)r.groups.size()?r.groupCount-r.groups.size():0;
                for(Id i=first;i<r.groupCount;++i){
                    const auto& group=r.groups[i%r.groups.size()];
                    if(i!=first)out<<',';
                    out<<"{\"tick\":"<<group.tick<<",\"authored\":"<<group.authored
                       <<",\"factor\":"<<group.factor<<",\"planned\":"<<group.planned<<'}';
                }
                out<<"]}";
            }
            out<<",\"consumed\":{";bool first=true;
            for(unsigned i=0;i<r.reads.size();++i){
                const auto& c=r.reads[i];if(!c.reads)continue;
                if(!first)out<<',';first=false;
                out<<'"'<<consumerNames[i]<<"\":{\"reads\":"<<c.reads<<",\"firstTick\":"<<c.first<<",\"firstFactor\":"<<c.firstFactor
                   <<",\"lastTick\":"<<c.last<<",\"factor\":"<<c.factor<<",\"input\":"<<c.input<<",\"result\":"<<c.result
                   <<",\"lastScaledTick\":"<<c.lastScaled<<",\"scaledFactor\":"<<c.scaledFactor
                   <<",\"scaledInput\":"<<c.scaledInput<<",\"scaledResult\":"<<c.scaledResult<<'}';
            }
            out<<"}}";
        }
        out<<']';
    }
};
inline EncounterHistory history;
