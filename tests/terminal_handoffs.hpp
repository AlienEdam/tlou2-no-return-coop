#pragma once
#include "../src/player_draw_evidence.hpp"
#include "../src/finisher_presentation.hpp"
#include "../src/lethal_contacts.hpp"
#include <memory>

namespace r276_tests {
struct Settlement : r194_tests::Scene {
    unsigned seat{};bool victim{};unsigned readsAfterEnd{};
    std::optional<ej::EnemyReading> ReadHeldEnemyLife(std::uint64_t id,std::uint32_t gen){
        return gen==r194_tests::Gen(Slot(id))?std::optional{ReadEnemy(id)}:std::nullopt;
    }
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(std::uint64_t id,std::uint64_t peer,const ej::DeathAction&,Gate gate){
        const unsigned slot=Slot(id),gen=r194_tests::Gen(slot);const auto v=book->Local(id);
        Check(v.peerId==peer&&gate(false,gen)&&!gate(false,gen+1),"credit binds the original victim generation");
        ej::NativeDeathObservation obs{};obs.healthBinding=victim?11:22;
        if(victim){obs.victim={0x71380,nr_runner::Sid("switchblade-inf-head-stab-stun-finisher-sync"),19};obs.sharedSeats=seat;}
        const auto decision=book->ObserveNativeDeath(v,gen,obs,now);
        Check(bool(decision),"fresh health binding on the same live occurrence");
        if(decision->wait){
            obs.healthBinding=22;
            Check(!book->ObserveNativeDeath(v,gen,obs,now),"replaced component stays refused during a shared victim role");
            return {true};
        }
        if(!gate(true,gen)||!gate(false,gen,true))return {};
        Check(!gate(false,gen,true),"no second lethal debit can be reserved");
        Check(gate(false,gen,false,true)&&gate(false,gen,true)&&!gate(false,gen,true),
              "a retired target checked before any write releases only the unspent reservation");
        dead[slot]=true;++calls[slot];++readsAfterEnd;return {false,true};
    }
};
inline void Death(unsigned slot,unsigned seat,unsigned wound){
    using namespace r194_tests;
    Fixture f;Settlement scene;scene.book=f.book.get();scene.seat=seat;scene.victim=true;
    f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    const auto row=f.book->TrialAt(slot);const auto now=KnifeAt;
    const auto notice=f.Proof(slot);
    Check(f.book->NotePlayerLethal(row,Host,Guest,row.peerId,{wound,now,Gen(slot),false,false},now),"credit from a bound lethal wound");
    f.PeerDead(slot,now+1);f.book->Receive(notice,now+2);f.book->Receive(notice,now+3);
    const auto tick=[&](unsigned delay){scene.now=now+delay;f.book->AfterStandaloneFrame(scene,ej::VmCallSite,1);};
    tick(301);Check(!scene.calls[slot]&&f.book->Local(row.key.id).guestDeathReported,"wave credited during a local hold");
    scene.victim=false;tick(318);tick(334);tick(580);
    Check(scene.calls[slot]==1&&scene.readsAfterEnd==1&&f.book->Local(row.key.id).killed,"same-victim release to native death inside 1 second");
    f.book->Receive(notice,now+600);tick(700);
    Check(scene.calls[slot]==1,"duplicate guest notice after observed death");
}
extern "C" std::uintptr_t __fastcall NR_TestCompletedPass(std::uintptr_t,std::uintptr_t);
extern "C" const unsigned char NR_TestEndReturn;
inline unsigned completions{};
inline std::uintptr_t __fastcall StockEnd(std::uintptr_t a,std::uintptr_t b){++completions;return a==b?0x276u:0u;}
inline void Completion(){
    using namespace standalone::player_draw;
    const auto saved=NR_StockProgramEnd;const auto caller=NR_ProgramCaller.exchange(reinterpret_cast<Id>(&NR_TestEndReturn));
    NR_StockProgramEnd=&StockEnd;
    std::array<std::uint16_t,4> block{5,0,0,0};std::array<Id,5> context{};
    context[4]=reinterpret_cast<Id>(block.data());const auto input=reinterpret_cast<Id>(context.data());
    for(unsigned seat=0;seat<2;++seat){
        const auto end=Id{0x1000}+seat;
        NR_ProgramSerial[seat]=44;NR_ProgramEnd[seat]=end;
        Check(NR_TestCompletedPass(input,end+16)==0x276&&NR_CompletedProgram[seat]==0,"unrelated program returns its original result");
        block[3]=1;NR_TestCompletedPass(input,end);
        Check(!NR_CompletedProgram[seat],"another joint block cannot vouch for the core output");block[3]=0;
        Check(NR_TestCompletedPass(input,end)==0x276&&NR_CompletedProgram[seat]==44,"exact stock terminal ran before the evaluation receipt");
        NR_ProgramEnd[seat]=0;NR_CompletedProgram[seat]=0;
    }
    for(unsigned slot:{0u,31u}){
        const auto lane=34u+slot;
        const Id end=0x3000+slot;
        NR_DeathPrograms=1u<<slot;NR_ProgramSerial[lane]=57;NR_ProgramEnd[lane]=end;
        block[3]=1;NR_TestCompletedPass(input,end);block[3]=0;
        Check(!NR_CompletedProgram[lane],"another joint block cannot certify a death draw");
        Check(NR_TestCompletedPass(input,end)==0x276&&NR_CompletedProgram[lane]==57,"completed local death program in the right lane");
        NR_DeathPrograms=0;NR_ProgramEnd[lane]=0;NR_CompletedProgram[lane]=0;
    }
    Check(completions==10,"each original stock finalizer ran exactly once");
    block[3]=0;
    NR_ProgramEnd[66]=0x8877;NR_ProgramSerial[66]=97;NR_CompletedProgram[66]=0;
    NR_ProgramEnd[4]=0x8877;NR_ProgramSerial[4]=84;NR_CompletedProgram[4]=0;NR_WoundPrograms=4;
    block[3]=1;NR_TestCompletedPass(input,0x8877);
    Check(!NR_CompletedProgram[66]&&!NR_CompletedProgram[4],"another joint block cannot certify either overlapping watcher");
    block[3]=0;NR_TestCompletedPass(input,0x8877);
    Check(NR_CompletedProgram[66]==97&&NR_CompletedProgram[4]==84,"one real stock finalizer certifies both matching programs");
    NR_WoundPrograms=0;NR_ProgramEnd[4]=0;NR_ProgramEnd[66]=0;NR_CompletedProgram[4]=0;NR_CompletedProgram[66]=0;
    NR_StockProgramEnd=saved;NR_ProgramCaller=caller;
}
inline void PresentedKills(){
    namespace fp=standalone::finisher_presentation;
    using Cause=standalone::hits::BlowCause;
    using Source=fp::ShownBy;
    auto ledger=std::make_unique<fp::Ledger>();
    const fp::Key key{{11,12,1,1},{31,0,42,43},1,99};
    ledger->Presented(7,key,123,Source::StreamProgram);
    auto reused=key;++reused.generation;
    Check(ledger->ForHostKill(7,key,Cause::Melee,true)==Source::StreamProgram&&
          ledger->ForHostKill(7,key,Cause::Finisher,true)==Source::StreamProgram&&
          ledger->ForHostKill(7,key,Cause::Melee,false)==Source::None&&
          ledger->ForHostKill(7,key,Cause::Unknown,true)==Source::None&&
          ledger->ForHostKill(7,reused,Cause::Melee,true)==Source::None,"shown kill belongs to one host melee victim life");
    Check(!fp::StreamLayerShown(8,8,-1,50,50)&&!fp::StreamLayerShown(8,9,0,50,50)&&
          !fp::StreamLayerShown(8,8,0,49,50),"locator alone, another clip and stale phase cannot own death");
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R470_PRESENTATIONS",path,MAX_PATH))return;
    std::ifstream archive{std::filesystem::path(path)};
    namespace contacts=standalone::lethal_contacts;
    using Pre=standalone::hits::ShotPrecondition;
    fp::Key k{};unsigned held{},cause{},expected{},total{},quiet{},stock{};
    float hp{};std::uint64_t hit{};
    constexpr unsigned slot=127;
    const auto saved=contacts::slots[slot];
    std::uint64_t clip{},layer{},sample{},tick{};float phase{};
    while(archive>>k.scope.hostBoot>>k.scope.guestBoot>>k.scope.run>>k.scope.encounter>>
          k.target.spawner>>k.target.occurrence>>k.target.guestId>>k.target.hostId>>k.book>>k.generation>>
          cause>>held>>clip>>layer>>phase>>sample>>tick>>hp>>hit>>expected){
        if(held)ledger->Presented(0,k,tick,Source::SignedRole);
        if(fp::StreamLayerShown(clip,layer,phase,sample,tick))ledger->Presented(0,k,tick,Source::StreamLayer);
        const bool shown=ledger->ForHostKill(0,k,static_cast<Cause>(cause),true)!=Source::None;
        Check(shown==bool(expected),"archived victim presentation selects the expected settlement");
        const contacts::Key victim{k.scope,k.target,{k.book,k.generation,10,20}};
        contacts::slots[slot]={};contacts::slots[slot].key=victim;contacts::slots[slot].serial=hit;
        if(shown){
            Check(!ledger->ClaimUnshown(0,k,[]{return true;}),"a late visible draw blocks the final stock claim");
            const auto claim=contacts::ClaimShot(slot,victim,hit,[&]{return hp>0?Pre::None:Pre::HpChanged;},[]{return true;});
            Check(claim==Pre::None,"health debit owns the numbered contact");
            hp-=hp;++quiet;
        }else{
            Check(ledger->ClaimUnshown(0,k,[&]{return contacts::Claim(slot,victim);}),"original stock fallback owns the unseen life");
            hp=0;++stock;
        }
        Check(hp==0&&!contacts::Claim(slot,victim),"death settles once and prevents a second attack");
        ++total;
    }
    contacts::slots[slot]=saved;
    Check(archive.eof()&&total==13&&quiet==9&&stock==4,"exact thirteen recorded deaths and nine verified quiet routes");
    std::printf("PASS r470 archive replay: %u/%u health-only from retained presentation evidence\n",quiet,total);
}
inline void Run(){
    PresentedKills();
    Completion();
    wchar_t path[MAX_PATH]{};
    if(GetEnvironmentVariableW(L"NR_R276_TERMINALS",path,MAX_PATH)){
        std::ifstream archive{std::filesystem::path(path)};
        unsigned total{};
        for(r244_tests::Recording row;archive>>row.run>>row.encounter>>row.spawner>>row.occurrence>>row.host>>row.guest>>
            row.root>>row.intro>>row.finish>>row.playerClip>>row.enemyClip>>row.playerActionGeneration>>row.enemyActionGeneration>>
            row.arrival>>row.decisionTick>>row.episode>>row.wire>>row.phase;){
            for(auto* body:{&row.partner,&row.infected,&row.physical})archive>>body->id>>body->generation>>body->before>>body->after;
            Check(bool(archive),"complete historical terminal recording");
            r244_tests::Replay(row,false);r244_tests::Replay(row,true);++total;
        }
        Check(total==3,"r272 head and chest stabs and r268 chest stab");
        std::puts("PASS r276 archived r272 clicker wires 3 and 200 and r268 wire 4 rebind before a single start");
    }
    Death(2,1,2);Death(7,2,4);Death(8,1,1);
    std::puts("PASS r276 credited death settles one live occurrence once after either victim role releases");
    using namespace standalone;
    using namespace rendered_stage;
    const ConcealedModel saved{8,31,99,0x200,0x300,4,0xff,3};
    auto current=saved;current.mask=0;
    const auto hidden=ObjectVisibility(0,3,50,52);
    Check(saved.Restore(current,hidden,hidden)==3,"native show can recover only the saved active view bits");
    auto replaced=current;++replaced.model;
    Check(!saved.Restore(replaced,hidden,hidden),"a relocated model cannot inherit another model's hide");
    ++current.generation;
    Check(!saved.Restore(current,hidden,hidden)&&!saved.Restore(saved,hidden,ObjectVisibility(0,1,50,52)),
          "recycled actor and changed views cannot authorize visibility writes");
    std::puts("PASS r276 visibility restoration requires the same live model and active views");

    using bystander::Pose;
    const Pose origin{{0,0,0,1},{0,0,0,1}};
    for(auto distance: {19.511f,9.108f,9.507f}){
        ordinary_locator::ReleasedMotion motion{};Pose stock=origin,shown{};
        stock.position[0]=distance;
        Check(motion.Place(origin,stock,10,100,shown)&&ordinary_locator::Metres(shown,origin)<.001f,"release begins at the last draw");
        Check(motion.Place(origin,stock,11,116,shown)&&shown.position[0]>.39f&&shown.position[0]<.41f,"next draw at measured frame interval");
        Check(motion.Place(origin,stock,11,119,shown)&&shown.position[0]<.41f,"two jobs cannot advance one render twice");
        Check(!motion.Place(origin,stock,14,150,shown),"an unobserved draw gap ends hand-back");
    }
    std::puts("PASS r276 released navigation and stock death carry the prior measured draw");

    Pose observer=origin;observer.position[0]=1.638f;
    constexpr float half=176.3f*3.14159265f/360.f;
    observer.rotation={0,std::sin(half),0,std::cos(half)};
    bystander::RoleCalibration anchor{origin,observer,776};Pose expected{};
    Check(anchor.At(observer,expected)&&pair_alignment::SamePlayerPose(expected,origin,.001f,.99999f),"measured initiator facing at the same role phase");
    auto later=observer;later.position[2]+=.12f;
    Check(anchor.At(later,expected)&&std::abs(ordinary_locator::Metres(expected,origin)-.12f)<.001f,"the role advances its own clip after the owner sample");
    Check(!bystander::RoleCalibration{}.At(observer,expected),"an absent owner phase supplies no calibrated target");
    bystander::Frame packet{};auto& stage=packet.move;stage.target={7,9,11,0};stage.move=13;stage.enemyMove=17;
    stage.clips=terminal_tracks::pairs[0];stage.action=2;stage.stage=3;stage.victim=1;stage.solved=true;stage.seconds={1,2};
    stage.ticket={2,2,0,{31,32},0,0};packet.sequence=5;packet.infected=origin;stage.reference=origin;
    packet.terminalRoles=bystander::MeasuredTerminal{{origin,observer},{.24f,.75f},3,15};
    bystander::evidence::Journal ownerJournal;const bystander::evidence::Bodies bodies{{{10,11,12,4},{20,21,22,5}}};
    bystander::PlacedPhases ownerPlaced{};ownerPlaced.sampledFrame=15;ownerPlaced.clip=stage.clips;
    ownerJournal.Writer(8,100,packet,true,bodies,"owner","observed",-1,false,{.24f,.75f},ownerPlaced);
    auto next=packet;++next.sequence;
    const auto capture=[](const bystander::evidence::Body&,tw_trace::Pose& pose){pose.rotation={0,0,0,1};return true;};
    ownerJournal.After(8,101,15,0,10,capture);
    Check(!ownerJournal.OwnerMeasurement(8,102,next,bodies),"both role draws are required");
    ownerJournal.After(8,101,15,1,20,capture);
    const auto source=ownerJournal.OwnerMeasurement(8,102,next,bodies);
    auto other=bodies;++other[0].generation;
    Check(source&&source->wire==5&&source->render==15&&!ownerJournal.OwnerMeasurement(8,102,next,other)&&
          !ownerJournal.OwnerMeasurement(8,251,next,bodies),"post-pass evidence matches identities, phases, render and source wire");
    for(bool owner:{false,true}){
        nr_enemy::Link route{};route.host=!owner;route.hostBoot=99;route.joinBoot=22;route.run=1;route.encounter=2;
        auto modern=bystander::Encode(route,packet,false,0,true,true,owner,true,true);bystander::Received received{};
        Check(modern[3]==(owner?'8':'7')&&bystander::Decode(modern,route,received)&&received.frame.terminalRoles&&
              received.frame.terminalRoles->phase==packet.terminalRoles->phase,"two independently measured phases on both routes");
        auto legacy=bystander::Encode(route,packet,false,0,true,true,owner,true,false);
        Check(legacy[3]<'7'&&bystander::Decode(legacy,route,received)&&!received.frame.terminalRoles,"old negotiated form clears prior calibrated roles");
        modern.pop_back();Check(!bystander::Decode(modern,route,received),"incomplete signed role payload refused");
    }
    std::puts("PASS r276 terminal role placement uses the initiator at the matching phase");

    using namespace player_draw;
    constexpr std::array<std::uint32_t,6> empty{0x20003,1,0x2000d,0,0x20004,0};
    auto clip=clicker_pose::RoleProgram(8,{0x9000,30},.5f);
    const auto body=[](std::uint64_t asset){return asset==0x9000?Fact::Yes:Fact::Unknown;};
    Check(OutputLayer(empty,body)==Fact::No&&OutputLayer(clip,body)==Fact::Yes,"empty and contributing slot-zero program");
    clip[6]=1;Check(OutputLayer(clip,body)==Fact::Unknown,"invalid or unobserved evaluation stays unknown");
    std::array<float,12> rest{1,1,1,0,0,0,0,1,0,0,0,1},hold=rest;
    hold[7]=-1;Check(ReferenceJoint(hold,rest)==Fact::Yes,"equivalent quaternion signs at reference");
    hold[8]=.25f;Check(ReferenceJoint(hold,rest)==Fact::No,"valid stationary non-reference pose");
    Check(Fault(Fact::Yes,Fact::No)==Fact::No&&Fault(Fact::No,Fact::No)==Fact::Yes&&
          Fault(Fact::Unknown,Fact::Yes)==Fact::Yes&&Fault(Fact::Yes,Fact::Unknown)==Fact::Unknown,"single-draw abnormal and unknown outcomes");
    const std::array<std::uint32_t,14> copied{0x20003,2,0x60007,0,0x9000,0,1,0,0x4000f,1,0,0,0x20004,0};
    Check(RecordedLayer(copied,body)==Fact::Yes&&OutputLayer(copied,body)==Fact::Unknown,"follow the native output slot copy");
    const std::array<std::uint32_t,18> additive{0x20003,2,0x60007,0,0x9000,0,0,0,
        0x2000d,1,0x60008,0,1,0,2,0x3f800000,0x20004,0};
    Check(RecordedLayer(additive,body)==Fact::Yes,"additive overlay keeps a contributing base at full weight");
    auto replaceBase=additive;replaceBase[14]=1;
    Check(RecordedLayer(replaceBase,body)==Fact::No,"full ordinary replacement uses the empty overlay");
    const std::array<std::uint32_t,18> savedProgram{0x20003,1,0x60007,0,0x9000,0,0,0,
        0x40022,0,111,0,0x40021,0,222,0,0x20004,0};
    Fact stored{};bool complete{};
    const auto readStore=[&](std::uint64_t node,bool write,Fact f){
        if(write&&node==111)stored=f;
        return !write&&node==222?stored:Fact::Unknown;
    };
    Check(RecordedLayer(savedProgram,body,readStore,complete)==Fact::Yes&&complete,"capture and restore from the same playback store");
    auto foreign=savedProgram;foreign[14]=333;
    Check(RecordedLayer(foreign,body,readStore,complete)==Fact::Unknown&&complete,"foreign snapshot cannot inherit a layer");
    Check(PartialReference(Fact::Yes,Fact::No)==Fact::Yes&&PartialReference(Fact::Yes,Fact::Yes)==Fact::No&&
          PartialReference(Fact::Yes,Fact::Unknown)==Fact::Unknown,"upper near reference distinguishes partial, full and unreadable");
    auto invalid=copied;invalid[10]=2;
    Check(RecordedLayer(invalid,body)==Fact::Unknown,"invalid copy destination remains unknown");
    hold=rest;hold[4]=.052336f;hold[7]=.99863f;
    Check(NearReferenceRotation(hold,rest)==Fact::Yes&&ReferenceJoint(hold,rest)==Fact::No,"small angle is a partial-reference candidate");
    hold[4]=.1f;hold[7]=.994987f;
    Check(NearReferenceRotation(hold,rest)==Fact::No,"upper body outside tolerance");
    hold[7]=std::numeric_limits<float>::quiet_NaN();
    Check(NearReferenceRotation(hold,rest)==Fact::Unknown,"unreadable upper body");
    namespace fp=standalone::finisher_presentation;
    using Cause=standalone::hits::BlowCause;
    Check(!fp::stageFirst&&!fp::ownsDeath&&!fp::noEmptyPose,"presentation flags are clear before configuration");
    fp::Key life{{1,2,3,4},{5,0,6,7},8,9};
    auto recycled=life;++recycled.generation;
    auto otherRoom=life;++otherRoom.scope.encounter;
    auto ledger=std::make_unique<fp::Ledger>();
    for(const unsigned wire:{93u,95u}){
        ledger->Receipt(life,90,wire,11,100);
        Check(ledger->Pending(life,wire,599,true)&&!ledger->Pending(otherRoom,wire,599,false)&&
              !ledger->Pending(recycled,wire,599,false),"one exact pending debit within original deadline");
        ledger->Decide(life.scope,wire,599,true,nullptr,true);
        Check(!ledger->Pending(life,wire,600,true),"confirmed terminal stage releases settlement");
        ledger->SettledStage(life,wire,600);
        ledger->Started(life,90,wire,11,{12,13,11,14,599,400,15});
        const auto e=ledger->ForDeath(life,wire,Cause::Finisher);
        for(auto otherCause:{Cause::Gun,Cause::Headshot,Cause::Explosive,Cause::Unknown}){
            Check(!ledger->ForDeath(life,0,otherCause).wire&&!ledger->ForDeath(life,wire,otherCause).wire,
                  "a stock non-melee kill cannot inherit a playing victim clip on either settlement path");
        }
        Check(e.wire==wire&&!ledger->Playing(recycled,wire).wire,"started role belongs to the same generation");
        Check(ledger->Hold(e,77,600,false,nullptr),"confirmed victim holds before attack and cancellation");
        Check(ledger->Hold(e,77,610,true,nullptr)&&ledger->Playing(life,wire).nativeZero,"native zero bypasses fallback");
        auto positive=std::make_unique<fp::Ledger>();
        positive->Started(life,90,wire,11,e.clip);
        Check(positive->Hold(e,77,600,false,nullptr)&&positive->Hold(e,77,1248,false,nullptr)&&
              !positive->Hold(e,77,1249,false,nullptr),"deadline is measured from the start of the signed victim clip");
        unsigned cancels{},entries{};
        const auto stock=[&]{
            return ej::SettlePeerDeath({},[]{return ej::DeathReading{ej::MeleeAtDeath::ReplicaPair,{1,2,3,4,9,10}};},
                [&](const auto&){++cancels;return true;},[&]{++entries;return true;},[](bool){return true;});
        };
        if(!ledger->Hold(e,77,611,true,nullptr))stock();
        Check(!entries&&!cancels,"recorded native-zero case reaches neither AbortExact nor stock");
        if(!positive->Hold(e,77,1250,false,nullptr)){
            const auto first=stock();
            if(!first.issued)ej::SettlePeerDeath(first.released,[]{return ej::DeathReading{ej::MeleeAtDeath::Free,{}};},
                [&](const auto&){++cancels;return true;},[&]{++entries;return true;},[](bool){return true;});
        }
        Check(entries==1&&cancels==1,"positive HP after the bound reaches the existing release and one stock entry");
        positive->Issued(life,wire);
        auto repeat=e.clip;repeat.started+=100;
        positive->Started(life,90,wire+1000,11,repeat);
        Check(positive->Playing(life,wire+1000).clip.started==e.clip.started,"repeated signed sample cannot extend the same native allocation");
        Check(positive->Playing(life,wire).issued&&!positive->Hold(e,77,1250,false,nullptr),"fallback cannot reenter hold after issue");
    }
    ledger->Receipt(life,130,132,11,400);
    ledger->Receipt(life,130,132,11,750);
    Check(!ledger->Pending(life,132,901,true)&&!ledger->Playing(life,132).wire&&
          !ledger->Playing(life,182).wire,"duplicate cannot renew deadline, refused and missing have no attack hold");
    for(auto why:{"physical role or unavailable","binding or connection changed","victim action interrupted","victim clip ended"}){
        fp::Ledger& fresh=*ledger;
        static unsigned wire=300; ++wire;
        fresh.Started(life,wire,wire,11,{12,13,11,14,100,600,15});
        auto e=fresh.Playing(life,wire);
        Check(!fresh.Hold(e,99,101,false,why),"interrupt, rescue, disconnect or end delegates immediately");
    }
    Check(!fp::Melee(Cause::Gun)&&!fp::Melee(Cause::Headshot)&&!fp::Melee(Cause::Explosive)&&!fp::Melee(Cause::Unknown)&&
          fp::Melee(Cause::Melee)&&fp::Melee(Cause::Finisher),"gun, explosive and untyped fire skip melee ownership");
    Check(fp::SameSample(20,2,4,20,2,4)&&!fp::SameSample(20,2,4,21,2,4)&&!fp::SameSample(20,2,4,20,3,4)&&
          !fp::SameSample(20,2,4,20,2,5),"only a continuous handle, generation and stream may recover a partner pose");
    standalone::player_draw::Offer(1,{992,1,2,3,0,true},100);
    Check(standalone::player_draw::watches[1].load().through==2100,"partner exit includes the full two-second reference window");
    {
        fp::Ledger& f=*ledger;
        const fp::Clip victimClip{10,20,30,40,500,1600,11,50};
        f.Started(life,820,820,30,victimClip);
        const auto e=f.ForDeath(life,820,Cause::Finisher);
        f.LethalStep(e,520);f.Checked(e,"victim current action empty",550);
        f.Debit(e,77,552,.87f,true);
        f.DeadClip(recycled,541);f.DeadClip(life,40);
        auto got=f.Playing(life,820);
        Check(got.debitZero&&got.lethalStep==520&&got.failedTick==550&&got.deathPhase==.87f&&got.drawnClip==40&&
            !got.issued&&!got.nativeZero,"signed health debit is separate from natural zero and fallback");
        f.DeadClip(life,41);f.DeadClip(life,40);
        Check(f.Playing(life,820).drawnClip==41,"a different completed post-death clip remains observable");
        Check(!f.ForDeath(otherRoom,820,Cause::Melee).wire&&!f.ForDeath(recycled,820,Cause::Finisher).wire&&
            !f.ForDeath(life,820,Cause::Gun).wire,"signed debit cannot cross cause, encounter or generation");
    }
    {
        namespace enemies=standalone::enemies;
        namespace gc=standalone::guest_combat;
        namespace damage=standalone::peer_death_damage;
        using Rig=r41_wound_tests::Fixture;
        auto rig=std::make_unique<Rig>(false);
        const auto oldBase=enemies::base;const auto oldHealth=gc::originalHealth;
        enemies::base=r41_wound_tests::image;fp::ownsDeath=true;
        gc::originalHealth=[](void* component,float hp,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
            auto& f=*Rig::active;
            Check(reinterpret_cast<std::uintptr_t>(component)==f.Hp(0)&&gc::issuingComponent==f.Hp(0)&&
                enemies::applyingHostHealth==f.rows[0].key.id&&hp==f.Value(0)&&!a&&!b&&c==1&&!d,
                "the existing native finishing health method receives exactly the remaining HP on its signed component");
            ++f.writes;f.Set(0,0);
        };
        native::Write(rig->bodies[0]->Address(),r41_wound_tests::image+standalone::enemy_death::retail::Classes.front());
        const auto target=damage::Identify(rig->bodies[0]->Address(),rig->rows[0].key.id);
        Check(target.Same(),"settlement fixture identifies the actual component");
        auto key=life;key.generation=target.actor.handle.generation;
        // Wire, first-settlement offset and historical decision. Controller fields and phase
        // are controlled alternatives because the archived combined refusal omits its operands.
        struct Row {unsigned wire,offset;bool started;};
        for(auto r:std::array<Row,14>{{{5,2672,true},{72,1344,true},{97,2375,true},{131,1797,true},
              {149,203,true},{163,1031,true},{189,1125,true},{26,0,false},{66,0,false},{164,0,false},
              {93,31,true},{95,0,true},{132,0,false},{182,0,false}}}){
            auto& record=fp::ledger;key.scope.run+=1;
            if(r.started)record.Started(key,r.wire,r.wire,30,{10,target.actor.handle.slot,30,40,100,4000,11,target.component});
            auto row=record.ForDeath(key,r.wire,Cause::Finisher);rig->Set(0,25.5f);
            const auto plan=[&](bool bound,bool physical,const char* check){
                return enemies::PlanVictimDeath(target,row,77,rig->Value(0),bound,100+r.offset,
                    [=]{return !physical;},[=](auto&){return check;},[]{return std::optional<float>{.75f};},[](const auto&){return true;});
            };
            fp::ownsDeath=false;Check(!plan(true,false,nullptr).debit,"disabled switch delegates unchanged");fp::ownsDeath=true;
            const auto early=plan(true,false,nullptr);
            Check(early.waiting==r.started&&!early.debit,"signed owner zero alone cannot cut a playing victim at an arbitrary phase");
            record.LethalStep(row,100+r.offset,false);
            row=record.ForDeath(key,r.wire,Cause::Finisher);
            const auto good=plan(true,false,nullptr);
            Check(good.debit==r.started,"refused or missing stage cannot enter the health-only mechanism");
            if(!r.started)continue;
            ej::PeerDeathDamage result{};const unsigned before=rig->writes;
            Check(enemies::DebitFinisher(target,row,77,rig->Value(0),good.phase,result)&&result.CanConfirmDeath()&&
                rig->Value(0)==0&&rig->writes==before+1,"confirmed signed clip gets one positive-to-zero native debit");
            Check(!plan(true,false,nullptr).debit,"a second observation of zero causes no debit");
            rig->Set(0,10);
            Check(!plan(false,false,nullptr).debit&&!plan(true,true,nullptr).debit&&
                !plan(true,false,"victim action instance changed").debit,"disconnect, physical victim or changed allocation refuse a debit");
        }
        // Archive offsets are local guest times. Each contact held a verified victim
        // before the controller cleared. The phase value is a controlled fixture input.
        struct ReleasedVictim {unsigned wire,hit,hold,release,length;};
        for(const auto r:std::array<ReleasedVictim,4>{{{2,2,140,906,1401},{6,3,484,953,1401},
                {44,7,1000,1500,1667},{51,3,360,813,2134}}}){
            ++key.scope.run;
            auto& record=fp::ledger;
            record.Started(key,r.wire,r.wire,30,{10,target.actor.handle.slot,30,40,100,r.length,11,target.component});
            const auto plan=[&](unsigned elapsed,bool hostDeath,bool empty,bool stable,unsigned hit){
                auto row=record.ForDeath(key,r.wire,Cause::Melee);
                return enemies::PlanVictimDeath(target,row,hit,25.f,true,100+elapsed,[]{return true;},
                    [=](auto&){return empty?"victim current action empty":nullptr;},
                    []{return std::optional<float>{.5f};},[=](const auto&){return stable;},0,hostDeath);
            };
            Check(plan(r.hold,true,false,true,r.hit).waiting,"host kill lets the verified victim action finish");
            Check(!plan(r.release,true,true,true,r.hit+1).debit,"another contact cannot claim a retired victim");
            const auto done=plan(r.release,true,true,true,r.hit);
            Check(done.debit&&!done.waiting,"same held host kill settles without a second attack after stock release");
            rig->Set(0,25.f);ej::PeerDeathDamage result{};
            auto row=record.ForDeath(key,r.wire,Cause::Melee);
            Check(enemies::DebitFinisher(target,row,r.hit,25.f,done.phase,result)&&result.CanConfirmDeath(),
                "retired host victim receives one confirmed health debit");
            Check(!plan(r.release,true,true,true,r.hit).debit,"a repeated release cannot debit twice");
        }
        {
            ++key.scope.run;
            fp::Clip heldClip{10,target.actor.handle.slot,30,40,100,1901,11,target.component};
            heldClip.lineage={33,4,55};
            auto& record=fp::ledger;
            record.Started(key,11,14,30,heldClip);
            const auto testPlan=[&](unsigned tick,const char* why,bool guest,bool stable){
                auto entry=record.ForDeath(key,14,Cause::Melee);
                return enemies::PlanVictimDeath(target,entry,4,10.f,true,tick,[]{return true;},
                    [&](auto& action){
                        if(why&&std::string_view(why)=="fourth role occupied"){
                            action.instance=77;action.generation=142452;action.name=30;action.lineage=heldClip.lineage;
                        }
                        return why;
                    },[]{return std::optional<float>{.4f};},[=](const auto&){return stable;},0,guest);
            };
            Check(testPlan(381,nullptr,true,true).waiting,"wire 14 waits on the original victim");
            auto occupied=testPlan(506,"fourth role occupied",true,true);
            Check(occupied.waiting&&!occupied.debit,"same stage with a fourth role keeps its original deadline");
            Check(testPlan(600,"victim current action empty",true,true).debit,"later verified retirement uses only health");
            auto stale=record.Playing(key,14);
            record.EndScope(key.scope,601);
            Check(!record.HeldDeathCurrent(stale,4),"ended scope revokes a held host death");
        }
        std::puts("PASS r470 held host melee settles after verified victim release without another attack");
        auto& publication=fp::ledger;
        ++key.scope.run;
        publication.AwaitVictim(key,500,500,30,100);
        auto pending=publication.ForDeath(key,0,Cause::Finisher);
        const auto waiting=[&](const fp::Entry& entry,std::uint64_t tick){
            return enemies::PlanVictimDeath(target,entry,77,10.f,true,tick,[]{return true;},
                [](auto&){return static_cast<const char*>(nullptr);},[]{return std::optional<float>{1.f};},[](const auto&){return true;});
        };
        Check(waiting(pending,599).waiting&&!waiting(pending,601).waiting&&
            publication.ForDeath(key,0,Cause::Finisher).fallback,"only the signed victim has a bounded publication wait");
        publication.AwaitVictim(key,501,501,30,700);
        publication.LostVictim(key,501,701,"signed attacker changed before victim publication");
        Check(!waiting(publication.ForDeath(key,0,Cause::Melee),702).waiting,"interruption cancels publication immediately");
        publication.AwaitVictim(key,502,502,30,800);
        publication.Started(key,502,502,30,{10,target.actor.handle.slot,30,40,800,1000,11,target.component});
        auto attached=publication.ForDeath(key,0,Cause::Finisher);
        Check(waiting(attached,850).debit&&!waiting(attached,3000).debit,"published signed role can finish when its clip ends");
        publication.Receipt(key,503,503,30,851);publication.Decide(key.scope,503,852,false,"refused stage");
        Check(!waiting(publication.ForDeath(key,0,Cause::Melee),853).debit,"a newer refusal cannot inherit an older victim");
        using Action=standalone::victim_roots::Action;
        const Action accepted{11,22,{33,4,55},66};
        auto separate=accepted;separate.instance=77;separate.name=88;separate.generation=99;
        auto prior=separate;--prior.lineage.step;
        using Route=fp::BindingRoute;
        const auto matches=standalone::player_dodge::SignedVictimBinding;
        Check(matches(accepted,accepted,{})==Route::Allocation&&matches(accepted,separate,{})==Route::Lineage&&
            matches(accepted,separate,separate)==Route::Allocation&&matches(accepted,prior,{})==Route::None&&matches(accepted,prior,separate)==Route::None,"unpublished victim is rechecked, an unrelated prior stage never owns the debit");
        // A signed marker outlives its retired controller. Its time and identity never transfer to another hit or role.
        const auto retire=[&](unsigned wireId){
            publication.Started(key,wireId,wireId,30,{10,target.actor.handle.slot,30,40,100,300,11,target.component},Route::Lineage);
            auto ticket=publication.ForDeath(key,wireId,Cause::Finisher);
            publication.LethalStep(ticket,299,false);
            return publication.ForDeath(key,wireId,Cause::Finisher);
        };
        const auto retiredPlan=[&](const fp::Entry& ticket,unsigned wireId,unsigned hitId,std::uint64_t when){
            return enemies::PlanVictimDeath(target,ticket,hitId,rig->Value(0),true,when,[]{return true;},
                [](auto&){return "victim current action empty";},[]{return std::optional<float>{};},[](const auto&){return false;},wireId);
        };
        const auto marked=retire(504);rig->Set(0,25.5f);
        Check(marked.bindingRoute==Route::Lineage&&retiredPlan(marked,504,77,10299).debit,"retired marker remains valid up to 10 seconds after observation");
        auto changedClip=marked;++changedClip.clip.generation;
        Check(!retiredPlan(changedClip,504,77,1131).debit,"a different animation allocation generation cannot spend a marker");
        const auto capped=retire(505);
        Check(!retiredPlan(capped,505,77,10300).debit&&publication.ForDeath(key,505,Cause::Finisher).retiredMarkerCapExpired,
            "retired marker cap has a separate per-kill counter");
        const auto wrongWire=retire(506);
        Check(!retiredPlan(wrongWire,505,77,1131).debit,"a different signed wire cannot spend a retired marker");
        auto knownHit=retire(507);
        publication.Hold(knownHit,77,300,false,nullptr);knownHit=publication.ForDeath(key,507,Cause::Finisher);
        Check(!retiredPlan(knownHit,0,78,1131).debit&&!retiredPlan(knownHit,506,77,1131).debit&&retiredPlan(knownHit,0,77,1131).debit,
            "wireless settlement must have already bound this exact signed hit");
        publication.EndScope(key.scope,1132);
        Check(!retiredPlan(knownHit,0,77,1133).debit,"ending the encounter revokes a cached retired marker");
        const auto settledContact=retire(508);
        publication.SettledStage(key,508,200,77);publication.SettledStage(key,508,210,78);
        Check(publication.Playing(key,508).hit==77,"enabled ownership retains the first signed hit on an undecided stage");
        fp::ownsDeath=false;
        publication.SettledStage(key,settledContact.wire,220,78);
        Check(publication.Playing(key,508).hit==78,"disabled ownership preserves the previous stage-only hit accounting");
        gc::originalHealth=oldHealth;enemies::base=oldBase;
    }
    std::puts("PASS r373 signed finisher health debit and victim check evidence");
    std::puts("PASS r373 retired lethal markers keep their signed life and report the binding route");
    std::puts("PASS r368 switched stage settlement, victim clip ownership and partner pose continuity");
    std::puts("PASS r368 player draw follows slot copies and measures upper-body reference rotations");
    std::puts("PASS r276 player draws distinguish an empty layer, the reference pose, a valid hold and unknown evidence");
}
}
