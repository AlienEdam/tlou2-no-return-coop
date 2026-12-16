// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The actor manager owns the lifetime.
// A write validates the retained handles and pools without a scene, task,
// presentation lease, or standing revive cache.
inline U (*partnerHitId)(U life){};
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
    animation::OwnershipPtr proof{};
    bool held{};

    using Owner=partner_health::Owner;
    PartnerWrite(Ptr component,float amount,partner_health::Operation op,Ptr actor=0,U hit=0){
        if(!component)return;
        const auto incoming=GetLastError();
        proof=animation::retained.load();
        if(proof)held=partner_health::Inspect(proof->components,component,op,amount,[&]{
            // Capture once, before resolving a body that can move between reads.
            if(!record.component)record={hit?hit:partnerHitId?partnerHitId(proof->serial):0,component,
                partnerComponent.load(),{},{},amount,partner_health::Name(op),"partner ownership unverified"};
            return Check(actor,op);
        });
        SetLastError(incoming);
    }
    // A detached address alone proves nothing. Require a live, distinct
    // actor and the exact same component on that actor before and after.
    bool Other(const guest_combat::Actor& actor,bool player)const{
        if(!actor.id||actor.handle==proof->partner)return false;
        const auto body=mem::Resolve(actor.handle);
        Ptr primary{},table{},pool{},again{};
        int hp{};
        if(!body||!actor.Matches(body)||!mem::Read(body+0x610,primary)||!primary||
           !mem::Read(primary,table)||table!=mem::game+guest_combat::HealthVtable||
           !mem::Read(primary+0x40,hp)||hp<=0)return false;
        const auto offset=primary==record.component?0x610:0x2010;
        if(!player&&offset!=0x610)return false;
        return mem::Read(body+offset,pool)&&pool==record.component&&
            mem::Read(pool,table)&&table==mem::game+guest_combat::HealthVtable&&
            mem::Read(body+0x610,again)&&again==primary&&mem::Read(body+offset,again)&&again==pool&&
            actor.Matches(body);
    }
    bool Recycled(const Seat& copy)const{
        // A new seat generation may already be published before retirement.
        if(copy.actor.handle!=proof->partner)return Other(copy.actor,true)&&SeatCurrent(copy,false);
        Ptr primary{},secondary{};
        const auto detached=[&]{
            return mem::Read(copy.body+0x610,primary)&&primary==copy.component&&primary!=record.component&&
                mem::Read(copy.body+0x2010,secondary)&&secondary!=record.component;
        };
        if(!detached())return false;
        const auto local=ReadSeat(0);
        if(!local.body)return false;
        if(Other(local.actor,true)&&mem::Seat(0)==local.actor.handle)return detached()&&SeatCurrent(copy,false);
        for(unsigned i=0;i<enemy_animation::Slots;++i){
            enemy_animation::Map row{};
            if(!enemy_animation::GetMap(i,row)||!row.handle)continue;
            if(Other({{row.handle,row.generation,0},row.id},false))return detached()&&SeatCurrent(copy,false);
        }
        return false;
    }
    Owner Check(Ptr actor,partner_health::Operation op){
        const auto body=mem::Resolve(proof->partner);
        const auto component=record.component;
        const auto before=animation::ReadPools(body);
        if(!body||!before.Owns(component)){
            const auto seat=ReadSeat(1);
            if(seat.body&&Recycled(seat)&&animation::retained.load()==proof){
                record.before={};record.decision="verified different actor";
                return Owner::Other;
            }
            return Owner::Unverified;
        }
        if(actor&&actor!=body)return Owner::Unverified;
        record.before=before;
        CurrentCopy identity{proof};
        if(!identity.Resolve()||identity.copy.body!=body){
            record.decision=identity.physical.body?"seat or component changed":"physical seat unavailable";
            return Owner::Unverified;
        }
        const auto& physical=identity.physical;
        const auto& copy=identity.copy;
        const auto handle=proof->partner;
        const auto localPools=animation::ReadPools(physical.body),current=animation::ReadPools(copy.body);
        const partner_health::Gate gate{
            {physical.actor.handle.slot,physical.actor.handle.generation,physical.body,localPools},
            {handle.slot,handle.generation,body,current},
            proof->local.slot,proof->local.generation,handle.slot,handle.generation,true,false};
        Ptr table{},again{};
        if(!gate.Protect(component)||!mem::Read(component,table)||table!=mem::game+guest_combat::HealthVtable||
           !mem::Read(body+(current.primary==component?0x610:0x2010),again)||again!=component||
           !SeatCurrent(copy,false)||!identity.Current())return Owner::Unverified;
        record.before=current;
        // A signed terminal for this exact pair ends live-owner protection.
        if(op!=partner_health::Operation::Reaction&&identity.Released()&&identity.Current()&&
           mem::Read(body+(current.primary==component?0x610:0x2010),again)&&again==component){
            record.decision="signed owner terminal";
            return Owner::SignedTerminal;
        }
        record.decision=partner_health::Withhold(op,record.debit)?"owner controls HP":
            op==partner_health::Operation::Reaction?"stock reaction":"nonlethal write";
        return Owner::Partner;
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
