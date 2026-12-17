// SPDX-License-Identifier: GPL-3.0-only
inline std::atomic<Life> patientLife{};
inline std::atomic<U> secondaryPatient{},heldSecondary{};
inline bool LiveLife(const Life& life,U component){
    if(!life.Valid()||Closing(life.card.start,true))return false;
    // Re-resolve the sealed handle directly. Seat publication and the
    // encounter query can both disappear while this physical life is live.
    const auto seat=Snapshot().physical;
    const auto published=mem::Seat(0);
    const auto physical=Physical();
    Ptr primary{},down{},table{};
    if((published.slot&&published!=seat.actor.handle)||(physical&&physical!=life.body)||
       !seat.actor.Matches(life.body)||!mem::Read(life.body+0x610,primary)||!primary||
       !mem::Read(primary,table)||table!=mem::game+guest_combat::HealthVtable)return false;
    if(component==life.primary)down=life.secondary;
    else if(!mem::Read(life.body+0x2010,down)||!down||!mem::Read(down,table)||
            table!=mem::game+guest_combat::HealthVtable)return false;
    if(!life.SameActor(seat.actor.id,seat.actor.handle.slot,seat.actor.handle.generation,seat.body,primary,down))return false;
    // During detach the task query can fail for one frame. Positive evidence
    // of a different encounter always wins, even if the object address repeats.
    return life.SameCard(CurrentCard())&&seat.actor.Matches(life.body)&&!Closing(life.card.start,true);
}
inline bool SealPatient(U binding,U episode,const coop_revive::LocalBody& local){
    const auto p=Snapshot();const auto& seat=p.physical;
    Life life{binding,episode,local.id,local.entry,seat.body,seat.component,0,local.generation,p.place};
    if(!local||!SeatCurrent(seat,true)||p.binding!=binding||!life.Valid()||!mem::Read(seat.body+0x2010,life.secondary)||
       !(LiveLife)(life,life.primary)||!p.place.Matches(CurrentCard(),false)||
       (life.secondary&&!(LiveLife)(life,life.secondary)))return false;
    patientLife.store(life);secondaryPatient=life.secondary;return true;
}
inline bool PatientGuard(U component,U now,PatientWrite op){
    if(!component||(component!=ownerComponent.load()&&component!=secondaryPatient.load()))return false;
    const auto view=coop_revive::channel.Inspect(now);
    if(!view.localDown)return false;
    return ProtectedWrite(patientLife.load(),view,component,op,[&](const Life& life){return (LiveLife)(life,component);});
}
