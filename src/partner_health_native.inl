// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The actor manager owns the lifetime.
namespace floorPins=::standalone::retail::partner_floor;
inline partner_health::Hit (*partnerHitId)(U life){};
inline std::atomic<U> modeApplied{},modeRestored{},modeRefused{};
struct CurrentCopy {
    animation::OwnershipPtr proof{};
    Seat physical{},copy{};
    bool Current(bool detach)const{
        unsigned first{},second{};
        Ptr other{};
        return proof&&proof->place.start&&proof->ticket&&
            (detach||(native_join::shared.actorAllowed&&native_join::shared.actorAttempt==proof->ticket&&!actors::departing))&&
            copy.actor.handle==proof->partner&&physical.actor.handle==proof->local&&
            physical.body&&copy.body&&physical.body!=copy.body&&physical.component!=copy.component&&
            physical.actor.id!=copy.actor.id&&copy.actor.id==nr_runner::Sid("player-2")&&
            mem::Read(physical.body+0x5528,first)&&!first&&mem::Read(copy.body+0x5528,second)&&second==1&&
            mem::Read(physical.body+0x2010,other)&&other!=copy.component&&
            mem::Seat(0)==proof->local&&physical.actor.Matches(physical.body)&&
            SeatCurrent(copy,false)&&animation::retained.load()==proof;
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
template<class Resolve,class Invoke,class Signed>
inline void UpdateMode(actors::PartnerMode action,Resolve resolve,Invoke invoke,Signed signedDeath){
    using Action=actors::PartnerMode;
    using Step=partner_health::Step;
    const auto proof=animation::retained.load();
    if(!proof)return;
    const bool detach=action==Action::Detach;
    CurrentCopy pair{proof,ReadSeat(0),ReadSeat(1)};
    if(!pair.Current(detach))return;
    const bool terminal=!detach&&signedDeath(pair);
    if(action==Action::Terminal&&!terminal)return;
    auto& floor=proof->floor;
    const auto& copy=pair.copy;
    const auto pool=copy.component;
    const auto prior=BaseMode(pool);
    const partner_health::Body body{copy.body,copy.actor.id,pool};
    const auto step=floor.Plan(body,prior,detach,terminal);
    if(step==Step::Keep)return;
    const auto desired=step==Step::Apply?partner_health::CannotDie:floor.original;
    const auto current=[&]{
        return resolve(copy.actor.id)==copy.body&&pair.Current(detach)&&
            mem::Seat(0)==pair.physical.actor.handle&&ReadSeat(0).component==pair.physical.component;
    };
    int hp{};
    U args[]{copy.actor.id,static_cast<unsigned>(desired.code),static_cast<U>(!desired.applies)};
    if(!current()||BaseMode(pool)!=prior||
       (step==Step::Apply&&(!mem::Read(pool+0x40,hp)||hp<=0))||
       !invoke(floorPins::Mode,3,args)||!pair.Current(detach)){++modeRefused;return;}
    if(desired.minimum!=1){
        U threshold[]{copy.actor.id,static_cast<unsigned>(desired.minimum)};
        if(!current()||BaseMode(pool)!=partner_health::Mode{desired.code,1,desired.applies}||
           !invoke(floorPins::Threshold,2,threshold)||!pair.Current(detach)){++modeRefused;return;}
    }
    if(BaseMode(pool)!=desired){++modeRefused;return;}
    if(step==Step::Apply){floor.Applied(body);++modeApplied;}
    else{floor.owned=false;++modeRestored;}
}
inline void PartnerMode(void* vm,actors::PartnerMode action){
    if(!vm||(action==actors::PartnerMode::Terminal&&coop_death::channel.Active()==coop_death::Mode::Idle)||
       !r15_context::OwnsIdleFrame())return;
    UpdateMode(action,[](U id){
        return Physical()==mem::Resolve(mem::Seat(0))?NamedCopy(id):0;
    },[vm](const auto& pin,U count,const U* args){
        U result[2]{};
        return r15_context::OwnsIdleFrame()&&nr_enemy::GuardedNative(
            reinterpret_cast<nr_enemy::Native>(mem::game+pin.rva),result,count,args,vm);
    },[](const CurrentCopy& pair){return pair.Released();});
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
                 Ptr caller=0,int force=-1,void (*sample)(Ptr,partner_health::Route&)=ModeAtHit){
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
                if(sample)sample(component,r);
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
