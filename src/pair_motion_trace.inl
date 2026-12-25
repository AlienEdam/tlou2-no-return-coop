// Included inside enemy_motion. The motion journal serializes all state below.
// Writer and release rows are emitted immediately. The next visible draw completes
// their interval even across a batch swap. An invisible draw never supplies a pose.
inline bool SameMotionLife(const Actor& a,const Actor& b){
    return a.room==b.room&&a.host==b.host&&a.hostId==b.hostId&&a.guestId==b.guestId&&
        a.spawner==b.spawner&&a.occurrence==b.occurrence&&a.generation==b.generation&&
        a.handle==b.handle&&a.rigAddress==b.rigAddress&&a.kind==b.kind;
}
struct VisiblePose {
    Id frame{},us{};
    Point position{};
    std::optional<std::array<float,4>> rotation;
    const char* writer{};
    MotionPair pair{};
    const char* owner{};
    const char* signedBy{};
};
struct MotionLife {
    VisiblePose visible{};
    MotionPair pair{};
    Id firstPending{},lastPending{},release{},lastFrame{},lastUs{},writeFrame{},caller{};
    const char* writer{};
    Point landed{};
};
struct MotionEvent {
    Actor actor{};
    Id order{},frame{},us{};
    const char* event{};
    const char* writer{};
    const char* site{};
    Id caller{},began{},action{},move{},first{},last{};
    MotionPair prior{},next{};
    VisiblePose before{},after{};
    std::optional<Point> from,to;
    bool matrix{};
    static void Pair(std::ostream& out,const MotionPair& p){
        constexpr const char* owner[]{"unknown","free","host","guest"};
        out<<"{\"owner\":"<<std::quoted(owner[p.seat])<<",\"slot\":"<<p.slot<<",\"generation\":"<<p.generation
           <<",\"instance\":"<<p.instance<<",\"move\":"<<p.move<<",\"player\":"<<p.player
           <<",\"playerGeneration\":"<<p.playerGeneration<<",\"enemyFirst\":"<<p.enemyFirst<<'}';
    }
    static void Pose(std::ostream& out,const VisiblePose& p){
        if(!p.frame){out<<"null";return;}
        out<<"{\"frame\":"<<p.frame<<",\"us\":"<<p.us<<",\"position\":";WritePoint(out,p.position);
        out<<",\"rotation\":";
        if(p.rotation){
            const auto& q=*p.rotation;
            out<<'['<<q[0]<<','<<q[1]<<','<<q[2]<<','<<q[3]<<']';
        }else out<<"null";
        out<<",\"writer\":"<<std::quoted(p.writer?p.writer:"unobserved")<<",\"pair\":";Pair(out,p.pair);out<<'}';
    }
    // One compact row for the whole-session file. New columns go at the end.
    void WriteRow(std::ostream& out)const{
        const auto name=[&](const char* s){out<<',';if(s)out<<std::quoted(s);else out<<"null";};
        const auto point=[&](const Point* p){out<<',';if(p)WritePoint(out,*p);else out<<"null";};
        out<<'['<<order<<','<<std::quoted(event)<<','<<frame<<','<<us<<','<<actor.segment<<','
           <<actor.spawner<<','<<actor.occurrence<<','<<actor.hostId<<','<<actor.guestId<<','
           <<actor.generation<<','<<action<<','<<move;
        name(Kind(actor.kind));name(writer);name(site);out<<','<<caller;
        point(from?&*from:nullptr);point(to?&*to:nullptr);
        for(const auto* p:{&before,&after}){
            point(p->frame?&p->position:nullptr);name(p->writer);name(p->owner);name(p->signedBy);
        }
        out<<','<<unsigned(prior.seat)<<','<<unsigned(next.seat)<<','<<prior.move<<','<<next.move<<']';
    }
    void Write(std::ostream& out)const{
        out<<"{\"order\":"<<order<<",\"event\":"<<std::quoted(event)<<",\"room\":[";
        WriteRoom(out,actor.room);
        out<<"],\"segment\":"<<actor.segment<<",\"host\":"<<actor.host<<",\"family\":"<<std::quoted(Kind(actor.kind))
           <<",\"spawner\":"<<actor.spawner<<",\"occurrence\":"<<actor.occurrence<<",\"hostId\":"<<actor.hostId
           <<",\"guestId\":"<<actor.guestId<<",\"handle\":"<<actor.handle<<",\"generation\":"<<actor.generation
           <<",\"body\":"<<actor.bodyAddress<<",\"rig\":"<<actor.rigAddress<<",\"frame\":"<<frame<<",\"us\":"<<us
           <<",\"writer\":"<<std::quoted(writer?writer:"unobserved")<<",\"site\":"<<std::quoted(site?site:"")
           <<",\"callerRva\":"<<caller<<",\"matrix\":"<<matrix<<",\"beginUs\":"<<began
           <<",\"action\":"<<action<<",\"move\":"<<move<<",\"firstEvent\":"<<first<<",\"lastEvent\":"<<last;
        out<<",\"pairBefore\":";Pair(out,prior);out<<",\"pairAfter\":";Pair(out,next);
        out<<",\"writeBefore\":";if(from)WritePoint(out,*from);else out<<"null";
        out<<",\"writeAfter\":";if(to)WritePoint(out,*to);else out<<"null";
        out<<",\"visibleBefore\":";Pose(out,before);out<<",\"visibleAfter\":";Pose(out,after);out<<'}';
    }
};
inline void WriteMoves(std::ostream& out,Id batch,const std::vector<MotionEvent>& rows){
    out<<"{\"batch\":"<<batch<<",\"pairMotion\":[";
    for(std::size_t i=0;i<rows.size();++i){if(i)out<<',';rows[i].WriteRow(out);}
    out<<"]}\n";
}
struct MotionTrace {
    using Queue=std::vector<MotionEvent>;
    static constexpr unsigned Limit=4096;
    struct Summary {
        Id total{},drops{},jumps{},releases{},returns{},drawSteps{},closed{},missing{};
        std::array<MotionEvent,12> recent{};
    } summary;
    std::atomic<Id> busy{},unbound{};
    Id Push(Queue& rows,MotionLife& s,MotionEvent e,bool pending=true){
        e.order=++summary.total;
        if(rows.size()<Limit)rows.push_back(e);else ++summary.drops;
        summary.recent[(e.order-1)%summary.recent.size()]=e;
        if(pending){
            if(!s.firstPending)s.firstPending=e.order;
            s.lastPending=e.order;
        }
        return e.order;
    }
    void Edge(Queue& rows,MotionLife& s,const Actor& a,Id frame,Id us,const char* event,const char* writer,
              Id action,Id move,MotionPair live={}){
        MotionEvent e{a,0,frame,us,event,writer};
        e.action=action;e.move=move;e.before=s.visible;e.prior=s.pair;e.next=live;
        if(std::string_view(event)=="hand-back")++summary.returns;else ++summary.releases;
        Push(rows,s,e);
    }
    void Sample(Queue& rows,MotionLife& s,const Actor& a,Id frame,Id us,MotionPair next,const char* writer){
        if(next.seat==MotionPair::Unknown||us<s.lastUs)return;
        auto prior=s.pair;
        prior.move=next.move; // A new move name on the same allocation is not a release.
        if(s.pair.Paired()&&prior!=next){
            MotionEvent e{a,0,frame,us,"registered release",writer};
            e.before=s.visible;e.prior=s.pair;e.next=next;
            e.action=s.pair.instance;e.move=s.pair.move;
            s.release=Push(rows,s,e);++summary.releases;
        }
        if(next.Paired())s.release=0;
        s.pair=next;s.lastFrame=frame;s.lastUs=us;
    }
    void Written(Queue& rows,MotionLife& s,const WriterCall& w,float distance){
        const auto writer=w.replaced&&w.disposition?w.disposition:w.site;
        Sample(rows,s,w.actor,w.firstFrame,w.beginUs,w.pairBefore,writer);
        Sample(rows,s,w.actor,w.lastFrame,w.endUs,w.pairAfter,writer);
        if(distance>.001f){s.writer=writer;s.caller=w.callerRva;s.writeFrame=w.lastFrame;s.landed=w.after;}
        const bool returned=s.release&&w.pairAfter.seat==MotionPair::Free;
        if(!returned&&!(distance>1.f))return;
        MotionEvent e{w.actor,0,w.lastFrame,w.endUs,"write over 1 m",writer};
        e.site=w.site;e.caller=w.callerRva;e.began=w.beginUs;e.matrix=w.matrix;
        e.prior=w.pairBefore;e.next=w.pairAfter;e.from=w.before;e.to=w.after;
        if(s.visible.us<=w.beginUs)e.before=s.visible;
        if(distance>1.f){++summary.jumps;Push(rows,s,e);}
        if(returned){
            e.event="first free write";e.first=e.last=s.release;
            ++summary.returns;Push(rows,s,e);s.release=0;
        }
    }
    void Complete(Queue& rows,MotionLife& s,const Actor& a,Id frame,Id us,const VisiblePose& after,const char* event){
        if(!s.firstPending)return;
        MotionEvent e{a,0,frame,us,event,after.writer};
        e.first=s.firstPending;e.last=s.lastPending;
        e.before=s.visible;e.after=after;e.prior=s.visible.pair;e.next=after.pair;
        if(!after.frame)++summary.missing;
        ++summary.closed;Push(rows,s,e,false);
        s.firstPending=s.lastPending=0;
    }
    void Retire(Queue& rows,MotionLife& s,const Actor& a,Id frame,Id us,const char* reason){
        if(s.pair.Paired())Edge(rows,s,a,frame,us,"pair retired",reason,s.pair.instance,s.pair.move);
        Complete(rows,s,a,frame,us,{},reason);
    }
    void Drawn(Queue& rows,MotionLife& s,const Actor& a,const Draw& d){
        if(d.us<s.lastUs||d.us<s.visible.us||d.frame<s.visible.frame)return;
        const bool matched=d.rig&&s.writeFrame==d.frame&&Distance(*d.rig,s.landed)<=.001f;
        const auto writer=matched?s.writer:"unobserved";
        Sample(rows,s,a,d.frame,d.us,d.motionPair,writer);
        if(!d.visible||!d.rig)return;
        const VisiblePose shown{d.frame,d.us,*d.rig,d.rigRotation,writer,d.motionPair,d.hostRoot.owner,d.hostRoot.signedBy};
        if(s.visible.frame&&d.frame==s.visible.frame+1&&Distance(s.visible.position,*d.rig)>1.f){
            MotionEvent e{a,0,d.frame,d.us,"visible step over 1 m",writer};
            e.before=s.visible;e.after=shown;e.prior=s.visible.pair;e.next=d.motionPair;
            if(matched)e.caller=s.caller;
            ++summary.drawSteps;Push(rows,s,e,false);
        }
        Complete(rows,s,a,d.frame,d.us,shown,"next visible");
        s.visible=shown;
    }
    void Status(std::ostream& out,const Summary& snap)const{
        out<<"{\"events\":"<<snap.total<<",\"limitPerBatch\":"<<Limit<<",\"drops\":"<<snap.drops
           <<",\"busy\":"<<busy<<",\"unbound\":"<<unbound<<",\"writesOver1m\":"<<snap.jumps
           <<",\"visibleStepsOver1m\":"<<snap.drawSteps<<",\"releases\":"<<snap.releases
           <<",\"handbacks\":"<<snap.returns<<",\"intervalsClosed\":"<<snap.closed
           <<",\"noFollowingDraw\":"<<snap.missing<<",\"recent\":[";
        const auto n=(std::min<Id>)(snap.total,snap.recent.size());
        for(Id i=0;i<n;++i){
            if(i)out<<',';
            snap.recent[(snap.total-n+i)%snap.recent.size()].Write(out);
        }
        out<<"]}";
    }
};
