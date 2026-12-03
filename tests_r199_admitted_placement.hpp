#pragma once
namespace r199_tests {
namespace pd=standalone::player_dodge;
namespace body=standalone::paired_body;
namespace rule=standalone::signed_stage;
namespace fixture=contact_frame_tests;
using body::Pose;
using Branch=rule::Branch;
inline Pose At(float x,float degrees=0){
    const auto half=degrees*std::numbers::pi_v<float>/360.f;
    return {{x,0,0,1},{0,std::sin(half),0,std::cos(half)}};
}
enum class Fate {Confirm,MissReadback,LaterConfirm,Refuse,Preserve,TooFar,Late};
struct Row {
    unsigned episode{},phase{};
    std::uint64_t wire{},arrival{},decision{};
    Branch branch{Branch::C};
    float metres{},degrees{};
    bool mismatch{};
    Pose copy{},owner{};
};
inline void ReplayRow(const Row& row,Fate fate){
    fixture::Fixture f;
    fixture::NativeLease native(f,true);
    const auto partner=f.actor,infected=fixture::Address(f.enemy),physical=fixture::Address(f.physical.object);
    auto m=r197_tests::Stage(false);
    m.serial=row.wire;m.episode=row.episode;m.phase.index=row.phase;
    auto copy=row.copy;
    auto proposed=copy;proposed.position[0]+=row.metres;
    proposed.rotation=standalone::player_math::Multiply(copy.rotation,At(0,row.degrees).rotation);
    auto target=proposed;target.position[0]-=fate==Fate::TooFar?8.f:row.mismatch?1.138175f:.6f;
    target.rotation={0,0,0,1};
    const auto pose=[](const Pose& p)->nr_enemy::Pose{return {{p.position[0],p.position[1],p.position[2]},p.rotation};};
    fixture::SetPose(partner+0x100,pose(copy));fixture::SetPose(infected+0x100,pose(target));
    const Pose owner=row.owner;
    ::Check(standalone::pair_alignment::Relative(target,proposed,m.partnerRelative->relative),"fixture relative pose");
    pd::Replay r{native.link,9,m};
    pd::Mirror play{};pd::Waiting h{};
    r.pair.attackerBody=partner;r.pair.defenderBody=infected;
    r.opensPlacement=true;r.unified=true;r.placement=&h.trace.placement;
    h.link=r.link;h.move=m;h.arrival=r.receivedAt=row.arrival;
    auto tick=row.arrival;
    const pd::Action action{700,m.name,{},15};
    unsigned submitted{},writes{};bool laterService{};
    const auto inspect=[&](const pd::Action& returned){
        pd::StageSample s{};
        s.rolesVerified=true;
        s.decision={row.branch,"archived admission branch"};
        if(fate==Fate::Preserve)s.decision={Branch::Preserve,"physical player owns this action"};
        else if(returned.instance&&fate!=Fate::MissReadback&&(fate!=Fate::LaterConfirm||laterService)){
            s.decision={Branch::A,"exact native readback"};s.playing=action;
        }
        else if(s.decision.branch==Branch::A)s.playing=action;
        return pd::PreviewStage(r,play,s,tick,[&]{
            body::Plan plan{};plan.before=copy;plan.target=proposed;plan.infected=target;
            plan.kind=body::Attribute(*r.placement,row.copy,owner,copy,proposed);
            return plan;
        },pd::StageReach);
    };
    const auto submit=[&](const pd::Action&){
        ::Check(!writes,"selection and native constructor see no speculative write");
        ++submitted;
        if(fate==Fate::Refuse)return standalone::victim_roots::Submission{{},false};
        tick=row.decision;
        return standalone::victim_roots::Submission{action,false};
    };
    const auto commit=[&](pd::Replay&,const pd::StageSample&){
        ::Check(play.lastSignedPlayback==m.serial,"setter follows native acceptance");
        if(r.placementPlan.kind!=body::Placement::Proposed)return;
        const auto read=[&](auto who,Pose& value){value=who==partner?copy:target;return who==partner||who==infected;};
        const auto set=[&](const Pose& wanted,const auto& current,bool& issued){
            if(!current())return false;
            issued=true;++writes;copy=wanted;fixture::SetPose(partner+0x100,pose(copy));return true;
        };
        ::Check(body::Align(*r.placement,m.partnerRelative->relative,physical,partner,infected,read,set,[]{return true;}),"confirmed fixture placement");
    };
    if(fate==Fate::Late)tick=h.arrival+501;
    const auto service=[&]{return pd::PlaySignedStage(play,h,r,inspect,submit,[&]{return tick;},[](const auto&){},commit);};
    auto result=service();
    if(fate==Fate::LaterConfirm){
        ::Check(result==pd::Result::Wait&&!writes,"first service lacks final native proof");
        laterService=true;++tick;result=service();
        ::Check(play.lastSignedPlayback==m.serial&&!writes&&submitted==1,"later service confirms in place");
    }
    if(row.mismatch||fate==Fate::TooFar||fate==Fate::MissReadback){
        ::Check(result==pd::Result::Wait&&!writes,"unconfirmed stage waits with original pose");
        tick=(std::max)(row.decision,h.arrival+501);result=service();
    }
    if(row.mismatch){
        ::Check(!submitted&&!writes&&std::string_view(r.placement->outcome)=="infected-side mismatch"&&
            r.placement->ownerMetres>.097f&&r.placement->ownerMetres<.099f&&r.placement->relativeMetres>6.25f,
            "200.2 records both errors without moving the copy");
    }
    const bool expectedWrite=!row.mismatch&&fate==Fate::Confirm;
    ::Check(writes==static_cast<unsigned>(expectedWrite)&&
            (expectedWrite?play.lastSignedPlayback==m.serial:standalone::pair_alignment::SamePlayerPose(copy,row.copy)),
            "only the confirmed stage changes seat one");
    if(expectedWrite)::Check(std::abs(r.placement->metres-row.metres)<.001f&&
        std::abs(r.placement->degrees-row.degrees)<.01f,"verified locator readback matches archived correction");
    if(fate==Fate::TooFar||fate==Fate::Preserve||fate==Fate::Late)::Check(!submitted,"unadmitted stage cannot submit");
}
inline void Clock(){
    using standalone::placement_clock::Samples;
    using standalone::tw_movement::Locator;
    Samples c;
    Locator p{{0,0,0},{0,0,0,1}},q=p;q.position[0]=10;
    c.Observe(3,100,p);c.Observe(3,120,q);
    c.Packet(10,50000,106,&p);c.Packet(10,50000,106,nullptr);
    c.Packet(11,60000,116,&q);
    ::Check(!c.At(3,120,6),"held or missing owner animation is insufficient");
    c.Packet(11,60000,117,nullptr);
    const auto sample=c.At(3,120,6);
    ::Check(sample&&sample->sourceUs==60000&&sample->localMs==110&&sample->copy.position[0]==5&&
           sample->owner.position[0]==10,"clock-matched copy interpolates between real host observations");
    ::Check(!c.At(3,200,6)&&!c.At(4,120,6)&&!c.At(3,120,0),"stale, rebound and unmeasured clocks cannot place");
    c.Observe(4,121,p);
    ::Check(!c.At(4,122,6),"new binding cannot use a previous host bracket");
}
inline void Run(){
    Clock();
    const Row good{193,0,193,1000,1016,Branch::B,.796885f,36.013596f,false,At(0),At(.812f,36.5f)};
    for(const auto fate:{Fate::Confirm,Fate::MissReadback,Fate::LaterConfirm,Fate::Refuse,Fate::Preserve,Fate::TooFar,Fate::Late})ReplayRow(good,fate);
    auto big=good;big.metres=4.14f;big.degrees=160.f;big.owner=At(4.16f,161.f);ReplayRow(big,Fate::Confirm);
    body::Correction c;
    ::Check(body::Attribute(c,At(0),At(0),At(0),At(.04f,1.7f))==body::Placement::InPlace,
            "a small proposal cannot move a matching copy");
    std::puts("PASS r199 owner-attributed placement on confirmed starts and watchdog dump eligibility");
}
inline void Archive(const char* path){
    std::ifstream input(path);unsigned total{};
    Row r;char branch{};int bad{};
    while(input>>r.episode>>r.phase>>r.wire>>r.arrival>>r.decision>>branch>>r.metres>>r.degrees>>bad){
        r.branch=branch=='A'?Branch::A:branch=='B'?Branch::B:Branch::C;
        r.mismatch=bad!=0;
        for(auto* p:{&r.copy,&r.owner}){
            *p=At(0);
            for(unsigned i=0;i<3;++i)input>>p->position[i];
            for(auto& x:p->rotation)input>>x;
        }
        ::Check(bool(input),"complete archive fixture row");
        ReplayRow(r,Fate::Confirm);++total;
        std::cout<<r.episode<<'.'<<r.phase<<' '<<(r.mismatch?"infected-side mismatch; writes=0":"applied; writes=1")<<'\n';
    }
    ::Check(total==10&&input.eof(),"all ten archived applied rows");
}
}
