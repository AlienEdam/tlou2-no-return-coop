// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The standing revive pair is a cache for
// gestures. The current signed player binding owns the copy between refreshes.
inline U (*partnerHitId)(Ptr){};
// Resolve identity independently of the revive cache, animation lease,
// world sampling and how recently a placement was accepted.
struct CurrentCopy {
    animation::OwnershipPtr proof{};
    Seat physical{},copy{};
    bool Resolve(){
        proof=animation::retained.load();
        if(!proof||!native_join::shared.actorAllowed||Closing(proof->place.start)||
           mem::CurrentScene()!=native_join::Scene::Encounter)return false;
        physical.body=mem::Resolve(proof->local);copy.body=mem::Resolve(proof->partner);
        physical.actor=guest_combat::Identify(physical.body);copy.actor=guest_combat::Identify(copy.body);
        return physical.body&&copy.body&&physical.body!=copy.body&&physical.actor.id!=copy.actor.id&&
            physical.actor.handle==proof->local&&copy.actor.handle==proof->partner&&Current();
    }
    bool Current()const{
        return mem::Seat(1)==copy.actor.handle&&copy.actor.Matches(copy.body)&&
            mem::Seat(0)==physical.actor.handle&&physical.actor.Matches(physical.body)&&
            native_join::shared.actorAllowed&&native_join::shared.actorAttempt==proof->ticket&&
            !Closing(proof->place.start)&&animation::retained.load()==proof;
    }
    bool Released()const{
        const auto result=coop_revive::channel.PublishedResult();
        if(!result)return false;
        const auto matches=[](const auto& body,const Seat& seat){
            return body.entry==seat.actor.handle.slot&&body.generation==seat.actor.handle.generation&&body.id==seat.actor.id;
        };
        if(!matches(result->local,physical)||!matches(result->partner,copy))return false;
        const auto& view=result->view;
        const auto version=enemies::scopeVersion.load();
        const auto link=enemies::CurrentLink();
        if(!version||!link.enabled||link.run!=proof->place.start)return false;
        const auto binding=player_shots::channel.BoundBodies();
        const auto& context=binding.context;
        if(context.scene!=native_join::Scene::Encounter||context.place!=proof->place||
           context.link.hostBoot!=link.hostBoot||context.link.joinBoot!=link.joinBoot||context.link.host!=link.host)return false;
        // A held presentation can temporarily clear both observations. Its
        // last signed incarnation still belongs to these exact native handles.
        if(binding.bodies&&(!matches(binding.bodies.local,physical)||!matches(binding.bodies.remote,copy)))return false;
        const auto peer=context.peerIncarnation;
        const auto mine=binding.incarnation;
        const std::array<U,2> pair=link.host?std::array<U,2>{mine,peer}:std::array<U,2>{peer,mine};
        return partner_health::OwnerTerminal(view,link,version,coop_death::From(view),pair)&&
            result==coop_revive::channel.PublishedResult()&&version==enemies::scopeVersion.load()&&Current();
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
        handle=mem::Seat(1);
        const auto body=mem::Resolve(handle);
        if(!body||(actor&&actor!=body))return;
        Ptr primary{},secondary{};
        if((!mem::Read(body+0x610,primary)||primary!=component)&&
           (!mem::Read(body+0x2010,secondary)||secondary!=component))return;
        const auto pools=animation::ReadPools(body);
        CurrentCopy identity;
        if(!identity.Resolve()||identity.copy.body!=body||identity.copy.actor.handle!=handle)return;
        const auto& proof=identity.proof;
        lease=proof->serial;
        record={hit?hit:partnerHitId?partnerHitId(body):0,component,partnerComponent.load(),pools,{},amount,partner_health::Name(op),"seat or component changed"};
        const auto physical=ReadSeat(0),copy=ReadSeat(1);
        if(!physical.body||physical.body!=identity.physical.body||copy.body!=body)return;
        const bool terminal=op!=partner_health::Operation::Reaction&&identity.Released();
        const auto localPools=animation::ReadPools(physical.body),current=animation::ReadPools(copy.body);
        const partner_health::Gate gate{
            {physical.actor.handle.slot,physical.actor.handle.generation,physical.body,localPools},
            {handle.slot,handle.generation,body,current},
            proof->local.slot,proof->local.generation,proof->partner.slot,proof->partner.generation,
            true,terminal};
        Ptr table{},again{};
        if(!mem::Read(component,table)||table!=mem::game+guest_combat::HealthVtable||
           !mem::Read(body+(current.primary==component?0x610:0x2010),again)||again!=component||!SeatCurrent(copy,false)||!identity.Current())return;
        record.before=current;
        if(terminal){record.decision="signed owner terminal";return;}
        if(!gate.Protect(component))return;
        held=partner_health::Withhold(op,amount);
        record.decision=held?"owner controls HP":
            op==partner_health::Operation::Reaction?"stock reaction":"nonlethal write";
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
