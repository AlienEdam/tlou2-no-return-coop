// Included in nr_enemy::segmented after the checked native root and copy-out helpers.
namespace terminal {
using ActorRef=nr_combat_capture::ActorRef;
inline constexpr unsigned Bones=128,PerPacket=18,Magic=0x3244504e; // NPD2
inline constexpr Clock MotionMs=2500,RepeatMs=1900;
struct Frame {pose::NativePose root{};std::array<pose::LocalJoint,Bones> locals{};std::array<Row,MaxRows> rows{};unsigned parts{};};
struct Entry {
    nr_enemy::Link link{};nr_enemy::Key key{};ActorRef ref{};unsigned mode{};std::uint64_t token{};
    nr_appearance::Geometry rig{};std::uintptr_t resource{},locals{},models{};
    Clock start{},captureAt{},sendAt{},receiveAt{},changedAt{},drawAt{};bool owner{},final{};
    unsigned sequence{},complete{},assembling{},rootSequence{};std::uint64_t mask{};
    Clock workAt{};std::uintptr_t workContext{},drawContext{};bool working{};
    Frame captured{},work{},incoming{},assemblingFrame{},previous{},draw{};
};
inline SRWLOCK guard=SRWLOCK_INIT;
inline std::array<Entry,12> corpses{};
inline std::array<std::atomic<std::uintptr_t>,12> localHints{},modelHints{};
inline void Track(const Entry& c){
    const auto index=static_cast<std::size_t>(&c-corpses.data());localHints[index]=c.locals;modelHints[index]=c.models;
}
inline std::atomic<unsigned> armed{};
// Frame storage belongs to the guarded slot or this shared scratch space, outside game animation-job stacks.
inline std::atomic<std::uint64_t> faceRowsSent{},additionalSegmentsDrawn{};
inline nr_enemy::Link session{};
struct Guard {Guard(){AcquireSRWLockExclusive(&guard);}~Guard(){ReleaseSRWLockExclusive(&guard);}};
inline void Context(const nr_enemy::Link& link,Clock now){
    Guard g;if(!session.Same(link)||session.host!=link.host||!link.Fresh(now)){
        for(auto& c:corpses)c.key={};armed=0;
    }session=link;
}
inline Entry* Find(std::uint64_t spawner,std::uint16_t occ){
    for(auto& c:corpses)if(c.key&&c.key.spawner==spawner&&c.key.occurrence==occ)return &c;return nullptr;
}
inline bool Has(const nr_enemy::Key& k){if(!armed)return false;Guard g;auto* c=Find(k.spawner,k.occurrence);return c&&c->key==k;}
inline bool GuestOwns(std::uint64_t spawner,std::uint16_t occurrence){
    if(!armed)return false;Guard g;auto* c=Find(spawner,occurrence);return c&&c->mode!=3;
}
inline bool Arm(const nr_death::Shot& s,unsigned mode,std::uint64_t token,Clock t){
    if(!s.key||!token||!s.link.Fresh(t))return false;
    const auto actor=nr_combat_capture::Resolve(s.actor);if(!actor)return false;
    auto rig=an::Rig(actor);std::uintptr_t instance{},resource{},locals{},models{};
    if(!nr_appearance::Valid(rig)||!rig.core||rig.core>Bones||rig.segments>MaxSegments||unsigned(rig.layout[rig.segments-1][0])+rig.layout[rig.segments-1][1]>MaxRows||rig.layout[0][0]!=0||rig.core>rig.layout[0][1]||
        !an::Read(actor+0x1c0,instance)||!instance||!an::Read(instance+0x28,resource)||!resource||
        !an::Read(instance+0xe0,locals)||!locals||!an::Read(instance+0xf0,models)||!models){++nr_death::rigMisses;return false;}
    Guard g;if(!session.Same(s.link)||session.host!=s.link.host)return false;
    Entry* slot=Find(s.key.spawner,s.key.occurrence);
    if(slot&&slot->key==s.key&&slot->token==token&&slot->mode==mode)return true;
    if(slot&&slot->key==s.key&&(mode!=3||slot->mode==3))return false;
    if(!slot){for(auto& c:corpses)if(!c.key||!nr_combat_capture::Resolve(c.ref)){slot=&c;break;}}
    if(!slot)slot=&*std::min_element(corpses.begin(),corpses.end(),[](const auto& a,const auto& b){return a.start<b.start;});
    slot->link=s.link;slot->key=s.key;slot->ref=s.actor;slot->rig=rig;slot->resource=resource;slot->locals=locals;slot->models=models;
    slot->token=token;slot->mode=mode;slot->owner=(mode==3)==s.link.host;slot->start=t;
    slot->captureAt=slot->sendAt=slot->receiveAt=slot->changedAt=slot->drawAt=0;slot->rootSequence=0;slot->sequence=slot->complete=slot->assembling=0;slot->mask=0;slot->final=false;slot->working=false;slot->captured.parts=slot->draw.parts=0;slot->workContext=slot->drawContext=0;
    Track(*slot);armed=1;return true;
}
inline bool SameInstance(const Entry& c,std::uintptr_t& actor){
    actor=nr_combat_capture::Resolve(c.ref);std::uintptr_t instance{},resource{},locals{},models{};
    return actor&&an::Read(actor+0x1c0,instance)&&an::Read(instance+0x28,resource)&&resource==c.resource&&
        an::Read(instance+0xe0,locals)&&locals==c.locals&&an::Read(instance+0xf0,models)&&models==c.models;
}
inline void Roots(const nr_enemy::Link& l,Clock t){
    if(!armed||!l.Fresh(t))return;
    for(auto& c:corpses){
        std::uintptr_t actor{};ActorRef ref{};std::uint64_t token{};unsigned seq{};
        bool capture=false,apply=false;pose::NativePose pose{};
        {
            Guard g;
            if(!c.key||!c.link.Same(l))continue;
            if(!SameInstance(c,actor)){if(t>=c.start&&t-c.start>500)c.key={};continue;}
            capture=c.owner&&c.captureAt&&t>=c.captureAt+50&&t>=c.start&&t-c.start<=MotionMs+250;
            apply=!c.owner&&c.complete&&c.rootSequence!=c.complete&&t>=c.drawAt+100&&(c.final||t-c.receiveAt<500);
            if(!capture&&!apply)continue;
            ref=c.ref;token=c.token;seq=c.complete;if(apply)pose=c.incoming.root;
        }
        if(nr_combat_capture::Resolve(ref)!=actor)continue;
        const bool ok=capture?Root(actor,pose):SetRoot(actor,pose);
        if(!ok)continue;
        Guard g;
        if(!c.key||!c.link.Same(l)||c.token!=token||c.ref.identity!=ref.identity||c.owner!=capture)continue;
        if(apply){if(seq==c.complete)c.rootSequence=seq;}
        else if(c.captured.root.position!=pose.position||c.captured.root.rotation!=pose.rotation){c.captured.root=pose;c.captureAt=t;}
    }
    Guard g;
    armed=std::any_of(corpses.begin(),corpses.end(),[](const auto& c){return bool(c.key);})?1:0;
}
inline bool Scratch(const Entry& c,std::uintptr_t ctx,std::uintptr_t source,unsigned segment,segmented::Job& out){
    if(segment>=c.rig.segments)return false;
    const auto& layout=c.rig.layout[segment];
    const unsigned first=layout[0],count=layout[1];
    std::uintptr_t resource{},header{},model{},joints{};std::uint16_t jobFirst{},jobCount{};unsigned done{};
    if(!count||first+count>MaxRows||!an::Read(ctx+0x10,resource)||resource!=c.resource||
       !an::Read(ctx+0xc8,done)||(done&(1u<<segment))||!an::Read(source+0x38,header)||!header||
       !an::Read(header,jobFirst)||!an::Read(header+0x10,jobCount)||first<jobFirst||first+count>unsigned(jobFirst)+jobCount||
       !an::Read(source+0x58,model)||model<0x10000||(!segment&&(!an::Read(source+0x50,joints)||joints<0x10000)))return false;
    out={model+64ULL*(first-jobFirst+1),joints,first,count,segment};return true;
}
inline bool Values(const void* p,std::size_t n){
    const auto* b=static_cast<const unsigned char*>(p);for(std::size_t i=0;i<n;i+=4){float f{};std::memcpy(&f,b+i,4);if(!std::isfinite(f)||std::abs(f)>60000.f)return false;}return true;
}
inline Row BlendRow(const Row& a,const Row& b,float weight){
    if(weight<=0)return a;if(weight>=1)return b;
    playback::fp::Affine x{},y{};
    if(!playback::fp::DecomposeAffine(playback::Matrix(a),x)||!playback::fp::DecomposeAffine(playback::Matrix(b),y))return weight<.5f?a:b;
    x.rigid=nr::owner::BlendPose(x.rigid,y.rigid,weight);
    for(unsigned k=0;k<6;++k)x.upper[k]=std::lerp(x.upper[k],y.upper[k],weight);
    Row row{};playback::Store(playback::fp::MatrixFromAffine(x),row);
    for(unsigned k=12;k<16;++k)row[k]=std::lerp(a[k],b[k],weight);
    return row;
}
inline void SelectDraw(Entry& c,std::uintptr_t ctx,Clock now){
    auto& f=c.draw;const auto& p=c.previous;const auto& q=c.incoming;
    const float w=std::clamp(float(now-c.changedAt)/40.f,0.f,1.f);
    f.parts=q.parts;f.root=pose::BlendPose(p.root,q.root,w);
    for(unsigned i=0;i<c.rig.core;++i){
        const auto& a=p.locals[i];const auto& b=q.locals[i];
        f.locals[i]=pose::Unit(a.rotation)&&pose::Unit(b.rotation)?
            pose::LocalJoint{pose::Lerp4(a.scale,b.scale,w),pose::Nlerp(a.rotation,b.rotation,w),pose::Lerp4(a.position,b.position,w)}:(w<.5f?a:b);
    }
    for(unsigned k=0;k<c.rig.segments;++k)if(f.parts&(1u<<k)){
        const auto& range=c.rig.layout[k];
        for(unsigned i=range[0];i<unsigned(range[0])+range[1];++i)f.rows[i]=(p.parts&(1u<<k))?BlendRow(p.rows[i],q.rows[i],w):q.rows[i];
    }
    c.drawContext=ctx;c.drawAt=now;
}
inline void PublishWork(Entry& c){
    if(c.working&&(c.work.parts&1)){c.captured=c.work;c.captureAt=c.workAt;}
    c.working=false;
}
inline bool Job(CopyOut original,void* ctx,void* a2,void* src,unsigned segment,unsigned flags,std::uintptr_t lo,std::uintptr_t mo,std::uint64_t& answer){
    if(!armed||segment>=MaxSegments||!(flags&8))return false;
    bool matched=false;
    for(unsigned i=0;i<corpses.size();++i)if((lo&&lo==localHints[i].load(std::memory_order_relaxed))||(mo&&mo==modelHints[i].load(std::memory_order_relaxed))){matched=true;break;}
    if(!matched)return false;
    const auto before=GetLastError();const auto now=CallbackClock();const auto context=reinterpret_cast<std::uintptr_t>(ctx);
    std::uintptr_t actor{};ActorRef ref{};std::uint64_t token{};bool owner{},capture{},applied{};pose::NativePose root{};
    Entry* entry=nullptr;segmented::Job job{};
    {
        Guard g;for(auto& c:corpses)if(c.key&&((lo&&lo==c.locals)||(mo&&mo==c.models))){entry=&c;break;}
        if(!entry||!session.Fresh(now)||!SameInstance(*entry,actor)||!Scratch(*entry,context,reinterpret_cast<std::uintptr_t>(src),segment,job))return false;
        auto& c=*entry;owner=c.owner;ref=c.ref;token=c.token;capture=owner&&now>=c.start&&now-c.start<=MotionMs+200;
        if(!owner&&c.complete&&(c.final||now-c.receiveAt<500)){
            if(!segment)SelectDraw(c,context,now);
            if(c.drawContext==context&&now>=c.drawAt&&now-c.drawAt<60&&(c.draw.parts&(1u<<segment))&&
               Writable(job.rows,job.count*sizeof(Row))&&(segment||Writable(job.locals,c.rig.core*sizeof(pose::LocalJoint)))){
                applied=Write(job.rows,c.draw.rows.data()+job.first,job.count*sizeof(Row))&&
                    (segment||Write(job.locals,c.draw.locals.data(),c.rig.core*sizeof(pose::LocalJoint)));
                root=c.draw.root;if(segment&&applied)++additionalSegmentsDrawn;
            }
        }
    }
    if(capture&&(!segment?Root(actor,root):true)){
        Guard g;auto& c=*entry;
        if(c.key&&c.token==token&&c.owner&&c.ref.identity==ref.identity&&SameInstance(c,actor)){
            if(!segment){PublishWork(c);c.working=true;c.workContext=context;c.workAt=now;c.work.root=root;c.work.parts=0;}
            if(c.working&&c.workContext==context&&now>=c.workAt&&now-c.workAt<60&&!(c.work.parts&(1u<<segment))){
                auto* rows=c.work.rows.data()+job.first;
                if(an::Read(job.rows,rows,job.count*sizeof(Row))&&Values(rows,job.count*sizeof(Row))&&
                   (segment||(an::Read(job.locals,c.work.locals.data(),c.rig.core*sizeof(pose::LocalJoint))&&Values(c.work.locals.data(),c.rig.core*sizeof(pose::LocalJoint)))))
                    c.work.parts|=1u<<segment;
                if(c.work.parts==((1u<<c.rig.segments)-1))PublishWork(c);
            }
        }
    }
    if(applied&&!segment&&nr_combat_capture::Resolve(ref)==actor&&SetRoot(actor,root))++nr_death::framesDrawn;
    modifiers::Scope scope;if(applied)scope.Activate(reinterpret_cast<std::uintptr_t>(src),segment);
    SetLastError(before);answer=original(ctx,a2,src,segment,flags);return true;
}
inline void Half(pose::Out& w,const void* p,unsigned count){
    auto* b=static_cast<const unsigned char*>(p);for(unsigned i=0;i<count;++i){float f{};std::memcpy(&f,b+i*4,4);
        const auto h=_mm_cvtps_ph(_mm_set_ss(f),0);w.Put(static_cast<unsigned>(_mm_cvtsi128_si32(h))&65535u,2);}
}
inline bool Unhalf(pose::In& in,void* p,unsigned count){
    auto* b=static_cast<unsigned char*>(p);for(unsigned i=0;i<count;++i){
        const float f=_mm_cvtss_f32(_mm_cvtph_ps(_mm_cvtsi32_si128(static_cast<int>(in.Get(2)))));
        if(!std::isfinite(f)||std::abs(f)>60000.f)return false;std::memcpy(b+i*4,&f,4);
    }return in.ok;
}
inline bool IsWire(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='P'&&w[2]=='D'&&w[3]=='2';}
struct Indices {
    std::array<std::uint16_t,MaxRows> index{};unsigned count{};
    bool Set(const nr_appearance::Geometry& rig,unsigned parts){
        if(!(parts&1)||!rig.segments||rig.segments>MaxSegments||(parts>>rig.segments)||!rig.core||rig.core>Bones)return false;
        for(unsigned k=0;k<rig.segments;++k)if(parts&(1u<<k)){
            auto range=rig.layout[k];if(!range[1]||unsigned(range[0])+range[1]>MaxRows||count+range[1]>MaxRows)return false;
            for(unsigned j=0;j<range[1];++j)index[count++]=static_cast<std::uint16_t>(range[0]+j);
        }return count>=rig.core;
    }
};
template<class Mac,class Send>void SendDue(Clock t,const nr_enemy::Link& l,Mac mac,Send send){
    if(!armed||!l.Fresh(t))return;
    std::unique_ptr<Frame> snapshot;
    for(auto& c:corpses){
        nr_enemy::Key key;nr_appearance::Geometry rig;std::uint64_t token{};unsigned seq{},mode{};bool final=false;
        {Guard g;if(!c.key||!c.owner||!c.link.Same(l)||t<c.start||t-c.start>MotionMs+RepeatMs)continue;
            if(c.working&&t>=c.workAt+24)PublishWork(c);
            final=t-c.start>=MotionMs;if(!c.captureAt||(c.sendAt&&t-c.sendAt<(final?220u:48u))||(!final&&c.sendAt>=c.captureAt))continue;
            if(!snapshot)snapshot=std::make_unique<Frame>();*snapshot=c.captured;
            key=c.key;token=c.token;rig=c.rig;seq=++c.sequence;mode=c.mode;c.sendAt=t;
        }
        const auto& f=*snapshot;Indices order;if(!order.Set(rig,f.parts))continue;
        for(unsigned first=0;first<order.count;first+=PerPacket){pose::Out w;w.bytes.reserve(1150);
            w.Put(Magic,4);w.Put(l.hostBoot,8);w.Put(l.joinBoot,8);w.Put(l.run,4);w.Put(l.encounter,4);w.Put(key.spawner,8);w.Put(key.occurrence,2);
            w.Put(token,8);w.Put(mode,1);w.Put(final?1:0,1);w.Put(seq,4);w.Put(rig.topology,8);w.Put(rig.segmentsHash,8);
            w.Put(rig.core,1);w.Put(f.parts,1);w.Put(first,2);for(auto v:f.root.position)w.F32(v);for(auto v:f.root.rotation)w.F32(v);
            for(unsigned i=first;i<(std::min)(order.count,first+PerPacket);++i){
                const auto row=order.index[i];if(row<rig.core)Half(w,&f.locals[row],12);Half(w,&f.rows[row],16);
            }
            const auto sig=mac(std::span<const std::uint8_t>(w.bytes));w.bytes.insert(w.bytes.end(),sig.begin(),sig.end());send(std::span<const std::uint8_t>(w.bytes));
        }
        faceRowsSent+=order.count-rig.core;++nr_death::framesSent;
    }
}
inline bool Receive(std::span<const std::uint8_t> payload,const nr_enemy::Link& l,Clock t){
    pose::In in{payload};if(in.Get(4)!=Magic||in.Get(8)!=l.hostBoot||in.Get(8)!=l.joinBoot||in.Get(4)!=l.run||in.Get(4)!=l.encounter||!l.Fresh(t))return false;
    const auto spawner=in.Get(8);const auto occ=static_cast<std::uint16_t>(in.Get(2));const auto token=in.Get(8);
    const unsigned mode=unsigned(in.Get(1)),done=unsigned(in.Get(1)),seq=unsigned(in.Get(4));const auto topology=in.Get(8),layout=in.Get(8);
    const unsigned core=unsigned(in.Get(1)),parts=unsigned(in.Get(1)),first=unsigned(in.Get(2));
    pose::NativePose root;for(auto& v:root.position)v=in.F32();for(auto& v:root.rotation)v=in.F32();
    if(!spawner||!token||!seq||mode<1||mode>4||((mode==3)==l.host)||done>1||first%PerPacket||!in.ok||!pose::Finite(root))return false;
    Guard g;auto* c=Find(spawner,occ);Indices order;
    if(!c||c->owner||!c->link.Same(l)||c->token!=token||c->mode!=mode||c->rig.topology!=topology||c->rig.segmentsHash!=layout||
       c->rig.core!=core||seq<=c->complete||seq<c->assembling||!order.Set(c->rig,parts)||first>=order.count)return false;
    const unsigned count=(std::min)(PerPacket,order.count-first);
    std::array<pose::LocalJoint,PerPacket> locals{};std::array<Row,PerPacket> rows{};
    for(unsigned i=0;i<count;++i)if((order.index[first+i]<core&&!Unhalf(in,&locals[i],12))||!Unhalf(in,&rows[i],16))return false;
    if(!in.ok||in.at!=payload.size())return false;
    if(c->assembling!=seq){c->assembling=seq;c->mask=0;c->assemblingFrame.parts=parts;c->assemblingFrame.root=root;}
    if(c->assemblingFrame.parts!=parts||c->assemblingFrame.root.position!=root.position||c->assemblingFrame.root.rotation!=root.rotation)return false;
    const std::uint64_t bit=1ULL<<(first/PerPacket);if(c->mask&bit)return false;c->mask|=bit;
    for(unsigned i=0;i<count;++i){const auto row=order.index[first+i];if(row<core)c->assemblingFrame.locals[row]=locals[i];c->assemblingFrame.rows[row]=rows[i];}
    if(c->mask==((1ULL<<((order.count+PerPacket-1)/PerPacket))-1)){
        c->previous=c->complete?c->incoming:c->assemblingFrame;c->incoming=c->assemblingFrame;
        c->complete=seq;c->receiveAt=c->changedAt=t;c->final=done!=0;++nr_death::framesReceived;
    }return true;
}
}
