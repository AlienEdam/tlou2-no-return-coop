// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The actor manager owns the lifetime.
// A write validates the retained handles and pools without a scene, task,
// presentation lease, or standing revive cache.
inline U (*partnerHitId)(Ptr){};
struct CurrentCopy {
    animation::OwnershipPtr proof{};
    Seat physical{},copy{};
    bool Current()const{
        return proof&&native_join::shared.actorAllowed&&native_join::shared.actorAttempt==proof->ticket&&
            !actors::departing&&mem::Seat(1)==proof->partner&&mem::Seat(0)==proof->local&&
            copy.actor.handle==proof->partner&&physical.actor.handle==proof->local&&
            copy.actor.Matches(copy.body)&&physical.actor.Matches(physical.body)&&animation::retained.load()==proof;
    }
    bool Resolve(){
        physical=ReadSeat(0);copy=ReadSeat(1);
        return physical.body&&copy.body&&physical.body!=copy.body&&physical.actor.id!=copy.actor.id&&Current();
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
struct PartnerWrite {
    partner_health::Write record{};
    U lease{};
    mem::Handle handle{};
    bool held{};

    // The common miss (NPC or physical player) does not acquire either channel.
    PartnerWrite(Ptr component,float amount,partner_health::Operation op,Ptr actor=0,U hit=0){
        if(!component||!native_join::shared.actorAllowed.load(std::memory_order_relaxed))return;
        const auto incoming=GetLastError();
        Inspect(component,amount,op,actor,hit);
        SetLastError(incoming);
    }
    void Inspect(Ptr component,float amount,partner_health::Operation op,Ptr actor,U hit){
        CurrentCopy identity;
        identity.proof=animation::retained.load();
        if(!identity.proof)return;
        handle=identity.proof->partner;
        // A relocation can invalidate a single read, including the last
        // recheck. Retry only against the original ownership and component.
        for(unsigned attempt=0;attempt<2;++attempt){
            const auto body=mem::Resolve(handle);
            if(!body)continue;
            if(actor&&actor!=body)return;
            Ptr primary{},secondary{};
            if((!mem::Read(body+0x610,primary)||primary!=component)&&
               (!mem::Read(body+0x2010,secondary)||secondary!=component))return;
            if(!identity.Resolve()||identity.copy.body!=body)continue;
            if(Check(identity,component,amount,op,hit))return;
        }
    }
    bool Check(const CurrentCopy& identity,Ptr component,float amount,partner_health::Operation op,U hit){
        const auto& proof=identity.proof;
        const auto& physical=identity.physical;
        const auto& copy=identity.copy;
        const auto body=copy.body;
        const bool terminal=op!=partner_health::Operation::Reaction&&identity.Released();
        const auto localPools=animation::ReadPools(physical.body),current=animation::ReadPools(copy.body);
        const partner_health::Gate gate{
            {physical.actor.handle.slot,physical.actor.handle.generation,physical.body,localPools},
            {handle.slot,handle.generation,body,current},
            proof->local.slot,proof->local.generation,proof->partner.slot,proof->partner.generation,
            true,terminal};
        Ptr table{},again{};
        if(!mem::Read(component,table)||table!=mem::game+guest_combat::HealthVtable||
           !mem::Read(body+(current.primary==component?0x610:0x2010),again)||again!=component||!SeatCurrent(copy,false)||!identity.Current())return false;
        if(!current.Owns(component)||localPools.Owns(component))return false;
        lease=proof->serial;
        record={hit?hit:partnerHitId?partnerHitId(body):0,component,partnerComponent.load(),current,{},amount,partner_health::Name(op),"seat or component changed"};
        if(terminal){record.decision="signed owner terminal";return true;}
        if(!gate.Protect(component))return false;
        held=partner_health::Withhold(op,amount);
        record.decision=held?"owner controls HP":
            op==partner_health::Operation::Reaction?"stock reaction":"nonlethal write";
        return true;
    }
    ~PartnerWrite(){
        if(!lease)return;
        const auto error=GetLastError();
        if(mem::Seat(1)==handle){
            record.after=animation::ReadPools(mem::Resolve(handle));
            if(record.after.hp==0){
                const auto tick=GetTickCount64();
                partner_health::journal.Update([&](partner_health::Evidence& e){e.Lost(lease,handle.generation,tick,record);});
            }
        }
        SetLastError(error);
    }
};
