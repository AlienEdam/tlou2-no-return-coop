// SPDX-License-Identifier: GPL-3.0-only
// Inside Driver. Only the VM may start layers. Advertising acceptance and
// witnessing a completed pose are separate operations on the same incident.
template<class Api,class Channel>
bool StandingTick(Api& api,Channel& channel,const Request& next,Id now,Id transit){
    const auto finish=[&](End why){Stop(api,channel,now,why);return false;};
    const Id elapsed=next.cue.elapsed+(next.local?0:transit+LocalObservationAge(now,next.received));
    if(!play.mask){
        if(elapsed>AcquireMs||Cleaning())return finish(End::Stale);
        const auto setup=api.Fit(next,play.seconds,elapsed);
        if(setup==FitResult::Wait)return false;
        if(setup!=FitResult::Clear)return finish(End::Missing);
        play.request=next;
        const auto total=next.local?play.Length():(std::min)(next.cue.length,play.Length());
        if(elapsed>=total)return finish(End::Stale);
        play.deadline=now+total-elapsed;
        play.confirmBy=now+AcquireMs-elapsed;
        // Preflight both scans before issuing either command. A scan can be
        // retried. A layer command (even one without a receipt) cannot.
        if(!api.Ready(next))return false;
        for(unsigned i=0;i<2;++i){
            const auto roleMs=static_cast<Id>(std::ceil(play.seconds[i]*1000.f));
            if(elapsed>=roleMs)return finish(End::Stale);
            play.until[i]=now+roleMs-elapsed;
            auto& token=play.issued[i];
            const bool accepted=api.Submit(i,next,static_cast<float>(elapsed)*.001f/play.seconds[i],token);
            if(accepted||token.instance||token.unconfirmed)play.mask|=1u<<i;
            const auto layer=!accepted?Layer::Missing:token.borrowed?Layer::Borrowed:Layer::Issued;
            Note(now,next,Event::Layer,End::None,i,static_cast<unsigned>(layer),
                token.unconfirmed?"accepted, waiting for sampler":nullptr);
            if(!accepted)return finish(End::Failed);
        }
        // Only a verified stock successor with both samplers can take the
        // original r682 transition. Signed playback alone buys no time.
        const bool verified=api.stockPair&&play.issued[0].instance&&play.issued[1].instance;
        if(next.local&&!channel.StartVisual(next,now,play.Length(),verified))return finish(End::Replaced);
        Note(now,next,Event::Start,End::None,play.Length(),static_cast<unsigned>(elapsed));
        api.Watch(next,play.confirmBy);
        return true;
    }
    // Never reset deadlines or issue again on a signed repeat. Victim and
    // attacker can end on different frames, including a borrowed stock layer.
    if(now>=play.deadline)return finish(End::Bound);
    bool stock=next.local&&api.stockPair&&!next.cast.successor&&elapsed<AcquireMs&&play.mask==3;
    for(unsigned i=0;i<2;++i){
        const unsigned bit=1u<<i;
        if(!(play.mask&bit))continue;
        auto& token=play.issued[i];
        const auto phase=api.SampleStanding(i,next,token,now);
        if(token.replaced)return finish(End::Replaced);
        stock=stock&&phase.has_value();
        if(!(play.confirmed&bit)){
            if(now>play.confirmBy)return finish(End::Missing);
            if(phase&&api.Visible(i,next,token)){
                play.confirmed|=bit;
                Note(now,next,Event::Layer,End::None,i,static_cast<unsigned>(Layer::Visible));
            }
        }
        if(!(play.confirmed&bit)&&now>=play.confirmBy)return finish(End::Missing);
        if(now>=play.until[i]||(phase&&*phase>=1.f)){
            if(!(play.confirmed&bit))return finish(End::Missing);
            play.mask&=~bit;play.ended|=bit;
            Retire(i,now);Clean(api,now);
        }
    }
    if(stock&&play.mask==3&&!channel.StartVisual(next,now,play.Length()))return finish(End::Replaced);
    return play.mask?true:finish(End::Complete);
}
