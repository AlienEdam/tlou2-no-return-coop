// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The actor manager owns the lifetime.
namespace floorPins=::standalone::retail::partner_floor;
inline partner_health::Hit (*partnerHitId)(U life){};
inline std::atomic<U> modeApplied{},modeRestored{},modeRefused{};
inline std::atomic<U> modeAttempts{},modeNoIdentity{},modeNoVm{},modeUnreadable{},modeSelective{},modeUncovered{};
inline std::atomic<U> releaseHolds{},releaseTimeouts{},releaseTimeoutAt{},releaseTimeoutRun{},releaseTimeoutEncounter{};
inline void NoteRelease(const coop_death::Progress& p,U now,bool expired){
    if(!expired){++releaseHolds;return;}
    releaseTimeoutRun=p.key.run;releaseTimeoutEncounter=p.key.encounter;releaseTimeoutAt=now;++releaseTimeouts;
}
struct CurrentCopy {
    animation::OwnershipPtr proof{};
    Seat physical{},copy{};
    bool Current(bool detach)const{
        unsigned first{},second{};
        Ptr other{};
        return proof&&proof->place.start&&proof->ticket&&
            (detach||(native_join::shared.actorAllowed&&native_join::shared.actorAttempt==proof->ticket&&!actors::departing))&&
            copy.actor.handle==proof->partner&&(detach||physical.actor.handle==proof->local)&&
            physical.body&&copy.body&&physical.body!=copy.body&&physical.component!=copy.component&&
            physical.actor.id!=copy.actor.id&&copy.actor.id==nr_runner::Sid("player-2")&&
            mem::Read(physical.body+0x5528,first)&&!first&&mem::Read(copy.body+0x5528,second)&&second==1&&
            mem::Read(physical.body+0x2010,other)&&other!=copy.component&&
            mem::Seat(0)==physical.actor.handle&&physical.actor.Matches(physical.body)&&SeatCurrent(copy,false)&&
            (animation::retained.load()==proof||(detach&&actors::suspended==proof));
    }
    bool Released()const{
        // Observe the existing signed death presentation. This hook never
        // advances a vote or authorizes a result or a death notice.
        if(coop_death::channel.Active()==coop_death::Mode::Idle)return false;
        const auto result=coop_death::channel.State();
        const auto link=enemies::CurrentLink();
        if(!link.enabled||link.run!=proof->place.start)return false;
        const auto binding=player_shots::channel.BoundBodies();
        const auto& context=binding.context;
        const auto matches=[](const auto& body,const Seat& seat){
            return body.entry==seat.actor.handle.slot&&body.generation==seat.actor.handle.generation&&body.id==seat.actor.id;
        };
        if(!matches(binding.bodies.local,physical)||!matches(binding.bodies.remote,copy)||
           context.link.hostBoot!=link.hostBoot||context.link.joinBoot!=link.joinBoot||context.link.host!=link.host)return false;
        const auto peer=context.peerIncarnation;
        const auto mine=binding.incarnation;
        const std::array<U,2> pair=link.host?std::array<U,2>{mine,peer}:std::array<U,2>{peer,mine};
        return partner_health::OwnerTerminal(result.key,link,pair)&&coop_death::channel.State().key==result.key;
    }
};
inline partner_health::Mode BaseMode(Ptr pool){
    partner_health::Mode mode{};
    std::uint8_t applies{};
    if(!mem::Read(pool+0x70,mode.code)||!mem::Read(pool+0x74,mode.minimum)||!mem::Read(pool+0x78,applies))return {};
    mode.applies=applies;
    return mode;
}
inline Ptr PartnerService(int which){
    __try{return reinterpret_cast<Ptr(__fastcall*)(int,int)>(mem::game+WorldService.rva)(which,0);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline Ptr NamedCopy(U id){
    __try{
        const auto registry=PartnerService(19);
        return registry?reinterpret_cast<Ptr(__fastcall*)(Ptr,U)>(
            mem::game+::standalone::retail::failed_results::Named.rva)(registry,id):0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
// The VM wrapper resolves a name, so verify that independent lookup as well
// as the current two seat handles immediately before each command.
template<class Resolve,class Invoke,class Signed,class Read=decltype(&BaseMode)>
inline bool UpdateMode(actors::PartnerMode action,Resolve resolve,Invoke invoke,Signed signedDeath,
                       const animation::OwnershipPtr& proof=animation::retained.load(),Read read=BaseMode){
    using Action=actors::PartnerMode;
    const bool detach=action==Action::Detach;
    const auto missing=[](){++modeNoIdentity;return false;};
    if(!proof)return missing();
    CurrentCopy pair{proof,ReadSeat(0),ReadSeat(1)};
    if(!pair.Current(detach))return missing();
    auto& floor=proof->floor;
    if(action==Action::Terminal){
        if(!signedDeath(pair))return missing();
        floor.terminal=true;
    }
    const auto& copy=pair.copy;
    const auto pool=copy.component;
    const auto base=read(pool);
    if(!base.Valid()){++modeUnreadable;return false;}
    auto* intent=floor.Find(pool);
    if(intent&&intent->superseded)return true;
    if(intent&&base!=partner_health::CannotDie&&base!=intent->before&&
       !(intent->restoring&&(base==floor.Intermediate()||base==floor.original))){
        // A different writer took over. Never replace its independent setting.
        intent->superseded=true;return true;
    }
    const bool release=detach||floor.terminal||(intent&&intent->restoring);
    if(release){
        if(!intent)return true;
        if(base==floor.original||(!intent->restoring&&base==intent->before)){floor.Released(pool);++modeRestored;return true;}
    }else{
        if(intent&&base==partner_health::CannotDie&&intent->actor==copy.body)return true;
        if(!intent&&partner_health::Preserve(base)){
            if(base.code==2)++modeSelective;
            return true;
        }
    }
    const auto verified=[&]{
        return resolve(copy.actor.id)==copy.body&&pair.Current(detach)&&
            ReadSeat(0).component==pair.physical.component;
    };
    if(!verified())return missing();
    if(read(pool)!=base){++modeUnreadable;return false;}
    if(!release){
        int hp{};
        if(!mem::Read(pool+0x40,hp)||hp<=0){++modeUnreadable;return false;}
        if(!intent){
            if(!floor.original.Valid())floor.original=base;
            intent=&floor.commands.emplace_back(partner_health::Intent{pool,copy.body,base});
        }
        intent->actor=copy.body;
    }
    const auto desired=release?floor.original:partner_health::CannotDie;
    const bool thresholdOnly=release&&intent->restoring&&base==floor.Intermediate();
    intent->restoring=release;
    const auto submit=[&](const auto& pin,U count,const U* args,partner_health::Mode expected){
        ++modeAttempts;
        if(!invoke(pin,count,args)){++modeRefused;return false;}
        if(!pair.Current(detach)){++modeRefused;return missing();}
        if(read(pool)!=expected){++modeRefused;++modeUnreadable;return false;}
        return true;
    };
    if(!thresholdOnly){
        U args[]{copy.actor.id,static_cast<unsigned>(desired.code),static_cast<U>(!desired.applies)};
        if(!submit(floorPins::Mode,3,args,{desired.code,1,desired.applies}))return false;
    }
    if(desired.minimum!=1){
        if(!verified())return missing();
        if(read(pool)!=floor.Intermediate()){++modeUnreadable;return false;}
        U args[]{copy.actor.id,static_cast<unsigned>(desired.minimum)};
        if(!submit(floorPins::Threshold,2,args,desired))return false;
    }
    if(release){floor.Released(pool);++modeRestored;}else ++modeApplied;
    return true;
}
inline bool PartnerMode(void* vm,actors::PartnerMode action,const animation::OwnershipPtr& proof){
    if(!proof){++modeNoIdentity;return false;}
    if(!vm||!r15_context::OwnsIdleFrame()){++modeNoVm;return false;}
    if(action==actors::PartnerMode::Refresh&&coop_death::channel.Active()!=coop_death::Mode::Idle){
        const auto p=coop_death::channel.State();
        if(p.awaitingRelease)return false; // Only the presentation gate retries this frame.
        if(p.mode==coop_death::Mode::Observer||p.key.cause==coop_death::Cause::BothDown)
            action=actors::PartnerMode::Terminal;
    }
    return UpdateMode(action,[](U id){
        return Physical()==mem::Resolve(mem::Seat(0))?NamedCopy(id):0;
    },[vm](const auto& pin,U count,const U* args){
        U result[2]{};
        if(!r15_context::OwnsIdleFrame()){++modeNoVm;return false;}
        return nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+pin.rva),result,count,args,vm);
    },[](const CurrentCopy& pair){return pair.Released();},proof);
}
inline bool ReleasePartner(void* vm,const coop_death::Key& key){
    const auto proof=animation::retained.load();
    if(!proof){
        if(actors::suspended&&actors::suspended->floor.Outstanding()){++modeNoIdentity;return false;}
        return true;
    }
    if(coop_death::channel.State().key!=key){++modeNoIdentity;return false;}
    return PartnerMode(vm,actors::PartnerMode::Terminal,proof);
}

inline void ModeAtHit(Ptr pool,partner_health::Route& r){
    r.base=BaseMode(pool);
    const auto clock=PartnerService(1);
    if(!clock||!mem::Read(clock+0x48,r.gameTime)||!mem::Read(pool+0x80,r.expires))return;
    if(r.gameTime>r.expires){r.effective=r.base.code;r.effectiveApplies=r.base.applies;}
    else{
        std::uint8_t flag{};
        if(mem::Read(pool+0x88,r.effective)&&mem::Read(pool+0x90,flag))r.effectiveApplies=flag;
    }
}
// Observation only. The inner setter or debit completes before the enclosing
// reaction, so the journal keeps the most specific witness of a transition.
struct PartnerWrite {
    partner_health::Write record{};
    animation::OwnershipPtr proof{};
    PartnerWrite(Ptr component,float amount,partner_health::Operation op,Ptr actor=0,U hit=0,
                 Ptr caller=0,int force=-1,void (*sample)(Ptr,partner_health::Route&)=ModeAtHit,int lastFlag=-1){
        if(!component)return;
        const auto incoming=GetLastError();
        proof=animation::retained.load();
        if(proof){
            const auto active=partnerHitId?partnerHitId(proof->serial):partner_health::Hit{};
            for(int retry=0;retry<2;++retry){
                const auto body=mem::Resolve(proof->partner);
                if(!body||(actor&&body!=actor))continue;
                const auto pools=animation::ReadPools(body);
                if(!pools.Owns(component)||mem::Seat(1)!=proof->partner||mem::Resolve(proof->partner)!=body)continue;
                const auto rva=caller>=mem::game?caller-mem::game:0;
                bool kill=false;
                for(const auto address:floorPins::KillReturns)if(rva==address)kill=true;
                record={hit?hit:active.number,component,partnerComponent.load(),pools,{},amount,
                    partner_health::Name(op),partner_health::RouteName(op,amount,force,kill)};
                auto& r=record.route;
                r.caller=rva;r.force=force;
                std::uint8_t flag{};
                if(mem::Read(body+0x4838,flag))r.actorFlag=flag;
                if(active.event&&mem::Read(active.event+0x8a8,flag))r.eventFlags=flag;
                r.lastFlag=lastFlag;
                if(sample)sample(component,r);
                if(op==partner_health::Operation::Debit&&amount>0&&
                   partner_health::SelectiveGap(r.effective,r.base.minimum,force,lastFlag))++modeUncovered;
                break;
            }
        }
        SetLastError(incoming);
    }
    void Observe(){
        const auto handle=proof->partner;
        const auto copy=ReadSeat(1);
        if(!copy.body||copy.actor.handle!=handle)return;
        record.after=animation::ReadPools(copy.body);
        if(record.after.hp!=0||!record.after.Owns(record.component))return;
        Ptr pool{},table{};
        const auto offset=record.after.primary==record.component?0x610:0x2010;
        if(!mem::Read(copy.body+offset,pool)||pool!=record.component||
           !mem::Read(pool,table)||table!=mem::game+guest_combat::HealthVtable||
           !SeatCurrent(copy,false)||!native_join::shared.actorAllowed||actors::departing||
           native_join::shared.actorAttempt!=proof->ticket||animation::retained.load()!=proof)return;
        const auto tick=GetTickCount64();
        partner_health::journal.Update([&](partner_health::Evidence& e){e.Lost(proof->serial,handle.generation,tick,record);});
    }
    ~PartnerWrite(){
        if(!record.before.Owns(record.component))return;
        const auto error=GetLastError();
        Observe();
        SetLastError(error);
    }
};
