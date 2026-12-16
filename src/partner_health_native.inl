// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The actor manager owns the lifetime.
namespace floorPins=::standalone::retail::partner_floor;
inline partner_health::Hit (*partnerHitId)(U life){};
inline std::atomic<U> modeApplied{},modeRestored{},modeRefused{};
inline std::atomic<U> modeAttempts{},modeNoIdentity{},modeNoVm{},modeUnreadable{},modeSelective{},modeUncovered{};
struct CurrentCopy {
    animation::OwnershipPtr proof{};
    Seat physical{},copy{};
    mem::Handle removal{};
    bool Current(bool detach)const{
        unsigned first{},second{};
        Ptr other{};
        if(removal.slot){
            if(!detach||actors::retiring||copy.actor.handle!=removal)return false;
        }else{
            if(!proof||!proof->place.start||!proof->ticket||copy.actor.handle!=proof->partner)return false;
            if(!detach&&(!native_join::shared.actorAllowed||native_join::shared.actorAttempt!=proof->ticket||
                         actors::departing||physical.actor.handle!=proof->local))return false;
        }
        return
            physical.body&&copy.body&&physical.body!=copy.body&&physical.component!=copy.component&&
            physical.actor.id!=copy.actor.id&&copy.actor.id==nr_runner::Sid("player-2")&&
            mem::Read(physical.body+0x5528,first)&&!first&&mem::Read(copy.body+0x5528,second)&&second==1&&
            mem::Read(physical.body+0x2010,other)&&other!=copy.component&&
            mem::Seat(0)==physical.actor.handle&&physical.actor.Matches(physical.body)&&SeatCurrent(copy,false)&&
            (removal.slot?actors::cleanupOnly==removal:animation::retained.load()==proof);
    }
    bool Released(const coop_death::Channel& scene,const player_shots::Channel& shots,const nr_enemy::Link& link)const{
        // The signed bodies identify generations, even when the render slot
        // momentarily cannot resolve. Only Current can authorize a mode call.
        if(!proof||animation::retained.load()!=proof||!link.enabled||link.run!=proof->place.start)return false;
        const auto key=scene.State().key;
        const auto binding=shots.CleanupBodies();
        const auto& context=binding.context;
        const auto matches=[](const auto& body,mem::Handle handle){
            return body&&body.entry==handle.slot&&body.generation==handle.generation;
        };
        if(context.scene!=native_join::Scene::Encounter||context.place!=proof->place||
           !matches(binding.bodies.local,proof->local)||!matches(binding.bodies.remote,proof->partner)||
           binding.bodies.remote.id!=nr_runner::Sid("player-2")||
           context.link.hostBoot!=link.hostBoot||context.link.joinBoot!=link.joinBoot||context.link.host!=link.host)return false;
        const auto peer=context.peerIncarnation;
        const auto mine=binding.incarnation;
        const std::array<U,2> pair=link.host?std::array<U,2>{mine,peer}:std::array<U,2>{peer,mine};
        return partner_health::OwnerTerminal(key,link,pair)&&scene.State().key==key;
    }
    bool Released()const{
        return coop_death::channel.Active()!=coop_death::Mode::Idle&&
            Released(coop_death::channel,player_shots::channel,enemies::CurrentLink());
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
// Same health method as the character native, targeted at each current
// component. The wrapper alone selects only the primary. Never write HP.
inline bool SetPartnerMode(Ptr pool,partner_health::Mode desired){
    if(!r15_context::OwnsIdleFrame()){++modeNoVm;return false;}
    __try{
        using Set=void(__fastcall*)(Ptr,int,bool);
        reinterpret_cast<Set>(mem::game+floorPins::SetMode.rva)(pool,desired.code,desired.applies!=0);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
template<class Resolve,class Invoke,class Signed,class Read=decltype(&BaseMode)>
inline bool UpdateMode(actors::PartnerMode action,Resolve resolve,Invoke invoke,Signed signedDeath,
                       const animation::OwnershipPtr& proof,Read read=BaseMode){
    const bool removing=action==actors::PartnerMode::Removal;
    const bool detach=action!=actors::PartnerMode::Refresh;
    const auto missing=[](){++modeNoIdentity;return false;};
    const auto removal=removing?actors::cleanupOnly:mem::Handle{};
    if(removing ? !removal.slot : !proof)return missing();
    CurrentCopy pair{proof,ReadSeat(0),ReadSeat(1),removal};
    if(!detach&&!proof->terminal&&signedDeath(pair))proof->terminal=true;
    if(!pair.Current(detach))return missing();
    const bool release=detach||proof->terminal;
    const auto desired=release?partner_health::PlayerDefault:partner_health::CannotDie;
    const auto& copy=pair.copy;
    Ptr secondary{};
    if(!mem::Read(copy.body+0x2010,secondary))return missing();
    const auto verified=[&]{
        Ptr second{},other{},table{};
        return resolve(copy.actor.id)==copy.body&&pair.Current(detach)&&
            ReadSeat(0).component==pair.physical.component&&
            mem::Read(copy.body+0x2010,second)&&second==secondary&&
            (!second||(second!=pair.physical.component&&mem::Read(pair.physical.body+0x2010,other)&&
                second!=other&&mem::Read(second,table)&&table==mem::game+guest_combat::HealthVtable));
    };
    if(!verified())return missing();
    const auto apply=[&](Ptr pool){
        const auto before=read(pool);
        if(!before.Valid()){++modeUnreadable;return false;}
        if(before==desired||(removing&&before.code!=1))return true;
        if(!verified())return missing();
        if(before.code==2)++modeSelective;
        ++modeAttempts;
        if(!invoke(pool,desired)){++modeRefused;return false;}
        if(!verified()){++modeRefused;return missing();}
        if(read(pool)!=desired){++modeRefused;++modeUnreadable;return false;}
        if(release)++modeRestored;else ++modeApplied;
        return true;
    };
    const bool primaryOk=apply(copy.component);
    if(!secondary||secondary==copy.component)return primaryOk;
    // A command may synchronously relocate the actor. Never dereference a
    // cached secondary after returning from it without checking both seats.
    if(!verified())return missing();
    return apply(secondary)&&primaryOk;
}
inline bool PartnerMode(void* vm,actors::PartnerMode action,const animation::OwnershipPtr& proof){
    if((!vm&&action!=actors::PartnerMode::Removal)||!r15_context::OwnsIdleFrame()){++modeNoVm;return false;}
    return UpdateMode(action,[](U id){
        return Physical()==mem::Resolve(mem::Seat(0))?NamedCopy(id):0;
    },SetPartnerMode,[](const CurrentCopy& pair){return pair.Released();},proof);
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
    bool reaction{};
    PartnerWrite(Ptr component,float amount,partner_health::Operation op,Ptr actor=0,U hit=0,
                 Ptr caller=0,int force=-1,void (*sample)(Ptr,partner_health::Route&)=ModeAtHit,int lastFlag=-1,int secondFlag=-1){
        if(!component)return;
        reaction=op==partner_health::Operation::Reaction;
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
                if(op==partner_health::Operation::Debit){
                    r.secondFlag=secondFlag;
                    if(secondFlag>=0&&r.effectiveApplies>=0)
                        r.modeApplies=r.effectiveApplies||!secondFlag;
                }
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
        // The enclosing reaction samples primary mode at entry. When only
        // the down pool fell, no mode was sampled on that component.
        if(reaction&&record.before.hp==0&&record.before.primary==record.after.primary&&
           record.before.secondary&&record.before.secondary==record.after.secondary&&
           record.before.down>0&&record.after.down==0&&record.component!=record.after.secondary){
            record.component=record.after.secondary;
            auto& route=record.route;
            route.base={};route.effective=route.effectiveApplies=-1;route.expires=-1;
        }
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
