// The normal builder runs once. Its exact returned span and the interpreter's
// completed op-04 receipt must both belong to this render and this bound rig.
namespace human_job {
namespace hl=human_layers;
constexpr unsigned Lane(unsigned i){return player_draw::FirstDynamicProgram+i;}
inline void Clear(unsigned i){
    player_draw::NR_HumanPrograms.fetch_and(~(1u<<i));
    player_draw::NR_ProgramEnd[Lane(i)].store(0);++player_draw::NR_ProgramSerial[Lane(i)];
    hl::watches[i]={};hl::active.fetch_and(~(1u<<i));player_draw::ReleaseProgram(i);
}
inline hl::Result Draw(const enemy_motion::Draw& d,Id scope,Id now){
    const auto& a=d.actor;
    const auto entity=a.host?a.hostId:a.guestId;
    const human_clip::Life life{scope,a.room.hostBoot,a.room.guestBoot,a.spawner,a.hostId,a.guestId,
                                a.room.run,a.room.encounter,a.occurrence,a.generation};
    Id control{};
    if(!a.bodyAddress||!mem::Read(a.bodyAddress+0x1b8,control)||!control)return {};
    hl::Result missing{};
    if(!a.host&&d.alive&&continuity::enabled.load(std::memory_order_relaxed)){
        missing.decision.control=control;
        continuity::ForControl(control).Read(scope,d.frame,missing.decision);
    }
    std::unique_lock guard(hl::mutex,std::try_to_lock);if(!guard)return missing;
    unsigned empty=32;
    for(unsigned i=0;i<32;++i){
        auto& w=hl::watches[i];auto& s=w.state;
        if(s.actor&&(scope!=s.scope||now>s.at+500))Clear(i);
        if(!s.actor){if(empty==32&&!(player_draw::claimedPrograms.load()&(1u<<i)))empty=i;continue;}
        if(s.actor!=a.bodyAddress||s.scope!=scope||s.entity!=entity||s.generation!=a.generation||s.rig!=a.rigAddress||s.control!=control)continue;
        if(s.life!=life){Clear(i);empty=i;continue;}
        if(!d.alive){Clear(i);return {};}
        s.at=now;s.frame=d.frame;
        const auto& p=w.program;
        if(!d.visible||!p.serial||p.frame!=d.frame||p.rig!=a.rigAddress||
           p.serial!=player_draw::NR_ProgramSerial[Lane(i)].load()||p.serial!=player_draw::NR_CompletedProgram[Lane(i)].load())return missing;
        human_clip::journal.Witness(p.samples,s.life,d.frame,nullptr);
        auto r=p.result;r.completed=true;r.decision.control=missing.decision.control;
        r.outcome=hl::Compare(r,p.expected);
        if(!a.host&&w.completedFrame!=d.frame){
            w.completedFrame=d.frame;++human_clip::totals.completed;
            if(r.outcome==hl::Outcome::Matching)++human_clip::totals.matching;
            if(r.outcome==hl::Outcome::Different)++human_clip::totals.different;
        }
        if(a.host&&r.captureUs){
            const auto& mark=hl::captures[(r.captureUs^(r.captureUs>>12))%hl::captures.size()];
            if(mark.us==r.captureUs&&mark.actor==s.actor&&mark.scope==scope&&mark.generation==s.generation)r.sequence=mark.seq;
        }
        if(r.sequence){
            const auto& mark=hl::marks[r.sequence%hl::marks.size()];
            if(mark.seq==r.sequence&&mark.actor==s.actor&&mark.scope==scope&&mark.generation==s.generation)r.captureUs=mark.us;
        }
        if(r.requested){
            const auto& mark=hl::marks[r.requested%hl::marks.size()];
            if(mark.seq==r.requested&&mark.actor==s.actor&&mark.scope==scope&&mark.generation==s.generation)r.requestedCapture=mark.us;
        }
        if(r.after){
            const auto& mark=hl::marks[r.after%hl::marks.size()];
            if(mark.seq==r.after&&mark.actor==s.actor&&mark.scope==scope&&mark.generation==s.generation)r.afterCaptureUs=mark.us;
        }
        return r;
    }
    if(empty<32&&d.alive&&player_draw::ClaimProgram(empty)){
        hl::watches[empty].state={scope,a.bodyAddress,entity,a.rigAddress,control,d.frame,now,a.generation,life,a.host};
        hl::active.fetch_or(1u<<empty);
    }
    return missing;
}
inline Id Inspect(Id ac,Id ctx,Id list,hl::Builder build){
    const auto error=GetLastError();const auto now=GetTickCount64();unsigned index=32;Id serial{},frame{};
    hl::State state{};hl::Snapshots snapshots{};
    {
        std::unique_lock lock(hl::mutex,std::try_to_lock);
        if(lock){
            auto mask=hl::active.load();
            while(mask){const unsigned i=std::countr_zero(mask);mask&=mask-1;auto& s=hl::watches[i].state;
                if(s.scope!=enemies::scopeVersion.load()||now>s.at+500){Clear(i);continue;}
                if(s.control==ac){
                    auto& w=hl::watches[i];const auto previous=w.program.serial;
                    if(previous&&previous!=w.saved&&player_draw::NR_CompletedProgram[Lane(i)].load()==previous){
                        w.snapshots=w.pending;w.saved=previous;
                    }
                    if(!previous||previous==w.saved)snapshots=w.snapshots;
                    // Invalidate before Clear can release this slot to a different job.
                    frame=RenderFrame();serial=++player_draw::NR_ProgramSerial[Lane(i)];
                    player_draw::NR_ProgramEnd[Lane(i)].store(0);
                    index=i;state=s;break;
                }
            }
        }
    }
    hl::Trace trace{};trace.actor=state.actor;trace.frame=frame;trace.life=state.life;
    const bool observe=continuity::enabled.load(std::memory_order_relaxed)&&!enemy_animation::host.load();
    const auto jobScope=observe?enemies::scopeVersion.load():0;
    const auto at=observe&&index==32?RenderFrame():frame;
    auto* outer=hl::firstJob.Set(observe&&index==32?&trace.result.decision:nullptr);
    auto* prior=hl::tracing.Set(index<32?&trace:nullptr);
    SetLastError(error);const auto result=build(ac,ctx,list);const auto after=GetLastError();
    hl::tracing.Set(prior);
    hl::firstJob.Set(outer);
    if(observe&&result&&jobScope&&at&&trace.result.decision.check&&jobScope==enemies::scopeVersion.load()&&at==RenderFrame()){
        auto candidate=trace.result.decision;candidate.control=ac;
        continuity::ForControl(ac).Publish(jobScope,at,candidate);
    }
    if(index<32&&!state.host&&trace.result.required){
        std::unique_lock guard(hl::mutex,std::try_to_lock);
        auto& w=hl::watches[index];
        if(guard&&w.state.life==state.life&&w.state.rig==state.rig&&w.requiredFrame!=frame&&
           player_draw::NR_ProgramSerial[Lane(index)].load()==serial){
            w.requiredFrame=frame;++human_clip::totals.required;
        }
    }
    Id base{},rig{},resource{},jobResource{},ctl{},id{},hier{};unsigned count{},gen{},hierId{};
    Id end{};
    if(result&&mem::Read(list,base)&&base&&mem::Read(list+12,count)&&count>=2){
        end=base+4ull*(count-2);
        auto mask=player_draw::NR_HumanPrograms.load()&hl::active.load();
        while(mask){const unsigned i=std::countr_zero(mask);mask&=mask-1;Id old=end;
            player_draw::NR_ProgramEnd[Lane(i)].compare_exchange_strong(old,0);}
    }
    if(index<32&&end&&result>=base+4&&result<=end&&(result-base)%4==0&&frame==RenderFrame()&&
       mem::Read(state.actor+0x94,gen)&&gen==state.generation&&mem::Read(state.actor+0xc0,id)&&id==state.entity&&
       mem::Read(state.actor+0x1b8,ctl)&&ctl==ac&&mem::Read(state.actor+0x1c0,rig)&&rig==state.rig&&
       mem::Read(rig+0x28,resource)&&resource&&mem::Read(ctx,jobResource)&&resource==jobResource&&
       mem::Read(resource+0x50,hier)&&hier&&mem::Read(hier+4,hierId)){
        const auto n=count-((result-base)/4-1);thread_local std::array<unsigned,1280> words;
        if(n<=words.size()&&n>=4&&mem::ReadBytes(result-4,words.data(),n*4)&&words[n-2]==0x20004){
            if(trace.samples.count&&trace.stockReturn==result&&!trace.result.peer){
                const auto stock=human_clip::ReadStock(std::span(words).first(n),[](Id at,auto& v){return mem::Read(at,v);});
                human_clip::journal.Witness(trace.samples,state.life,frame,&stock);
            }
            human_clip::JobPairs pairs;
            trace.result.actual=hl::Output(std::span(words).first(n),[&](Id asset,float phase){
                Id clip{},data{};unsigned authored{};std::uint16_t frames{};
                if(!asset||!mem::Read(asset+0x18,clip)||!clip||!mem::Read(asset+0x38,data)||!data||
                   !mem::Read(data+4,authored)||!mem::Read(data+0x22,frames)||frames<2)return hl::Layer{};
                if(authored!=hierId){
                    const auto read=[](Id at,auto& v){return mem::Read(at,v);};
                    unsigned source{},body{},joints{};
                    if(!read(asset+0x50,source)||!read(resource+0x34,body)||!read(resource+0x48,joints)||
                       !human_clip::ClipFits(asset,authored,phase,read)||
                       pairs.Get({source,authored,{body,hierId,joints}},[&](const human_clip::Pair& pair){
                           return human_clip::CheckPair(pair,resource,human_clip::retargetImage.load(),read,
                                                       human_clip::OrderedRow,human_clip::ResidentSkeleton);
                       })!=human_clip::Decision::Mapped)return hl::Layer{};
                }
                return hl::Layer{clip,phase,1,frames};
            },&snapshots);
            std::unique_lock guard(hl::mutex,std::try_to_lock);
            if(guard&&hl::watches[index].state.actor==state.actor&&hl::watches[index].state.generation==state.generation&&
               hl::watches[index].state.scope==state.scope&&player_draw::NR_ProgramSerial[Lane(index)].load()==serial){
                hl::watches[index].pending=snapshots;
                hl::watches[index].program={serial,frame,rig,state.actor,trace.result,trace.expected,trace.samples};
                player_draw::NR_ProgramEnd[Lane(index)].store(end);player_draw::NR_HumanPrograms.fetch_or(1u<<index);
            }
        }
    }
    SetLastError(after);return result;
}
}
