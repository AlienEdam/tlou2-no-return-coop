// Included inside standalone::player_throw_native. All sampling and presentation
// use the regular game frame. Twelve Weeks t2r-ext.c / bwpolicy.h clocks and drift rules.
struct FlightSample {
    Id binding{},number{},at{},frame{},lastFrame{};
    ident::Body projectile{};s::Vec previous{},transmitted{};unsigned still{};
    template<class Send> void Record(const player_throw_impact::Object& row,const Pose& pose,Id now,Id frameSerial,Send send){
        const s::Vec p{pose.v[0],pose.v[1],pose.v[2]};
        if(!native_join::ValidBody(pose)||!frameSerial||!now)return;
        if(binding!=row.ctx.binding||number!=row.number||projectile!=row.projectile||!at||LocalObservationAge(now,at)>=1000||frameSerial<lastFrame){
            *this={row.ctx.binding,row.number,now,frameSerial,frameSerial,row.projectile,p,p,0};return;
        }
        if(frameSerial==lastFrame||now<at)return;
        lastFrame=frameSerial;
        const s::Vec move{p[0]-previous[0],p[1]-previous[1],p[2]-previous[2]};previous=p;
        still=s::Squared(move)<.0001f?(std::min)(still+1u,6u):0u;
        const auto elapsed=now-at;
        if(frameSerial-frame<3||elapsed<(still>=6?200u:45u))return;
        s::Event e;e.kind=s::Kind::ThrowTrack;e.cue=row.item;e.objectId=row.number;e.start=p;
        const auto dt=static_cast<float>(elapsed)/1000.f;
        for(unsigned i=0;i<3;++i)e.direction[i]=(p[i]-transmitted[i])/dt;
        e.style=static_cast<std::uint8_t>(s::Squared(e.direction)<.25f);
        std::copy_n(pose.v.begin()+4,4,e.rotation.begin());
        at=now;frame=frameSerial;transmitted=p;
        if(s::ReadyForWire(e)&&send(row.ctx,e,now))++trackSent;
    }
};
inline std::array<FlightSample,64> flightSamples{};
inline void Pump(Id now,Id frameSerial){
    if(!image||!s::channel.Enabled()||!player_throw_impact::objects.Recent(now))return;
    const auto ctx=s::channel.Current(now);const auto bodies=s::channel.Bodies(now);
    if(!ctx.Fresh(now)||!bodies)return;
    player_throw_impact::ForEachLocalFlight(ctx,bodies.local,now,[&](const player_throw_impact::Object& row){
        const auto ptr=ident::Resolve(row.projectile);alignas(16) Pose pose{};
        if(!ptr||!World(ptr,pose))return;
        auto* slot=&flightSamples.front();
        for(auto& s:flightSamples){
            if(s.number==row.number&&s.binding==ctx.binding&&s.projectile==row.projectile){slot=&s;break;}
            if(s.at<slot->at)slot=&s;
        }
        slot->Record(row,pose,now,frameSerial,[](const auto& scope,const auto& event,Id time){return s::channel.Publish(scope,event,time);});
    });
}
enum class Correction { Hold,Steer,Place };
struct FlightCorrection {Correction kind{};s::Vec position{},velocity{};};
inline FlightCorrection Correct(const s::Event& e,const Pose& pose,unsigned ageMs,unsigned oneWayMs){
    FlightCorrection out;
    const auto transit=oneWayMs?(std::min)(300u,oneWayMs)+25u:100u;
    const auto dt=static_cast<float>((std::min)(300u,(std::min)(ageMs,300u)+transit))/1000.f;
    const bool rest=e.style!=0;float squared{};
    for(unsigned i=0;i<3;++i){
        out.position[i]=e.start[i]+e.direction[i]*dt;
        if(i==1&&!rest)out.position[i]-=4.9f*dt*dt;
        const auto gap=out.position[i]-pose.v[i];squared+=gap*gap;
        out.velocity[i]=(rest?0.f:e.direction[i])+gap/(rest?.25f:.12f);
    }
    if(rest&&squared<.15f*.15f)return out;
    if(squared>(rest?.6f*.6f:9.f)){
        out.kind=Correction::Place;out.velocity=e.direction;return out;
    }
    out.kind=Correction::Steer;
    const auto length=std::sqrt(s::Squared(out.velocity));const auto cap=rest?4.f:40.f;
    if(length>cap)for(auto& v:out.velocity)v*=cap/length;
    return out;
}
inline Result WriteFlight(Ptr process,const s::Event& e,const Pose& observed,const FlightCorrection& adjust){
    if(adjust.kind==Correction::Hold)return Result::Played;
    using Cast=Ptr(__fastcall*)(Ptr);using Place=void(__fastcall*)(Ptr,const Pose*);using Set=void(__fastcall*)(Ptr,const float*);
    __try{
        const auto physics=reinterpret_cast<Cast>(image+Physics.rva)(process);if(!physics)return Result::Pending;
        if(adjust.kind==Correction::Place){
            alignas(16) Pose p=observed;std::copy(adjust.position.begin(),adjust.position.end(),p.v.begin());p.v[3]=1.f;
            if(e.rotation!=std::array<float,4>{})std::copy(e.rotation.begin(),e.rotation.end(),p.v.begin()+4);
            reinterpret_cast<Place>(image+SetPose.rva)(process,&p);
        }
        alignas(16) const std::array<float,4> v{adjust.velocity[0],adjust.velocity[1],adjust.velocity[2],0.f};
        reinterpret_cast<Set>(image+Velocity.rva)(physics,v.data());return Result::Played;
    }__except(NR_FREEZE_FILTER(134, EXCEPTION_EXECUTE_HANDLER)){return Result::Dropped;}
}
struct FlightReceipt {Id binding{},number{},serial{},placed{},at{};ident::Body who{};};
inline std::array<FlightReceipt,64> flightReceipts{};
template<class ReadWorld,class Notify>
void ConfirmRest(const player_throw_impact::Object& obj,const s::Event& event,Id now,ReadWorld read,Notify notify){
    if(!event.style)return;
    const auto ptr=ident::Resolve(obj.projectile);alignas(16) Pose measured{};
    if(!ptr||!read(ptr,measured)||!native_join::ValidBody(measured))return;
    const s::Vec delta{measured.v[0]-event.start[0],measured.v[1]-event.start[1],measured.v[2]-event.start[2]};
    if(s::Squared(delta)<=.4f*.4f)notify(obj,event.start,now);
}
template<class ReadWorld,class Write> Result Steer(const player_throw_impact::Object& obj,const s::Event& e,
        const s::SoundAttempt& attempt,Id now,FlightReceipt& receipt,ReadWorld read,Write write){
    if(obj.phase!=player_throw_impact::Phase::Flight||obj.item!=e.cue||obj.number!=e.objectId||obj.local||!attempt.serial)return Result::Dropped;
    const bool same=receipt.number==obj.number&&receipt.binding==obj.ctx.binding&&receipt.who==obj.projectile;
    if(same&&receipt.serial>=attempt.serial){++trackStale;return Result::Dropped;}
    const auto ptr=ident::Resolve(obj.projectile);alignas(16) Pose local{};
    if(!ptr)return Result::Dropped;
    if(!read(ptr,local))return Result::Pending;
    const auto correction=Correct(e,local,attempt.ageMs,attempt.oneWayMs);
    if(correction.kind==Correction::Place&&same&&receipt.placed&&LocalObservationAge(now,receipt.placed)<120)return Result::Pending;
    const auto result=write(ptr,e,local,correction);
    if(result==Result::Pending)return result;
    const auto lastPlace=correction.kind==Correction::Place&&result==Result::Played?now:(same?receipt.placed:0);
    receipt={obj.ctx.binding,obj.number,attempt.serial,lastPlace,now,obj.projectile};
    if(result==Result::Played){
        if(correction.kind==Correction::Place)++trackPlaced;
        else if(correction.kind==Correction::Steer)++trackSteered;
        else ++trackAtRest;
    }
    return result;
}
inline Result PresentTrack(const s::Event& e,const s::BodyPair& bodies,s::SoundAttempt& attempt,Id now){
    if(!image||!bodies||e.kind!=s::Kind::ThrowTrack||!s::ReadyForWire(e))return Result::Dropped;
    const auto ctx=s::channel.Current(now);
    if(!ctx.Fresh(now)||bodies!=s::channel.Bodies(now))return Result::Dropped;
    const auto obj=player_throw_impact::objects.ByNumber(ctx,e.objectId,false,now);
    if(!obj||obj.phase==player_throw_impact::Phase::Reserved)return Result::Pending;
    if(obj.owner!=bodies.remote||!ident::Resolve(obj.owner))return Result::Dropped;
    auto* slot=&flightReceipts.front();
    for(auto& r:flightReceipts){
        if(r.number==obj.number&&r.binding==ctx.binding&&r.who==obj.projectile){slot=&r;break;}
        if(r.at<slot->at)slot=&r;
    }
    const auto result=Steer(obj,e,attempt,now,*slot,&World,&WriteFlight);
    if(result==Result::Played)ConfirmRest(obj,e,now,&World,&player_throw_impact::Settled);
    return result;
}
