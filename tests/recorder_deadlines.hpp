#pragma once
namespace recorder_deadlines {
struct LimbMode {
    bool saved=standalone::limb_record::enabled.load();
    limb_read_tests::CombatMode other;
    explicit LimbMode(bool on):other(on){if(limb_read_tests::together)standalone::limb_record::enabled=on;}
    ~LimbMode(){standalone::limb_record::enabled=saved;}
};
namespace g=standalone::grapple_rescue;
namespace cs=standalone::clicker_strike_search;
namespace sc=standalone::search_capture;
namespace fit=standalone::rescue_fit;
namespace rr=standalone::rescue_reference;
namespace damage=standalone::rescue_damage;
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace f=rescue_owner_search_tests;
namespace w=r41_wound_tests;
using g::Id;
constexpr Id Start=10000;
inline Id age{},previousFits{},previousArm{},previousRefs{},checks{},actionCalls{};
inline g::Live hold{};
inline g::StartContext* context{};
inline g::PressSearch search{};
inline Id Tick(){
    ++checks;
    // Charge a tick for any premature publication, including a failed HP read.
    const bool early=fit::ratings.next!=previousFits||damage::updates.next+damage::unbound!=previousArm||
                     rr::searches.count!=previousRefs;
    Check(!early,"no preselection publication or HP arm");
    return Start+age+early;
}
inline const char* Bound(const g::StartContext& c,const nr_enemy::View&,Id){
    return c.press&&c.press->assist==g::Assist::Placed&&c.grab.cast.Bound(true)?nullptr:"fixture cast changed";
}
inline void Configure(g::Selection& s,const g::Cast& cast){
    hold.cast=cast;
    s.binding=context;s.current=&g::AtCommit<Tick,Bound>;s.scope=context->scope;
    g::TrackSearch(s,*context,search.tickets[unsigned(s.family)]);
    Check(!s.reference.sample,"host search cannot inspect the cast for evidence");
}
inline unsigned char __fastcall Rate(Id def,Id,unsigned char,Id,Id,Id,Id,Id,unsigned char,unsigned,unsigned char){
    const auto& o=*f::observing;
    std::array<Id,16> args{def,o.helperId,o.enemyId};Id result{};
    g::EvaluateFit(&result,0x18368,16,args.data());
    return static_cast<unsigned char>(result);
}
inline unsigned char __fastcall Find(void* params,void* output){
    const auto& o=*f::observing;
    std::array<Id,66> common{};common[63]=o.helperBody;common[64]=o.enemyBody;
    return cs::FitObserved(false,*static_cast<Id*>(output),0,0,Id(params),Id(common.data()),0,0,0,0,0,0);
}
inline void Rescue(){
    const auto oldCapture=std::exchange(sc::rescue,true);
    const auto oldIdentify=std::exchange(sc::identify,&g::TracePress);
    const auto oldFind=std::exchange(f::pd::originalPlayerFind,&cs::Find);
    const auto oldStock=std::exchange(cs::stockFind,&Find);
    const auto oldRate=std::exchange(cs::stockFit,&Rate);
    const auto oldEval=std::exchange(g::evaluate,&f::FitPass);
    Check(sc::finds.Prepare()&&sc::ratings.Prepare()&&standalone::rescue_condition::frames.Prepare(),"prepare search fibers");
    const g::Attempt id{{{f::Spawner,f::EnemyId,f::EnemyId,0},77,g::Variant::Wall,true},11};
    const nr_enemy::Link link{41,82,2,5,Start,true,true,true};
    const g::RescuePress placed{{77,43},Start,{},g::Assist::Placed};
    hold.grab=id.grab;
    for(Id elapsed:{1499,1500,1501}){
        std::vector<std::uint8_t> bytes;
        for(bool record:{false,true}){
            LimbMode limbMode(record);
            standalone::interactions::enabled=record;
            age=elapsed;checks=0;search={};
            previousFits=fit::ratings.next;previousArm=damage::updates.next+damage::unbound;previousRefs=rr::searches.count;
            g::StartContext trial{hold,link,17,Start+1500,g::Family::Knife,placed};
            context=&trial;
            g::OwnerChoice owner;
            const auto step=owner.Decide(id,id.grab,true,false,[&]{
                return g::SelectForPress(false,{},[&](g::Family family){
                    auto r=f::Search(id,family,f::Case::Fit,{f::HelperId,f::VictimId,f::EnemyId},{41,42,43},
                                     &f::pd::FindPlayerMove,false,&Configure);
                    Check(r.witness.found&&r.witness.vmCalls==1,"stock fit ran before the selection check");
                    return r.selected?g::Trial::Started:g::Trial::Refused;
                }).has_value();
            });
            Check(checks==1&&step==(age<=1500?g::Step::Started:g::Step::Ordinary),"inclusive placed grant deadline");
            search.Record(hold,link,trial.scope,id.press);
            Check(fit::ratings.next==previousFits+record,"exact completed predicate published after decision");
            g::Message reply{id,step};reply.sequence=17;reply.hostDecision=true;
            const auto wire=g::Encode(link,reply,0);
            if(!record)bytes=wire;
            else Check(bytes==wire&&!bytes.empty(),"equal rescue decision bytes");
            std::cout<<"rescue age "<<age<<" recorder "<<record<<" selected "<<(step==g::Step::Started)<<" bytes "<<wire.size()<<'\n';
        }
    }
    context=nullptr;sc::rescue=oldCapture;sc::identify=oldIdentify;f::pd::originalPlayerFind=oldFind;
    cs::stockFind=oldStock;cs::stockFit=oldRate;g::evaluate=oldEval;
    std::puts("PASS r712 production finder and placed rescue decisions equal at 1499, 1500 and 1501 ms");
}
struct World:w::Fixture {
    World():Fixture(false){}
    static void __fastcall Nested(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
        gc::NativeZeroWriter setter(component,reinterpret_cast<void*>(3141),"health set",40);
        setter.Admit(component);
        Debit(component,amount,a,b,c,d);
    }
    bool Current(const h::Event& hit)const{
        const nr_enemy::Link link{w::room.hostBoot,w::room.guestBoot,w::room.run,w::room.encounter,Start,true,false,true};
        ++checks;
        return gc::GuestWoundWorld::CurrentAt(hit,link,Start+(writes?age+actionCalls:499));
    }
};
inline void Wound(){
    auto gWorld=std::make_unique<World>();
    const auto savedAction=std::exchange(damage::readAction,+[](damage::Event&){
        ++actionCalls;Check(checks==3,"action read follows all combat reads");
    });
    const auto hit=w::Event(0,70,40,4);
    const auto& t=hit.target;
    const auto oldScope=std::exchange(g::runtimeScope,standalone::enemies::scopeVersion.load());
    const g::Attempt attempt{{{t.spawner,t.hostId,t.guestId,t.occurrence},77,g::Variant::Wall,true},11};
    g::Cast cast{};cast.actor[2]=gc::Identify(gWorld->bodies[0]->Address());cast.actor[0]=gc::Identify(gWorld->player.Address());
    for(Id elapsed:{499,500,501}){
        std::array<unsigned,7> baseline{};
        limb_read_tests::Pair reads;
        for(bool record:{false,true}){
            age=elapsed;checks=actionCalls=0;
            gWorld->writes=0;gWorld->Set(0,70);
            damage::slots.Visit([](auto& rows){rows={};});
            LimbMode limbMode(record);
            standalone::interactions::enabled=record;
            const auto before=damage::changes.next.load();
            g::turn::Begin(attempt,cast,g::Family::Knife,false,false,GetTickCount64());
            h::Progress p{};
            gc::GuestWoundTarget target{*gWorld,w::image,static_cast<gc::HealthDamage>(World::Nested)};
#ifdef NR_LIMB_READ_TEST
            // The direct settlement fixture normally includes publication.
            // Measure reads inside the same two batches as a guest script pass.
            standalone::limb_record::ServiceBatch batch;
            damage::DebitBatch observations;
            if(limb_read_tests::together){
                batch.Begin();
                target.observations=&observations;
            }
#endif
            if(limb_read_tests::together)reads.Begin(record);
            const auto result=target.Settle(hit,p);
            if(limb_read_tests::together)reads.End(limb_read_tests::Site::GuestDebit);
#ifdef NR_LIMB_READ_TEST
            if(limb_read_tests::together){
                Check(!actionCalls,"no action read during settlement");
                observations.Publish();
            }
#endif
            const bool applied=elapsed<=500;
            Check(checks==3&&gWorld->writes==1&&gWorld->Value(0)==40&&p.issued&&
                  result==(applied?h::Result::Applied:h::Result::Retry),"one issued hit, verified link cutoff");
            Check(actionCalls==Id(record&&applied)&&damage::changes.next==before+actionCalls,"only confirmed debit recorded");
            if(actionCalls){
                const auto& event=damage::changes.cells[(before+1)%128].value.row;
                Check(event.serial==hit.serial&&event.signedDebit&&event.before==70&&event.after==40&&
                      event.pool==p.victim.component&&event.body==gWorld->bodies[0]->Address(),"verified signed readback retained");
            }
            const std::array<unsigned,7> actual{unsigned(result),unsigned(p.issued),unsigned(p.wound.state),
                std::bit_cast<unsigned>(p.wound.before),std::bit_cast<unsigned>(p.wound.after),gWorld->writes,
                std::bit_cast<unsigned>(gWorld->Value(0))};
            if(!record)baseline=actual;
            else Check(!std::memcmp(actual.data(),baseline.data(),sizeof(actual)),"equal settlement decision bytes");
            std::cout<<"link age "<<age<<" recorder "<<record<<" applied "<<(result==h::Result::Applied)
                     <<" bytes "<<sizeof(actual)<<" action "<<actionCalls<<'\n';
        }
    }
    g::turn::Stop();g::runtimeScope=oldScope;damage::readAction=savedAction;
    std::puts("PASS r712 signed native debit and settlement decisions equal at 499, 500 and 501 ms");
}
inline void Run(){
    const auto enabled=standalone::interactions::enabled;
    std::array<f::Handle,2> seats{};
    const auto oldImage=std::exchange(g::mem::game,Id(seats.data())-0x41227b0);
    Rescue();
    g::mem::game=w::image;
    Wound();
    g::mem::game=oldImage;standalone::interactions::enabled=enabled;
}
}
