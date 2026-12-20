// SPDX-License-Identifier: GPL-3.0-only
// VM placement, live role checks and ownership of the two independent layers.
StandingScene scene{};
using Pose=bystander::Pose;
using Paths=std::array<std::array<Pose,5>,2>;
bool unreadable{},stockPair{};
std::array<victim_roots::Action,2> selected{};
bool Compatible(const Request& r){
    const char* failed{};
    const auto reject=[&](const char* why){
        Note(GetTickCount64(),r,Event::End,End::Replaced,0,0,why);
        return false;
    };
    const auto victim=scene.Read(actors[0],bodies[0],true,failed);
    const auto enemy=scene.Read(actors[1],bodies[1],false,failed);
    unreadable=!victim||!enemy;
    stockPair=false;
    if(unreadable){
        // Wait for a stable pair before dispatch. Once submitted, a missing
        // read alone does not contradict the exact bound sampler.
        if(!Same(0,r)||!Same(1,r))return reject(failed);
        const auto& other=victim?victim:enemy;
        if(!other)return true;
        if(!other->instance)return false;
        const auto& prior=selected[victim?0:1];
        if(prior.instance&&other->name==prior.name&&prior!=*other)return false;
        std::array<mem::Handle,4> roles{};
        return (other->name==r.bite.hold||other->name==standingMove)&&
            mem::Read(other->instance+0x1108,roles)&&vr::SameHandle(roles[0],actors[1].handle)&&
            vr::SameHandle(roles[1],actors[0].handle)&&vr::NoActor(roles[2])&&vr::NoActor(roles[3]);
    }
    if(!victim->instance&&!enemy->instance)return !r.local&&!selected[0].instance;
    if(!victim->instance)return reject("empty victim handle, attacker still active");
    if(!enemy->instance)return reject("empty attacker handle, victim still active");
    if(!paired_down::Linked(*victim,*enemy)||victim->name!=enemy->name||victim->lineage!=enemy->lineage)
        return reject("conflicting controller pair");
    for(const auto* action:{&*victim,&*enemy}){
        std::array<mem::Handle,4> roles{};
        if(!mem::Read(action->instance+0x1108,roles)||!vr::SameHandle(roles[0],actors[1].handle)||
           !vr::SameHandle(roles[1],actors[0].handle)||!vr::NoActor(roles[2])||!vr::NoActor(roles[3]))
            return reject("standing participants changed");
    }
    const auto& old=r.cast;
    if(victim->name==standingMove){
        std::array<Id,2> clips{};
        if(!vr::RoleClip(victim->definition,1,clips[0])||!vr::RoleClip(enemy->definition,0,clips[1])||
           clips!=standingClips||(r.local&&!victim_roots::Follows(victim->lineage,old.lineage)))
            return reject("conflicting finisher");
    }else{
        const auto* hold=::standalone::deadly_bite::Definition(victim->name);
        if(!hold||hold->move!=standingMove||victim->name!=r.bite.hold||(r.local&&(old.move.action!=victim->name||
           old.patientAction!=victim->instance||old.holderAction!=enemy->instance||
           old.patientGeneration!=victim->generation||old.holderGeneration!=enemy->generation||
           old.lineage!=victim->lineage)))return reject("different hold");
    }
    const std::array<victim_roots::Action,2> current{*victim,*enemy};
    if(selected[0].instance&&current!=selected&&
       (selected[0].name==standingMove||victim->name!=standingMove||
        !victim_roots::Follows(victim->lineage,selected[0].lineage)))return reject("controller replaced");
    if(tracks::Current(actors[0],bodies[0],true)!=victim||tracks::Current(actors[1],bodies[1],false)!=enemy)return false;
    selected=current;stockPair=victim->name==standingMove;
    return true;
}
FitResult Fit(const Request& r,std::array<float,2>& seconds,Id age){
    const auto& clips=r.cue.move.clips;
    const bool preparing=!r.bite.at;
    if(!preparing&&unreadable)return FitResult::Wait;
    const auto missing=preparing?FitResult::Refuse:FitResult::Wait;
    Paths paths{};
    for(unsigned i=0;i<2;++i){
        seconds[i]=script.Seconds(actors[i].id,clips[i]);
        if(!bystander::Duration(seconds[i]))return missing;
        if(!preparing&&std::abs(seconds[i]-r.bite.seconds[i])>.06f)return FitResult::Refuse;
        if(!scene.Rig(bodies[i],clips[i],seconds[i]))return FitResult::Refuse;
        if(!by::Displayed(actors[i],bodies[i],paths[i][0])||!bystander::ValidPose(paths[i][0]))return missing;
    }
    const float elapsed=static_cast<float>(age)*.001f;
    if(preparing){
        bystander::MoveReference alignment{};float solved{};
        if(!bystander::SamplePlacedReference(alignment,paths[0][0],0.f,seconds[0],solved,
            [&](float phase,Pose& offset){return script.Aligned(actors[0].id,clips[0],{},phase,offset);}))return missing;
        reference=*alignment.world;
    }else reference=r.bite.reference;
    if(!bystander::ValidPose(reference))return FitResult::Refuse;
    for(unsigned i=0;i<2;++i){
        bystander::ClipRoot root{};
        const auto sample=[&](float phase,Pose& offset){return script.Aligned(actors[i].id,clips[i],{},phase,offset);};
        for(unsigned j=1;j<paths[i].size();++j){
            const auto phase=bystander::Phase(std::lerp(elapsed,seconds[i],float(j-1)/3.f),seconds[i]);
            if(!root.World(reference,phase,sample,paths[i][j]))return missing;
        }
        // Keep the currently displayed heading, including a wall grip. Never
        // pull a role across the victim or mirror a blocked approach.
        if(!::standalone::pair_alignment::SamePlayerPose(paths[i][0],paths[i][1],.30f*.30f,.9659258f))
            return FitResult::Refuse;
    }
    Pose actual{},placed{};
    if(!::standalone::pair_alignment::Relative(paths[0][0],paths[1][0],actual)||
       !::standalone::pair_alignment::Relative(paths[0][1],paths[1][1],placed)||
       actual.position[0]*placed.position[0]+actual.position[2]*placed.position[2]<0)return FitResult::Refuse;
    return scene.Clearance(script.context,r,bodies,paths);
}
bool Ready(const Request& r)const{
    for(unsigned i=0;i<2;++i){
        bool complete{};
        tracks::Sample(bodies[i],r.cue.move.clips[i],&complete);
        if(!complete)return false;
    }
    return true;
}
template<class Cursor> static void Bind(Instance& token,const Cursor& c,bool borrowed){
    token.instance=c.instance;token.sampler=c.sampler;token.art=c.art;token.data=c.data;
    token.phase=c.phase;token.borrowed=borrowed;token.unconfirmed=false;
}
bool Submit(unsigned i,const Request& r,float phase,Instance& token){
    const auto current=[&]{
        End why{};
        return Same(0,r)&&Same(1,r)&&!::standalone::actors::departing&&Compatible(r)&&!unreadable&&
            coop_revive::channel.Visual(GetTickCount64(),why).Same(r);
    };
    if(!current())return false;
    const auto clip=r.cue.move.clips[i];
    token={actors[i].id,actors[i].handle.slot,bodies[i]};
    token.generation=actors[i].handle.generation;
    bool complete{};
    const auto prior=tracks::Sample(token.body,clip,&complete);
    if(!complete)return false;
    if(prior){
        if(!prior->instance||!prior->sampler||std::abs(prior->phase-phase)>.10f)return false;
        Bind(token,*prior,true);return true;
    }
    if(!script.PlayLayer(token.actor,clip,&reference,phase,.08f,current))return false;
    token.unconfirmed=true;
    // Only a unique instance created inside this call is ours to fade.
    const auto after=tracks::Sample(token.body,clip,&complete);
    if(complete&&after&&after->instance&&after->sampler)Bind(token,*after,false);
    return true;
}
std::optional<float> SampleStanding(unsigned i,const Request& r,Instance& token,Id now){
    if(!Same(i,r))return {};
    token.body=bodies[i];
    const auto sample=tracks::Sample(token.body,r.cue.move.clips[i]);
    if(!sample||!sample->instance||!sample->sampler)return {};
    if(token.unconfirmed){
        // Elapsed time and a matching name do not prove authorship. Observe
        // the eventual draw, but leave this instance to its original writer.
        Bind(token,*sample,true);
        Note(now,r,Event::Layer,End::None,i,static_cast<unsigned>(Layer::Borrowed),"delayed sampler, observe only");
    }
    if(!token.Same(sample->instance,sample->sampler,sample->art,sample->data,sample->phase)){
        token.replaced=true;return {};
    }
    return token.phase=sample->phase;
}
void Watch(const Request& r,Id until){scene.Watch(r,actors,bodies,until);}
void Unwatch(){scene.Close();selected={};unreadable=stockPair=false;}
bool Visible(unsigned i,const Request& r,const Instance& token)const{return scene.Visible(i,r,token);}
