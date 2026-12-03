// Included by the offline Jackson executable. The stock attachment and process
// are fixtures. Signed capture, scoped body checks and contact playback are real.
namespace rested_ground {
constexpr auto recordedPlant=Cue("sfx-ellie-plant-dirt-soft-damp");
constexpr auto recordedScuff=Cue("sfx-ellie-qp-scuff-dirt-soft-damp");
constexpr auto recordedLift=Cue("sfx-ellie-lift-bw-dirt-soft-damp");
constexpr auto landing=Cue("sfx-ellie-dland-hard-snow-thick");
constexpr auto rawFootSite=0x1c307b7u;
static_assert(recordedPlant==0xd5d5b8315fb7700eULL&&recordedScuff==0xf8fcc55c56480748ULL);
#ifndef NR_STATIONARY_GAIT_R100
Id stillSince{};
identity::Body confirmedBody{};
bool VerifiedStationary(Ptr body,Id now) noexcept {
    return confirmedBody&&identity::BodyOf(body)==confirmedBody&&now>=stillSince&&now-stillSince>=600;
}
struct RestReader {
    standalone::ground_motion::Reader previous{};
    bool pin{};
    RestReader(){
        confirmedBody=identity::BodyOf(partner.Address());stillSince=testTick;
        previous=standalone::ground_motion::reader.exchange(&VerifiedStationary);
        pin=footEffectSpawnVerified.exchange(true);
    }
    ~RestReader(){
        standalone::ground_motion::reader.store(previous);footEffectSpawnVerified.store(pin);confirmedBody={};
    }
};
#endif

unsigned Raw(Native& body,Id cue,Id joint,unsigned mode=3,unsigned site=rawFootSite,Native* owner=nullptr,void* error=nullptr){
    alignas(16) std::array<unsigned char,0x310> d{};
    Put(d.data(),0,base+0x2b0c8c8);Put(d.data(),0x178,cue);Put(d.data(),0x2e8,joint);Put(d.data(),0x2f0,mode);
    BindDesc(d.data(),0x2c8,body.bytes.data());
    if(owner)BindDesc(d.data(),0x2d8,owner->bytes.data());
#ifdef NR_STATIONARY_GAIT_R100
    (void)site;
    const auto result=SpawnHook(d.data(),error);
#else
    const auto result=SpawnFromCaller(d.data(),error,site);
#endif
    unsigned generation{};if(result)identity::Read(reinterpret_cast<Ptr>(result)+0x94,generation);return generation;
}

void Cadence(void(*clock)(Id),bool host,bool hub){
    const auto start=testTick;
#ifndef NR_STATIONARY_GAIT_R100
    RestReader witness;
#endif
    lastReplayedSound.store(0);
    Must(NativeCue(partner,recordedPlant,left)&&Raw(partner,recordedScuff,right),"the first planted foot at a stop remains audible on both native paths");
    const auto before=stockCalls;
    for(unsigned index=0;index<9;++index){
        const auto at=start+13900+350*index;
        clock(at);
        SetLastError(1234);
        const auto a=NativeCue(partner,recordedPlant,left),b=NativeCue(partner,recordedPlant,left);
        const auto c=Raw(partner,recordedPlant,left),d=Raw(partner,recordedPlant,left);
        clock(at+90);
        const auto e=NativeCue(partner,recordedScuff,right),f=NativeCue(partner,recordedScuff,right);
        const auto g=Raw(partner,recordedScuff,right),h=Raw(partner,recordedScuff,right);
#ifdef NR_STATIONARY_GAIT_R100
        Must(a&&b&&c&&d&&e&&f&&g&&h,"old stock callbacks start every unowned gait process");
#else
        Must(!a&&!b&&!c&&!d&&!e&&!f&&!g&&!h&&GetLastError()==1234,"same-tick gait before any signed event is declined at both verified native entry points");
#endif
    }
    const auto extra=stockCalls-before;
#ifdef NR_STATIONARY_GAIT_R100
    Must(extra==72&&!relayCalls,"old cadence produced 36 wrapper and 36 raw starts");
#else
    Must(!extra&&!relayCalls,"nine unsigned stationary gait cycles create zero native or relay processes");
    const auto history=groundLog::journal.Snapshot();unsigned wrapper{},direct{};
    for(const auto& row:history.recent.values)if(row.tick>=start+13900&&row.route==groundLog::Route::StationaryGaitSuppressed){
        Must(row.actor==identity::BodyOf(partner.Address()).id&&!row.processGeneration&&row.mode==3&&
             (row.joint==left||row.joint==right)&&(row.encounter==0)==hub,"suppression evidence identifies the physical peer and scene");
        if(row.nativeSite==rawFootSite)++direct;
        else if(row.nativeSite==nr_r3_pin::PlayAttached.rva)++wrapper;
    }
    Must(wrapper==36&&direct==36,"separate bounded evidence for every declined wrapper and direct request");
    Must(gait_cues::Cue(recordedLift)&&gait_cues::Cue(Cue("sfx-mlb-plant-wood-thick"))&&
         !gait_cues::Cue(landing)&&!gait_cues::Cue(Cue("sfx-abby-prone-front-toe-push-water-wetness")),
         "retail gait spans material and rig while prone motion and landings stay native");
    Must(NativeCue(partner,landing,right)&&Raw(partner,landing,left)&&NativeCue(partner,recordedPlant,0)&&
         NativeCue(partner,recordedPlant,Cue("spined")),"landing, body and nonfoot attachment keep the stock path");
    Must(NativeCue(local,recordedPlant,left)&&NativeCue(other,recordedPlant,left,&partner)&&
         NativeCue(partner,recordedPlant,left,&other),"owner, third actor and unrelated owner are untouched");
    Must(Raw(partner,recordedPlant,left,3,rawFootSite+1)&&Raw(partner,recordedPlant,left,3,rawFootSite,&other)&&
         Raw(partner,recordedPlant,left,3,rawFootSite,nullptr,&wrapper),"unknown native return, nonempty descriptor owner and error caller stay stock");
    footEffectSpawnVerified.store(false);
    Must(Raw(partner,recordedPlant,left),"a changed retail raw contract fails open");
    footEffectSpawnVerified.store(true);
    stillSince=testTick;
    Must(NativeCue(partner,recordedLift,left)&&Raw(partner,recordedLift,left),"resumed movement or turning disarms stationary gating");
#endif
    std::printf("stationary gait %s %s: 36 attached + 36 raw requests, stock starts=%u\n",host?"P2-to-P1":"P1-to-P2",hub?"hideout":"encounter",extra);
}

#ifndef NR_STATIONARY_GAIT_R100
void SignedContacts(bool host){
    Reset(host);RestReader witness;
    const auto start=testTick;Clock(start+700);lastReplayedSound.store(0);
    Must(!NativeCue(partner,recordedLift,left),"a speculative native foot before the owner cannot claim its serial");
    const auto one=Pack(++serial,recordedLift,30,left),two=Pack(++serial,recordedLift,30,left);
    Take(two);Take(one);Take(one);Take(two);processState=1;
    Clock(testTick+35);Draw();
    Must(!stockCalls&&relayCalls==2,"two distinct actual owner contacts at one joint and tick start two processes even at rest");
    const unsigned oneGen=processes[(nextProcess-1)%processes.size()].generation;
    const unsigned twoGen=processes[(nextProcess-2)%processes.size()].generation;
    Must(oneGen!=twoGen,"independent signed contacts have independent generations");
    const auto oneMatch=NativeCue(partner,recordedLift,left),twoMatch=NativeCue(partner,recordedLift,left);
    Must(oneMatch!=twoMatch&&(oneMatch==oneGen||oneMatch==twoGen)&&(twoMatch==oneGen||twoMatch==twoGen),
         "pending owner banks each supply their own stock-compatible generation once");
    Must(!NativeCue(partner,recordedLift,left)&&!Raw(partner,recordedLift,left),"extra native requests cannot restart the same foot");
    for(auto& p:processes)if(p.generation==oneGen||p.generation==twoGen)p.State(99);
    Clock(testTick+80);Draw();Take(one);Take(two);
    Clock(testTick+500);Draw();Must(!stockCalls&&relayCalls==2,"finished or retried owner contacts remain exactly once");
    Clock(testTick+20);processState=99;Take(Pack(++serial,recordedPlant,0,right));Clock(testTick+40);Draw();
    Must(!Raw(partner,recordedPlant,right)&&relayCalls==3&&!stockCalls,
         "a raw native request after a signed event returns the stock empty result without mutating the signed process");
    Clock(testTick+250);const auto landed=Raw(partner,landing,right);
    Clock(testTick+85);const auto lateLanding=Pack(++serial,landing,85,right);Take(lateLanding);Take(lateLanding);
    Clock(testTick+35);Draw();
    Must(landed&&stockCalls==1&&relayCalls==3,"a genuine late stationary landing and its signed retries share one original process");
    partner.Init(699,333);Clock(testTick+1);
    Must(NativeCue(partner,recordedLift,left)&&Raw(partner,recordedLift,left),"a different physical body never inherits the stationary decision");
}
#endif
}
