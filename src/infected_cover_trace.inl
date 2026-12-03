// Included after the native infected participant checks. Only the encounter
// script samples the two world positions. Sampling never writes either actor.
struct CoverMeasurement {
    vr::SwingPositions bodies{};
    bool attached{},rosterDead{};
};
class CoverTrace {
    struct Watch {
        Proof proof{};
        Id token{},start{},next{},closed{};
        Id hostBoot{},guestBoot{};
        bool sawDeath{};
    };
    struct Row {
        Id hostBoot{},guestBoot{},hostId{},guestId{},spawner{},move{},episode{},start{},begin{},end{};
        unsigned run{},encounter{},book{},occurrence{},phase{},seat{};
        bool host{},attached{},rosterDead{},signedClosed{};
        std::array<float,3> enemy{},player{};
    };
    std::mutex mutex_;
    std::array<Watch,2> watches_{};
    std::array<Row,128> rows_{};
    std::array<std::atomic<Id>,2> due_{};
    Id token_{},total_{};
public:
    void Begin(const Proof& p,const vr::Move& m,const nr_enemy::Link& link,Id now){
        Id type{};
        if(!now||p.seat>1||p.kind!=Kind::Impact||p.scope==0||p.episode!=m.episode||p.phase!=m.phase.index||
           p.action.name!=m.name||m.ended||!r97_melee::ValidContactFrames(m)||
           p.pair.enemy.id!=(link.host?m.hostId:m.guestId)||p.pair.peer!=(link.host?m.guestId:m.hostId)||
           !p.impactDefinition||!mem::Read(p.impactDefinition+0x10,type)||type!=ContextualImpactKind)return;
        std::lock_guard guard(mutex_);
        auto& w=watches_[p.seat];
        if(w.token&&w.proof==p&&w.hostBoot==link.hostBoot&&w.guestBoot==link.joinBoot)return;
        w={p,++token_,now,now,0,link.hostBoot,link.joinBoot};
        due_[p.seat].store(now,std::memory_order_release);
    }
    void Advance(Id scope,unsigned seat,const vr::Move& m,const nr_enemy::Link& link,Id now){
        if(seat>1||!m.witnessedPair||!due_[seat].load(std::memory_order_acquire))return;
        std::lock_guard guard(mutex_);
        auto& w=watches_[seat];
        const auto& p=w.proof;
        if(!w.token||w.closed||p.scope!=scope||p.host!=link.host||w.hostBoot!=link.hostBoot||w.guestBoot!=link.joinBoot)return;
        const bool ended=m.ended&&m.episode==p.episode&&m.phase.index==p.phase&&m.name==p.action.name&&
            (link.host?m.hostId:m.guestId)==p.pair.enemy.id&&(link.host?m.guestId:m.hostId)==p.pair.peer;
        if(ended||m.episode>p.episode||(m.episode==p.episode&&m.phase.index>p.phase)){
            w.closed=now;w.next=now;due_[seat].store(now,std::memory_order_release);
        }
    }
    template<class Read>
    void Poll(const nr_enemy::Link& link,Id scope,Id now,Read read){
        for(unsigned seat=0;seat<2;++seat){
            const Id due=due_[seat].load(std::memory_order_acquire);
            if(!due||now<due)continue;
            Watch sample;
            {
                std::lock_guard guard(mutex_);
                auto& w=watches_[seat];
                if(!w.token||now<w.next)continue;
                const Id afterEnd=w.sawDeath?1500:350;
                if(w.proof.scope!=scope||w.hostBoot!=link.hostBoot||w.guestBoot!=link.joinBoot||
                   w.proof.host!=link.host||w.proof.pair.enemy.run!=link.run||w.proof.pair.enemy.encounter!=link.encounter||
                   now<w.start||now-w.start>4000||(w.closed&&now>=w.closed&&now-w.closed>afterEnd)){
                    w={};due_[seat].store(0,std::memory_order_release);continue;
                }
                sample=w;
                w.next=now+100;due_[seat].store(w.next,std::memory_order_release);
            }
            const auto m=read(sample.proof, !sample.closed);
            if(!m.bodies.begin||m.bodies.end<m.bodies.begin)continue;
            std::lock_guard guard(mutex_);
            auto& live=watches_[seat];
            if(live.token!=sample.token||live.closed!=sample.closed)continue;
            live.sawDeath|=m.rosterDead;
            const auto& p=sample.proof;
            const auto& k=p.pair.enemy;
            rows_[total_++%rows_.size()]={sample.hostBoot,sample.guestBoot,link.host?k.id:p.pair.peer,
                link.host?p.pair.peer:k.id,k.spawner,p.action.name,p.episode,sample.start,m.bodies.begin,m.bodies.end,
                k.run,k.encounter,k.book,k.occurrence,p.phase,seat,link.host,m.attached,m.rosterDead,
                sample.closed!=0,m.bodies.enemy,m.bodies.player};
        }
    }
    std::string Json(){
        decltype(rows_) rows;
        Id total{};
        {std::lock_guard guard(mutex_);rows=rows_;total=total_;}
        std::ostringstream out;
        out<<std::setprecision(9)<<"{\"total\":"<<total<<",\"rows\":[";
        const auto first=total>rows.size()?total-rows.size():0;
        for(Id i=first;i<total;++i){
            const auto& r=rows[i%rows.size()];
            if(i!=first)out<<',';
            out<<"{\"hostBoot\":"<<r.hostBoot<<",\"guestBoot\":"<<r.guestBoot<<",\"run\":"<<r.run
               <<",\"encounter\":"<<r.encounter<<",\"book\":"<<r.book<<",\"spawner\":"<<r.spawner
               <<",\"occurrence\":"<<r.occurrence<<",\"hostId\":"<<r.hostId<<",\"guestId\":"<<r.guestId
               <<",\"episode\":"<<r.episode<<",\"phase\":"<<r.phase<<",\"move\":"<<r.move
               <<",\"seat\":"<<r.seat<<",\"host\":"<<std::boolalpha<<r.host<<",\"selected\":"<<r.start
               <<",\"begin\":"<<r.begin<<",\"end\":"<<r.end<<",\"attachmentConfirmed\":"<<r.attached
               <<",\"rosterDead\":"<<r.rosterDead<<",\"signedClosed\":"<<r.signedClosed
               <<",\"enemy\":["<<r.enemy[0]<<','<<r.enemy[1]<<','<<r.enemy[2]<<"],\"player\":["
               <<r.player[0]<<','<<r.player[1]<<','<<r.player[2]<<"]}";
        }
        return out.str()+"]}";
    }
};
inline CoverTrace coverTrace;

template<class Lookup,class Position,class Clock>
CoverMeasurement MeasureCover(const nr_enemy::Link& link,const Proof& p,bool mayFollow,Lookup lookup,Position position,Clock clock){
    if(p.seat>1)return {};
    const auto& pair=p.pair;
    const auto player=mem::Player(p.seat),enemy=mem::Resolve(pair.defender.handle);
    if(!player||!enemy||player==enemy)return {};
    const auto bound=[&](const nr_enemy::View& view){
        return activeScope.load(std::memory_order_acquire)==p.scope&&p.scope==enemies::scopeVersion.load()&&
            enemies::worldActive.load()&&native_join::shared.actorAllowed.load()&&p.host==link.host&&
            view.key==pair.enemy&&view.peerId==pair.peer&&(view.paired||view.killed)&&!view.friendly&&
            view.key.run==link.run&&view.key.encounter==link.encounter&&
            mem::Player(p.seat)==player&&pair.attacker.Matches(player)&&pair.defender.Matches(enemy);
    };
    const auto initial=lookup();
    if(!bound(initial))return {};
    const bool attached=Attached(mem::game,p,enemy,mayFollow);
    const auto stable=[&]{
        const auto v=lookup();
        return bound(v)&&v.alive==initial.alive&&v.killed==initial.killed&&Attached(mem::game,p,enemy,mayFollow)==attached;
    };
    return {vr::MeasureBodies(link,p.seat,enemy,player,stable,position,clock),attached,initial.killed};
}
inline void SampleCover(const nr_enemy::Link& link,Id scope,Id now){
    coverTrace.Poll(link,scope,now,[&](const Proof& p,bool mayFollow){
        return MeasureCover(link,p,mayFollow,[&]{return enemies::book.TrialView(p.pair.enemy.spawner,p.pair.enemy.occurrence);},
                            enemies::PlayerPosition,GetTickCount64);
    });
}
