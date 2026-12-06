// Included inside player_throw_native_tests, using synthetic clocks and the archived throw vectors.
inline void Flight(){
    using fixture::Need;
    using Impact=standalone::player_throw_impact::Object;
    using Phase=standalone::player_throw_impact::Phase;
    using Result=s::Presentation;
    fixture::Body bottle(502,13);
    Impact object;
    object.projectile=t::ident::BodyOf(bottle.p());object.number=12;object.ctx.binding=5;object.local=true;
    t::Pose pose{{0.f,0.f,0.f,1.f,0.f,0.f,0.f,1.f}};
    const auto closeEnough=[](float a,float b){return std::abs(a-b)<.0002f;};
    for(const auto item:{s::MolotovItem,s::SmokeBombItem,s::StunBombItem,s::PipeBombItem}){
        object.item=item;
        t::FlightSample sample;
        std::vector<s::Event> track;
        auto send=[&](const s::Context& ctx,const s::Event& e,t::Id){track.push_back(e);return ctx.binding==object.ctx.binding;};
        for(unsigned frame=1;frame<=4;++frame){
            pose.v[0]=.15f*static_cast<float>(frame-1);
            sample.Record(object,pose,1000+(frame-1)*15,frame,send);
        }
        sample.Record(object,pose,1045,4,send);
        Need(track.size()==1&&track.front().cue==item&&track.front().objectId==12&&track.front().kind==s::Kind::ThrowTrack&&
            closeEnough(track.front().direction[0],10.f)&&closeEnough(track.front().start[0],.45f)&&track.front().style==0&&
            track.front().rotation==std::array<float,4>{0,0,0,1},"three frames and 45 ms emit owner-measured flight velocity, pose and item once");
        // Unloaded game frames have no usable finite difference. Resume from the new position.
        pose.v[0]=12;
        sample.Record(object,pose,2045,14,send);
        Need(track.size()==1,"suspended owner simulation does not publish a long-interval velocity");
        sample={};track.clear();
        for(unsigned frame=1;frame<=17;++frame)sample.Record(object,pose,3000+(frame-1)*15,frame,send);
        Need(track.size()==1&&track.front().style==1&&track.front().direction==s::Vec{},"six quiet frames slow a resting throwable to the reference cadence");
        sample.Record(object,pose,3255,18,send);
        Need(track.size()==2&&track.back().style==1,"resting throwable publishes again after 200 ms");
    }
    object.local=false;object.item=s::MolotovItem;
    s::Event event;event.kind=s::Kind::ThrowTrack;event.cue=object.item;event.objectId=object.number;event.direction={10,0,0};
    pose.v[0]=0;
    const auto air=t::Correct(event,pose,0,75);
    const auto unmeasured=t::Correct(event,pose,0,0);
    const auto capped=t::Correct(event,pose,310,4000);
    Need(air.kind==t::Correction::Steer&&closeEnough(air.position[0],1)&&closeEnough(air.position[1],-.049f)&&
        closeEnough(air.velocity[0],10.f+1.f/.12f)&&closeEnough(air.velocity[1],-.049f/.12f)&&unmeasured.position==air.position,
        "airborne correction uses measured one-way time plus 25 ms, 100 ms fallback, gravity and 120 ms steering");
    Need(closeEnough(capped.position[0],3)&&closeEnough(capped.position[1],-.441f),"queue and transit time cap at 300 ms");
    event.style=1;event.direction={};
    event.start={.14f,0,0};
    Need(t::Correct(event,pose,0,100).kind==t::Correction::Hold,"resting drift below 15 cm leaves current stock physics alone");
    event.start={.5f,0,0};
    const auto rest=t::Correct(event,pose,0,100);
    Need(rest.kind==t::Correction::Steer&&closeEnough(rest.velocity[0],2.f)&&closeEnough(rest.position[1],0),"resting correction uses 250 ms steering and zero gravity");
    event.start={1,0,0};
    Need(t::Correct(event,pose,0,100).kind==t::Correction::Place,"resting drift above 60 cm updates the same live process");
    event.style=0;event.direction={25,0,0};event.start={0,0,0};
    const auto fast=t::Correct(event,pose,0,75);
    Need(fast.kind==t::Correction::Steer&&closeEnough(std::sqrt(s::Squared(fast.velocity)),40.f),"air steering is bounded to 40 units per second");
    event.start={10,0,0};event.direction={3,0,0};
    unsigned writes{};t::FlightReceipt receipt;s::SoundAttempt attempt;attempt.serial=12;attempt.ageMs=50;attempt.oneWayMs=25;
    const auto read=[&](t::Ptr p,t::Pose& out){out=pose;return p==bottle.p();};
    unsigned resting{};
    const auto landed=[&](const Impact& obj,const s::Vec& where,t::Id){Need(obj.number==12&&where==event.start,"rest confirmation retains owner landing");++resting;};
    const auto confirm=[&]{t::ConfirmRest(object,event,4110,read,landed);};
    confirm();event.style=1;confirm();event.start={.39f,0,0};confirm();
    Need(resting==1,"only an authenticated rest track matched by a fresh receiver pose within 40 cm confirms landing");
    event.style=0;event.start={10,0,0};
    const auto write=[&](t::Ptr p,const s::Event&,const t::Pose&,const t::FlightCorrection& correction){
        ++writes;Need(p==bottle.p()&&correction.kind==t::Correction::Place&&closeEnough(correction.position[0],10.3f)&&
            correction.velocity==event.direction,"large flight errors reuse the same projectile, predicted position and original velocity");
        return Result::Played;
    };
    const auto steer=[&](t::Id at){return t::Steer(object,event,attempt,at,receipt,read,write);};
    Need(steer(4000)==Result::Played&&writes==1,"first authenticated correction reaches current live object");
    attempt.serial=11;
    Need(steer(4010)==Result::Dropped&&writes==1,"reordering cannot turn a projectile back to an older owner state");
    attempt.serial=13;
    Need(steer(4060)==Result::Pending&&writes==1&&steer(4120)==Result::Played&&writes==2,
        "large same-object relocations are separated by 120 ms");
    attempt.serial=14;object.phase=Phase::Held;
    Need(steer(4300)==Result::Dropped&&writes==2,"an object held for its real terminal contact refuses flight corrections");
    object.phase=Phase::Flight;
    fixture::Set(bottle.p(),0x94,14u);
    Need(steer(4300)==Result::Dropped&&writes==2,"an address reused by another projectile never receives stale steering");
}
