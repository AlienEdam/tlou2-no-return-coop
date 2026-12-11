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
struct EncounterKey {Id host{},guest{},seq{};bool operator==(const EncounterKey&)const=default;};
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
public:
    void Network(EncounterKey key,bool host,bool localCap,bool peerCap,const char* admission,
                 const ExchangeEvidence& exchange,Settings applied,Id expiry,Id now){
        std::lock_guard g(lock_);
        if(!rows_.empty()){
            auto& prior=rows_.back();
            if(key.seq&&!prior.closed&&prior.key.seq==key.seq&&prior.localHost==host&&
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
        if(rows_.empty()||rows_.back().closed)return;
        auto& c=rows_.back().reads[static_cast<unsigned>(kind)];
        if(!c.reads){c.first=now;c.firstFactor=factor;}
        ++c.reads;c.last=now;c.factor=factor;c.input=input;c.result=result;
        if(factor!=1){c.lastScaled=now;c.scaledFactor=factor;c.scaledInput=input;c.scaledResult=result;}
    }
    void Json(std::ostream& out){
        std::deque<SettingsRecord> rows;Id dropped{};
        {std::lock_guard g(lock_);rows=rows_;dropped=dropped_;}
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
