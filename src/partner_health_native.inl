// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. The standing revive pair is a cache for
// gestures. The current signed player binding owns the copy between refreshes.
inline U (*partnerHitId)(Ptr){};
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
        const auto proof=animation::publishedBinding.load();
        if(!proof||proof->partner!=handle||!proof->place.start)return;
        lease=proof->traceId;
        record={hit?hit:partnerHitId?partnerHitId(body):0,component,partnerComponent.load(),pools,{},amount,partner_health::Name(op),"unverified encounter"};
        const auto version=enemies::scopeVersion.load();
        const auto link=enemies::CurrentLink();
        if(!version||!link.enabled||!link.hostBoot||!link.joinBoot||!link.encounter||
           link.run!=proof->place.start||Closing(link.run)||!enemies::worldActive)return;
        const auto view=coop_revive::channel.Inspect(GetTickCount64());
        const bool terminal=partner_health::OwnerTerminal(view,link,version,coop_death::From(view));
        record.decision="seat or component changed";
        const auto physical=ReadSeat(0),copy=ReadSeat(1);
        if(!physical.body||copy.body!=body||copy.actor.handle!=handle)return;
        const auto localPools=animation::ReadPools(physical.body),current=animation::ReadPools(copy.body);
        const partner_health::Gate gate{
            {physical.actor.handle.slot,physical.actor.handle.generation,physical.body,localPools},
            {handle.slot,handle.generation,body,current},
            proof->local.slot,proof->local.generation,proof->partner.slot,proof->partner.generation,
            true,terminal};
        Ptr table{},again{};
        if(!mem::Read(component,table)||table!=mem::game+guest_combat::HealthVtable||
           !SeatCurrent(copy,false)||mem::Seat(0)!=physical.actor.handle||!physical.actor.Matches(physical.body)||
           !mem::Read(body+(current.primary==component?0x610:0x2010),again)||again!=component||
           version!=enemies::scopeVersion.load()||
           proof!=animation::publishedBinding.load()||!native_join::shared.actorAllowed||Closing(link.run))return;
        record.before=current;
        if(terminal){record.decision="signed owner terminal";return;}
        if(!gate.Protect(component))return;
        held=partner_health::Withhold(op,amount);
        record.decision=held?(view.remoteDown?"signed down protected":"owner controls HP"):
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
