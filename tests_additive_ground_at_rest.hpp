// Stock audio endpoints and the receiver clock come from tests_hideout_ground.
// These inputs use the real two-stream owner sample validator and the original
// additive emitter hook, raw callback, signed queues and game-thread presenters.
namespace additive_ground {
constexpr std::array<Contact,3> archived{{
    {Cue("sfx-abby-toe-mossy"),Cue("l_ball")},
    {Cue("sfx-abby-plant-mossy"),Cue("r_ball")},
    {Cue("sfx-abby-heel-mossy"),Cue("l_heel")}}};
constexpr std::array<unsigned,35> offset{{
    0,157,250,360,532,594,688,891,954,1063,1235,1313,1407,1594,1657,1766,1938,2016,
    2125,2297,2375,2469,2641,2735,2829,2985,3079,3188,3360,3422,3532,3704,3797,3891,4047}};
constexpr std::array<Contact,6> coverage{{archived[0],archived[1],archived[2],
    {Cue("sfx-ellie-heel-wood-plywood"),Cue("r_heel")},
    {Cue("sfx-mlb-scuff-snow-thin"),Cue("l_toe")},
    {Cue("sfx-ellie-lift-water-wetness"),Cue("r_toe")}}};
constexpr wood_ground::Settings dry{2,4,1,.28f,.75f,1.1f,.6f,.4f,0.f};
constexpr wood_ground::Settings wet{2,4,1,.28f,.75f,1.1f,.6f,.4f,.35f};
constexpr unsigned additiveSite=0x1c2fe72;

namespace motion=standalone::ground_motion;
motion::Samples samples;
identity::Body boundPartner{};
bool LatestOwnerRoot(Ptr actor,Id now) noexcept {
    return boundPartner&&identity::BodyOf(actor)==boundPartner&&samples.Witness(now)!=0;
}
struct Owner {
    void(*clock)(Id);
    Id previous{};
    unsigned seq{};
    motion::Reader savedReader{};
#ifndef NR_ADDITIVE_GROUND_R110
    bool savedPin{};
#endif
    explicit Owner(void(*refresh)(Id)):clock(refresh),previous(testTick){
        samples.Reset();boundPartner=identity::BodyOf(partner.Address());
        savedReader=motion::reader.exchange(&LatestOwnerRoot);
#ifndef NR_ADDITIVE_GROUND_R110
        savedPin=additiveRestVerified.exchange(true);
#endif
        lastReplayedSound.store(0);
    }
    ~Owner(){
        motion::reader.store(savedReader);boundPartner={};samples.Reset();
#ifndef NR_ADDITIVE_GROUND_R110
        additiveRestVerified.store(savedPin);
#endif
    }
    void Sample(Id now,bool animation=true,float x=4.f){
        clock(now);++seq;previous=now;
        samples.State(seq,now*1000,now,5,true,{x,0.f,9.f},{0.f,0.f,0.f,1.f},{});
        if(animation)samples.Animation(seq,now*1000,now);
    }
    void To(Id now,bool animation=true){
        while(now-previous>40)Sample(previous+40,animation);
        if(now>previous)Sample(now,animation);
    }
};

void SignedFoot(Owner& owner,bool hub){
    const Contact foot{Cue("sfx-mlb-plant-water-puddle"),Cue("r_heel")};
    const auto before=relayCalls;
    const auto nr=++serial;
    if(hub){
        const auto scope=shots::channel.HideoutGround(testTick);
        wire::Packet p{};p.serial=nr;p.event={Kind::Spatial,3,foot.cue,foot.joint};
        p.event.mix={ground_mix::Emitter::Additive,4,1,wet.amount,wet.gain,wet.pitch,wet.scale,wet.weight,wet.water};
        const auto data=hideout::EncodeMaterial(p,!scope.context.link.host);
        const auto tag=Signer().Mac(hideout::Authenticate(data,scope,false));
        Datagram b(data.begin(),data.end());b.insert(b.end(),tag.begin(),tag.end());
        Must(HubReceive(b)&&HubReceive(b),"signed wet foot plus duplicate reached the real hideout receiver");
        owner.To(testTick+40);HubDraw();
        Must(!wood_ground::observer.empty()&&wood_ground::observer.back().actor==partner.Address()&&
            wood_ground::observer.back().cue==foot.cue&&wood_ground::observer.back().joint==foot.joint&&
            wood_ground::observer.back().values==wet,"signed stationary wet plant keeps the exact six source controls on the partner");
    }else{
        const auto data=Pack(nr,foot.cue,0,foot.joint);Take(data);Take(data);
        owner.To(testTick+40);Draw();
    }
    Must(relayCalls==before+1,"one genuinely authorized stationary water plant plays once");
}

void Run(bool host,bool hub){
    if(hub)EnterHub(host,9087,true);
    else{shots::channel.SetContext({},testTick);Reset(host);}
    foot_emitter::surface=&wood_ground::Surface;foot_emitter::additive=&wood_ground::Additive;
    foot_emitter::ready.store(true);wood_ground::observer.clear();
    Owner owner(hub?HubClock:Clock);owner.Sample(testTick);
    Must(wood_ground::NativeFoot(partner,archived[0],dry)!=0,"the ordinary first plant can complete during a new stop");
    const auto first=testTick+1875;
    const auto before=stockCalls;
    unsigned starts{};
    for(std::size_t i=0;i<offset.size();++i){
        owner.To(first+offset[i]);
        Must(LatestOwnerRoot(partner.Address(),testTick),"both owner streams freshly certify the original cadence");
        const auto result=wood_ground::NativeFoot(partner,archived[i%archived.size()],(i&1u)?wet:dry);
        if(result!=0)++starts;
    }
#ifdef NR_ADDITIVE_GROUND_R110
    Must(starts==35&&stockCalls==before+35,"unmodified r110 starts all 35 original moss foot processes");
#else
    Must(starts==0&&stockCalls==before,"all 35 speculative contacts are declined before process construction");
    const auto history=groundLog::journal.Snapshot();
    for(std::size_t i=0;i<offset.size();++i){
        const auto f=archived[i%archived.size()];
        const auto count=std::count_if(history.recent.values.begin(),history.recent.values.end(),[&](const auto& r){
            return r.tick==first+offset[i]&&r.route==groundLog::Route::StationaryGaitSuppressed&&r.cue==f.cue&&
                r.joint==f.joint&&r.nativeSite==additiveSite&&r.actor==boundPartner.id&&!r.processGeneration&&(r.encounter==0)==hub;
        });
        Must(count==1,"each original contact has its own correctly bound raw-additive suppression receipt");
    }
    for(const auto& f:coverage)Must(!wood_ground::NativeFoot(partner,f,wet),"all six joints and three retail gait banks use the same authenticated rule");
    for(const auto f:{Contact{Cue("sfx-abby-toe-water"),left},Contact{Cue("sfx-mlb-plant-water-puddle"),right},
            Contact{Cue("sfx-ellie-scuff-wet-socks"),right}})
        Must(!wood_ground::NativeFoot(partner,f,dry),"ordinary walking on an aquatic material still requires owner motion or a signed contact");
    Must(!wood_ground::NativeFoot(partner,archived[0],dry)&&!wood_ground::NativeFoot(partner,archived[0],dry),
         "same-tick speculative starts are suppressed independently before any signed plant");
    for(const auto& f:{Contact{rested_ground::landing,right},Contact{Cue("sfx-ellie-splash-dland-hard-water"),left},
            Contact{Cue("sfx-abby-prone-front-toe-push-water-wetness"),left},Contact{archived[0].cue,Cue("spined")}})
        Must(wood_ground::NativeFoot(partner,f,wet)!=0,"independent water splash, landing, prone and nonfoot events call stock");
    Must(wood_ground::NativeFoot(local,archived[0],dry)&&wood_ground::NativeFoot(other,archived[0],dry),
         "the owner and other characters retain stock walking audio");
    Must(rested_ground::Raw(partner,archived[0].cue,left,3,additiveSite)&&
         rested_ground::Raw(partner,archived[0].cue,left,3,additiveSite+1),"a raw call without the originating stock emitter is insufficient");
    additiveRestVerified.store(false);
    Must(wood_ground::NativeFoot(partner,archived[0],dry)!=0,"an unverified additive null contract leaves the original emitter active");
    additiveRestVerified.store(true);foot_emitter::ready.store(false);
    Must(wood_ground::NativeFoot(partner,archived[0],dry)!=0,"missing material hook provenance leaves original playback intact");
    foot_emitter::ready.store(true);
#endif
    owner.To(testTick+650);SignedFoot(owner,hub);
    owner.Sample(testTick+25,true,4.25f);
    Must(wood_ground::NativeFoot(partner,archived[0],wet)!=0,"fresh owner movement restores ordinary material and mix");
    owner.To(testTick+800,false);
    Must(!LatestOwnerRoot(partner.Address(),testTick)&&wood_ground::NativeFoot(partner,archived[1],dry),
         "continued state packets without owner animation cannot establish a stationary physical root");
    std::printf("additive grounded %s %s archived=35 stock=%u\n",host?"P2-to-P1":"P1-to-P2",hub?"hideout":"encounter",starts);
    shots::channel.SetContext({},testTick);Link({},testTick);
}
} // namespace additive_ground
