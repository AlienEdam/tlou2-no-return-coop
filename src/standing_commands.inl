// SPDX-License-Identifier: GPL-3.0-only
// Inside Api. Keep the stock and fallback command paths together.
bool Ready(const Request& r,unsigned issued=2)const{
    for(unsigned i=0;i<2;++i)if(i!=issued){
        bool complete{};
        const auto seen=ScanRole(r,i,actors[i].id,bodies[i],3,&complete,false,scene.assets[i]);
        ObserveScan(r,i,actors[i].id,bodies[i],3,complete,seen);
        if(!complete)return false;
    }
    return true;
}
std::array<Request,2> sent{};
bool Issue(unsigned i,const Request& r,float phase,Instance& token,auto current){
    const bool track=r.cue.move.action==standingMove&&StandingShared(r.scope);
    const bool accepted=script.PlayLayer(token.actor,token.clip,&reference,phase,.08f,[&]{
        if(!current())return false;
        if(track)sent[i]=r;
        token.started=GetTickCount64();return true;
    },&token.command);
    ObserveRole(r,i,"issued",accepted,token.command);
    return accepted;
}
template<class Cursor> static void Bind(Instance& token,const Cursor& c,bool borrowed){
    token.instance=c.instance;token.sampler=c.sampler;token.art=c.art;token.data=c.data;
    token.phase=c.phase;token.borrowed=borrowed;token.unconfirmed=false;
}
bool Submit(unsigned i,const Request& r,float phase,Instance& token){
    const auto current=[&]{
        return LiveActors(r)&&Compatible(r)&&!unreadable&&
            Channel().Fallback(GetTickCount64()).Same(r);
    };
    if(sent[i].SameMove(r)||!current())return false;
    const auto clip=token.clip;
    bool complete{};
    const auto prior=ScanRole(r,i,token.actor,token.body,0,&complete,false,token.asset);
    ObserveScan(r,i,token.actor,token.body,0,complete,prior);
    if(!complete)return false;
    if(prior){
        if(!prior->instance||!prior->sampler||std::abs(prior->phase-phase)>.10f)return false;
        Bind(token,*prior,true);return true;
    }
    if(!Issue(i,r,phase,token,current))return false;
    token.unconfirmed=true;
    const auto after=ScanRole(r,i,token.actor,token.body,1,&complete,false,token.asset);
    ObserveScan(r,i,token.actor,token.body,1,complete,after);
    if(complete&&after&&after->instance&&after->sampler)Bind(token,*after,false);
    else if(!(token.instance=scene.LayerId(r,i,token.actor,token.body))){
        ObserveRole(r,i,"fallback missing layer",token.command);
        if(actors[i].Matches(token.body))script.Fade(token.actor,clip,0.f);
        return false;
    }
    return true;
}
std::optional<float> SampleStanding(unsigned i,const Request& r,Instance& token,Id now,bool* complete=nullptr){
    if(!Same(i,r)||actors[i].id!=token.actor||actors[i].handle.slot!=token.slot||
       actors[i].handle.generation!=token.generation){token.replaced=true;return {};}
    token.body=bodies[i];
    const auto sample=ScanRole(r,i,token.actor,token.body,4,complete,false,token.asset);
    if(!sample||!sample->instance||!sample->sampler)return {};
    if(token.unconfirmed){
        if(!token.Owns(sample->instance,r.cue.move.clips[i],now)){token.replaced=true;return {};}
        Bind(token,*sample,false);
    }
    if(!token.Same(sample->instance,sample->sampler,sample->art,sample->data,sample->phase)){
        token.replaced=true;return {};
    }
    return token.phase=sample->phase;
}
void Watch(const Request& r,Id until,const std::array<Instance,2>& commands){
    // A stock takeover closes the old watch. Reopen from the commands,
    // even when the scene has since been cleared.
    scene.assets={commands[0].asset,commands[1].asset};
    scene.Watch(r,actors,bodies,until);
}
bool Play(unsigned i,const Request& r,float phase,Playback& playback,bool retrying){
    const auto clip=r.cue.move.clips[i];
    auto& issued=playback.issued[i];
    issued.retryable=false;
    const auto current=[&]{
        End why{};
        return LiveActors(r)&&
            Channel().Visual(GetTickCount64(),why).Same(r)&&
            (!retrying||StillHeld(r,actors[0]));
    };
    if(sent[i].SameMove(r)){ObservePlayback(r,i,"play already issued",retrying);return false;}
    if(!current()){ObservePlayback(r,i,"play no longer current",retrying);return false;}
    // Standalone stock moves can start without a prepared bite. Keep
    // their original exact-name path independent of standing playback.
    if(!issued.asset){
        issued={actors[i].id,actors[i].handle.slot,bodies[i]};
        issued.generation=actors[i].handle.generation;
        issued.clip=clip;
    }
    bool accepted{};
    const auto cancel=[&]{
        unsigned guard=0;
        const auto test=[&](bool ok){if(ok)++guard;return ok;};
        // Pin the new layer before yielding, even if its sampler isn't ready.
        if(test(accepted)&&test(r.local)&&test(r.cast.successor)&&test(StandingShared(r.scope))&&
           test((issued.instance=scene.LayerId(r,i,issued.actor,issued.body))!=0)){
            ObserveRole(r,i,"pending layer",obs::Tag(issued.instance),issued.command);
            const auto now=GetTickCount64();
            const auto fill=Channel().Fallback(now,&r);
            std::array<float,2> seconds{};
            if(test(fill.cue.standing)&&test(fill.cue.elapsed<=AcquireMs)&&test(Check(fill,false,false)==End::None)&&
               test(Fit(fill,seconds,fill.cue.elapsed)==FitResult::Clear)&&test(Ready(fill,i))&&
               test(Channel().Fallback(GetTickCount64(),&r).Same(fill))&&
               test(playback.FitCommands(fill.cue.move,actors,bodies,scene.assets))){
                ObserveRole(fill,i,"retained",guard,issued.command);
                issued.retained=true;
                Note(now,fill,Event::Layer,End::None,i,static_cast<unsigned>(Layer::Issued),"stock command pending");
                return true;
            }
            Unwatch();
            issued.instance=0;
        }
        ObserveRole(r,i,"retention refused",guard+1,issued.command);
        const bool cancelled=actors[i].Matches(issued.body)&&script.Fade(issued.actor,clip,0.f);
        ObserveRole(r,i,"cancel",cancelled,issued.command);
        Note(GetTickCount64(),r,Event::Cleanup,End::None,i,
             static_cast<unsigned>(cancelled?Cleanup::CancelDispatched:Cleanup::CancelFailed));
        return cancelled;
    };
    bool invalid=false;
    unsigned pass=0;
    const bool ok=StartRole(issued,[&](bool& complete){
        const auto seen=ScanRole(r,i,issued.actor,issued.body,pass,&complete);
        ObserveScan(r,i,issued.actor,issued.body,pass++,complete,seen);
        return seen;
    },[&](bool& submitted){
        accepted=Issue(i,r,phase,issued,[&]{
            submitted=current();invalid=!submitted;return submitted;
        });
        return accepted;
    },cancel);
    // Exact stock starts keep a matching local fit only after both
    // samplers prove it. A changed fit cannot displace stock playback.
    if(ok&&i==1&&r.cast.successor&&!issued.asset&&r.localFit[0]&&
       r.localFit[0].name==r.cue.move.clips[0]&&r.localFit[1].name==clip)
        playback.FitCommands(r.cue.move,actors,bodies,r.localFit);
    ObserveRole(r,i,"play result",ok,issued.command);
    if(invalid)issued.retryable=false;
    return ok;
}
