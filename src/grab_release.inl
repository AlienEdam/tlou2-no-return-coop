// SPDX-License-Identifier: GPL-3.0-only
// The sender has closed ordinary publication through the signed sequence.
// This runs once on the observer VM. Remove position-only ownership too.
inline bool ReleaseGrab(const clips::Script& game,const grab_replay::Request& r,
                        const Pair& p,bool host){
    const auto& m=r.cue.move;
    const Target target{m.spawner,host?m.otherEnemy:m.ownerEnemy,host?m.ownerEnemy:m.otherEnemy,m.occurrence};
    const auto prior=[&](Id scope,const Stage& s,Id wire){
        return scope==r.scope&&!s.victim&&s.target==target&&wire<=r.cue.through;
    };
    const auto lease=drawing.load();
    const auto& ref=referencePlayback.draw;
    const bool oldLease=lease&&prior(lease->scope,lease->stage,lease->wire)&&
        lease->playerHandle==p.attacker.handle&&lease->infectedHandle==p.defender.handle;
    const bool oldActive=active.scope&&prior(active.scope,active.stage,active.wire)&&active.actors==p;
    const bool oldRef=ref.scope&&!ref.rescue&&prior(ref.scope,ref.stage,ref.wire)&&ref.pair==p;
    // A different writer can block the bite without owning the old position.
    // Drop also unpublishes, so never use it over a newer or foreign lease.
    if(oldLease)Unpublish();
    if(oldActive&&(!lease||oldLease))Drop(game,true);
    if(oldRef)EndReference(game,false);
    if(current&&prior(r.scope,current->frame.move,current->frame.sequence))current.reset();
    handbacks.CancelGrab(r.scope,target,p.attacker.handle,p.defender.handle,r.cue.through);
    grab_replay::receiver.Retire(r.scope,r.cue.through);
    if(active.scope||ref.scope||(lease&&!oldLease)||current)return false;
    return !Repairing()&&grab_replay::receiver.Clean(r.scope);
}
