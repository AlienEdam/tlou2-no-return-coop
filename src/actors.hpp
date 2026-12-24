#pragma once
#include "lib/join-run/assets.hpp"
#include "lib/join-run/body.hpp"
#include "animation_native.hpp"
#include "equipment_native.hpp"
#include "partner_bench_capture.hpp"
#include "hideout_positions.hpp"
#include <chrono>
#include "player_shot_events.hpp"
#include "partner_flashlight_native.hpp"
#include "partner_backpack_vm.hpp"
#include "encounter_departure.hpp"
#include "partner_ownership.hpp"
#include "failed_board_game.hpp"
#include "encounter_outcome_native.hpp"
#include "boss_infected.hpp"
#include "encounter_wait.hpp"
#include "local_hud.hpp"
#include "partner_navigation.hpp"
#include "process_activity.hpp"
#include "partner_wait.hpp"
#include "partner_layer_packages.hpp"
#include "body_read.hpp"
#include "lib/method6/enemy/infected_clip_banks.hpp"

namespace standalone::bench {
namespace extra {
Lamp SampleLamp(const SceneState&,Id,void*);
void SampleBackpack(const SceneState&,mem::Handle,Id,void*);
void Tick(const SceneState&,bool,bool,mem::Handle,const native_join::Body&,Id,void*);
}
Sample Capture(SceneState scene,const native_join::Body& player,Id now);
void Present(bool paired,Id ticket,native_join::native::Handle local,native_join::native::Handle partner,
             const native_join::Presence& peer,Id now,void* vm);
}
namespace standalone::actors {
using namespace native_join;
using native::Handle;
namespace run_end = failed_board::retirement::run_end;
inline Handle owned{}, ownerLife{};
inline Place ownedPlace{};
inline std::uint64_t ownedTicket{}, ownedLook{}, triedTicket{}, triedLook{}, firstTry{};
inline Handle triedLife{};
inline Place triedPlace{};
inline bool attempted{}, retiring{};
inline outfits::Selection outfit;
inline std::uint64_t retryAssetsAt{};
inline std::uint32_t triedCharacter{};
inline std::unique_ptr<appearance::NativeAssets> assets;
inline std::unique_ptr<nr::AppearanceAssetLoader<appearance::NativeAssets>> loader;
inline auto& posesApplied=animation::rootApplied;
inline std::atomic<unsigned long long> refused{}, cleanupRequests{};
inline std::atomic<std::uint32_t> encounterStart{};
inline thread_local bool spawningPartner{};
inline std::atomic<std::uintptr_t> registeringActor{};
inline std::atomic<std::uintptr_t> cameraPartner{};
inline std::atomic<bool> departing{};
inline std::atomic<unsigned> returnReleases{};
inline std::atomic_flag updating=ATOMIC_FLAG_INIT;
inline std::atomic<std::uint64_t> scripts{};
inline std::atomic<unsigned> travelRebinds{},engineReleases{};
#include "partner_mode_hooks.inl"

inline Place CurrentPlace(Scene scene) {
    if(scene!=Scene::Hub && scene!=Scene::Encounter)return {};
    using Select=std::uintptr_t(__fastcall*)(void*,bool,bool);
    Place place{};
    __try {
        const auto task=reinterpret_cast<Select>(native::game+0x1b73b10)(reinterpret_cast<void*>(native::game+0x933c850),false,false);
        std::uintptr_t def{};unsigned phase{};
        if(!task||!native::Read(task+0x120,def)||!def||!native::Read(def+0x6c,phase)||
           phase!=(scene==Scene::Encounter?1u:2u)||!native::Read(def+8,place.node)||!native::Read(task+8,place.sub))return {};
        place.start=scene==Scene::Encounter?encounterStart.load():0;
        return place;
    } __except(NR_FREEZE_FILTER(39, EXCEPTION_EXECUTE_HANDLER)) {return {};}
}
inline bool BodyOf(Handle h,Body& body) {
    namespace br=body_read;
    br::local.Read();
    const auto who=native::Resolve(h);
    if(!who){br::local.Fail(br::Unresolved);return false;}
    alignas(16) Body frame{};
    if(!animation::ReadNativeBody(who,frame)){br::local.Fail(br::Exception);return false;}
    if(native::Resolve(h)!=who){br::local.Fail(br::Moved);return false;}
    if(br::LaneNeedsFix(frame))br::local.Lane(frame);
    br::FixLane(frame);
    if(const auto fault=br::Classify(frame);fault!=br::FaultCount){br::local.Fail(fault,&frame);return false;}
    br::local.Ok();body=frame;
    return ValidBody(body);
}
inline void ForgetOwned() {
    ForgetMode();
    partner_packages::monitor.Detach();
    partner_flashlight::Reset();
    if(owned.slot){
        process_activity::Note(process_activity::Event::LifetimeForgotten,0,0,owned.slot,owned.generation);
        encounter_outcome::Observe(encounter_outcome::Event::Removed,encounterStart.load(),owned.slot,owned.generation);
    }
    animation::Bind({});registeringActor=0;cameraPartner=0;
    owned={};ownerLife={};ownedPlace={};ownedTicket=ownedLook=0;retiring=false;shared.actorPresent=false;
}
inline bool SeatAvailable() {
    Handle seat{};
    return native::Read(native::game+0x41227c0,seat)&&
        GenerationGone(seat,[](auto at,auto& v){return native::Read(at,v);});
}
inline void RemoveOwned(encounter_outcome::ReturnKey result = {}) {
    partner_packages::monitor.Detach();
    partner_flashlight::Reset();
    animation::Bind({});
    const auto refusedRemoval=[&]{if(result.token)run_end::Refuse(result.token,"removal seat changed");};
    if(!owned.slot){refusedRemoval();return;}
    registeringActor=0;
    const auto body=native::Resolve(owned);
    if(!body||native::Seat(1)!=owned){refusedRemoval();ForgetOwned();return;}
    if(retiring||native::Seat(0)==owned){refusedRemoval();return;}
    ResetBeforeRemoval();
    encounter_outcome::Observe(encounter_outcome::Event::Retirement,encounterStart.load(),owned.slot,owned.generation);
    retiring=true;
    const auto life=owned;
    if(result.token)run_end::Arm({result,body,life,native::Seat(0)},run_end::Current());
    const auto op=process_activity::Note(process_activity::Event::RetireEntered,0,body,life.slot,life.generation);
    __try {
        // Retail deferred process removal consumes a generation-checked handle.
        using Remove=void(__fastcall*)(const Handle*);
        reinterpret_cast<Remove>(native::game+0x1341480)(&owned);
        process_activity::Note(process_activity::Event::RetireReturned,op,body,life.slot,life.generation);
        ++cleanupRequests;++shared.removals;
    } __except(NR_FREEZE_FILTER(40, EXCEPTION_EXECUTE_HANDLER)) {
        process_activity::Note(process_activity::Event::RetireFault,op,body,life.slot,life.generation);
        if(result.token){run_end::Refuse(result.token,"removal fault");run_end::guard.Cancel();}
        ++refused;
    }
}
inline bool Create(Handle owner,Place place,std::uint64_t ticket,std::uint64_t look,const Body& body) {
    if(!look||!loader||!loader->ReadyFor(look)||!ValidBody(body)||!native::Resolve(owner)||
       native::Seat(0)!=owner||!SeatAvailable())return false;
    struct alignas(16) Extra { std::array<std::uint64_t,8> words{}; };
    using Spawn=Handle*(__fastcall*)(Handle*,int,const Body*,const Body*,std::uint64_t,Extra*);
    Extra extra;Handle result{};alignas(16) const Body frame=body;
    const auto lookField=native::game+0x4162d10;
    std::uint64_t localSelection{};
    if(!native::Read(lookField,localSelection)||!native::Write(lookField,look))return false;
    // The retail spawner accepts two current frames and a 64-byte option block.
    // Use only locally constructed data. No peer-supplied handle or script address.
    registeringActor=0;
    const auto op=process_activity::Note(process_activity::Event::SpawnEntered,0,0,0,0,look);
    __try {
        spawningPartner=true;
        __try {reinterpret_cast<Spawn>(native::game+pin::SpawnPlayer.rva)(&result,1,&frame,&frame,look,&extra);}
        __finally {
            spawningPartner=false;
            // The two Player::Init name sites run inside Spawn. Retire the address even on an early native return.
            registeringActor=0;
            native::Write(lookField,localSelection);
        }
    } __except(NR_FREEZE_FILTER(41, EXCEPTION_EXECUTE_HANDLER)) {
        process_activity::Note(process_activity::Event::SpawnFault,op,0,result.slot,result.generation,look);
        navigation::EndConstruction(0,{});registeringActor=0;cameraPartner=0;return false;
    }
    result.reserved=0;
    const auto actor=native::Resolve(result);
    process_activity::Note(process_activity::Event::SpawnReturned,op,actor,result.slot,result.generation,look);
    if(!actor||result!=native::Seat(1)||result==owner){navigation::EndConstruction(0,{});registeringActor=0;cameraPartner=0;return false;}
    navigation::EndConstruction(actor,result);
    if(run_end::observing.load())run_end::guard.Cancel();
    owned=result;ownerLife=owner;ownedPlace=place;ownedTicket=ticket;ownedLook=look;retiring=false;
    std::uint64_t actual{};
    if(native::Seat(0)!=owner||!native::Read(actor+0x180,actual)||actual!=look) {
        RemoveOwned();return false;
    }
    animation::Retain(owner,owned,place,ticket);
    ++shared.spawns;shared.actorPresent=true;return true;
}
inline bool PublishScene(std::uint64_t now) {
    const auto scene=native::CurrentScene();
    const auto sequence=encounterStart.load();
    entry_wait::ObserveScene(scene==Scene::Encounter,sequence,now);
    const auto hub=scene==Scene::Hub?native::LoadedHub():Hub::Unknown;
    std::lock_guard lock(shared.mutex);
    ++shared.frames;
    auto reported=scene;
    if(shared.flow.ActorAllowed() && scene==Scene::Menu) {
        if(!shared.transitionSince)shared.transitionSince=now;
        if(now-shared.transitionSince<90000)reported=Scene::Loading;
    } else shared.transitionSince=0;
    if(scene!=Scene::Encounter && scene!=Scene::Hub){
        shared.local.place={};shared.local.bodyReady=false;shared.local.held={};shared.local.heldAt=0;
        shared.local.inventory={};shared.local.inventoryAt=0;
        shared.local.flashlight={};shared.local.flashlightAt=0;
    }
    shared.PublishFrameScene(reported,hub,sequence,now);
    run_end::SceneChanged(scene,run_end::ResultsTicket(shared.flow),sequence,encounter_outcome::journal.Active(),reported);
    // After a quiet peer return there is no actor and no loading mask.
    return scene==Scene::Menu&&(shared.actorAllowed||shared.flow.PeerFinished());
}
inline void Frame(std::uint64_t now,void* vm) {
    ++scripts;
    const auto scene=native::CurrentScene();
    const auto place=CurrentPlace(scene);
    equipment::physical_trace::Sample(place,now);
    const auto owner=native::Seat(0);
    const auto local=native::Resolve(owner);
    std::uint64_t look{};std::uint32_t character{};
    if(local)native::Read(local+0x180,look);
    const bool characterRead=native::Read(native::game+0x4162d0c,character)&&character<equipment::StartingWeapons.size();
    Body body{};const bool hasBody=place.node&&place.sub&&BodyOf(owner,body);
    const auto sample=shared.actorAllowed&&characterRead&&hasBody&&!departing&&look?
        equipment::Capture(owner,look,character,place,now):equipment::Sample{};
    const auto benchScene=bench::ObserveScene(scene,place,hasBody&&!departing);
    hideout_positions::journal.Observe(benchScene.Hub()&&owner==native::Seat(0)&&local==native::Resolve(owner),
        place.sub==AquariumTask,now,body.v,[]{
            using namespace std::chrono;
            return static_cast<std::uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
        },[&]{
            partner_flashlight::Aim aim{};
            partner_flashlight::CameraDirection(vm,aim);
            return aim;
        });
    PresenceScope captured{};std::uint64_t benchSession{};
    if(bench::owner.Busy()&&benchScene.Hub()){
        std::lock_guard lock(shared.mutex);
        captured=shared.local.Context();benchSession=shared.local.benchSession;
        captured.incarnation=player_shots::channel.AdvertisedIncarnation(now);
    }
    bench::extra::SampleBackpack(benchScene,owner,now,vm);
    auto benchSample=bench::Capture(benchScene,body,now);
    if(benchSample.at)benchSample.lamp=bench::extra::SampleLamp(benchScene,now,vm);
    bool benchConnected{};
    const auto light=partner_flashlight::Capture(shared.actorAllowed&&hasBody&&!departing?owner:Handle{},place,now,vm);
    Presence other;std::uint64_t ticket{},received{},disconnectedGuest{};bool paired{},boards{},authenticated{},joinedGuest{};
    std::uint64_t resultTicket{};
    Scene published{};
    bool hereBoard{},peerBoard{},boardEqual{},rulesEqual{};
    {
        std::lock_guard lock(shared.mutex);
        auto& here=shared.local;
        if((!hasBody||!characterRead)&&shared.selectionValid)here.character=shared.selectedCharacter;
        else if(characterRead)here.character=character;
        here.look=PublishedLook(look,shared.selectedLook,here.look,shared.flow.ActorAllowed());
        here.spawned=shared.actorPresent;here.place=place;here.body=body;here.bodyReady=hasBody&&!departing;
        here.held=sample.held;here.heldAt=sample.at;
        here.carry=sample.carry;here.carryAt=sample.carryAt;
        here.inventory=sample.inventory;here.inventoryAt=sample.inventoryAt;
        if(benchSample.at)here.fxIncarnation=player_shots::channel.AdvertisedIncarnation(now);
        here.CaptureBench(benchSample.at&&benchSession==here.benchSession&&captured==here.Context()?
            benchSample:bench::Sample{});
        here.flashlight=light.state;here.flashlightAt=light.at;
        other=shared.other;received=shared.otherAt;ticket=shared.flow.Attempt();
        resultTicket=run_end::ResultsTicket(shared.flow);
        published=here.scene;
        hereBoard=here.boardKnown;peerBoard=other.boardKnown;boardEqual=here.board==other.board;
        rulesEqual=here.rules&&here.rules==other.rules;
        joinedGuest=shared.flow.Client()&&shared.flow.State()==Stage::Joined;
        paired=shared.actorAllowed;boards=hereBoard&&peerBoard&&boardEqual&&rulesEqual;
        benchConnected=shared.flow.Paired();
        authenticated=shared.flow.Paired()&&shared.peerFresh&&shared.sessionPresent&&!shared.resetPending&&!shared.leavePending;
        if(failed_board::lifetime.Active())
            disconnectedGuest=failed_board::DisconnectedGuestAttempt(shared.flow,shared.sessionPresent,shared.peerFresh,shared.modalOpen);
    }
    const bool roomReady=scene==Scene::Encounter&&paired&&authenticated&&!departing&&hasBody;
    boss_infected::current.store(boss_infected::Context(place.node,place.sub,place.start,ticket,roomReady,
        SamePlace(scene,place,other.scene,other.place)));
    bench::extra::Tick(benchScene,departing,benchConnected,owner,body,now,vm);
    // The peer can advertise a character before either partner actor exists. Only
    // request packages here. Equipment mutations require the actual owner inventory.
    const bool preloadPeer=authenticated&&received&&now>=received&&now-received<=1000&&other.look;
    const bool actualLoadout=now<other.inventoryUntil&&SamePlace(scene,place,other.scene,other.place);
    equipment::Preload(preloadPeer?ticket:0,other.character,actualLoadout?&other.inventory:nullptr,now);
    bench::Present(paired&&authenticated&&boards&&!departing&&!retiring&&scene==Scene::Hub&&hasBody&&
        place==ownedPlace&&ticket==ownedTicket&&owner==ownerLife&&actualLoadout&&other.bodyReady&&
        received&&now>=received&&now-received<=ReplicaReportMs,ticket,owner,owned,other,now,vm);
    hud::Track((paired||owned.slot)&&local&&(scene==Scene::Hub||scene==Scene::Encounter)?owner:Handle{});
    // The actor update lock serializes these scene and seat transitions.
    static Place previousEncounter{};
    static std::uint64_t previousTicket{};
    static bool inHideout{};
    static Handle returned{};
    const bool firstHub=scene==Scene::Hub&&!inHideout;
    const auto arrivalToken=encounter_outcome::journal.Active();
    const auto sequence=encounterStart.load();
    if(firstHub)run_end::FirstHub(now,resultTicket,sequence,arrivalToken,owned,owner);
    // A script callback may see Menu before this frame's scene publisher.
    // Only the publisher can confirm whether that raw sample is masked.
    run_end::SceneChanged(scene,resultTicket,sequence,arrivalToken,published,
        scene!=Scene::Menu||published==Scene::Loading||published==Scene::Menu);
    // Expiry on this exact frame suspends the producer below. Save the local
    // arrival first, only for the copy carried by that just-ended attempt.
    if(firstHub&&!paired&&resultTicket&&resultTicket==ownedTicket&&arrivalToken&&
       CarriedIntoHub(true,owned.slot!=0,ownedPlace.start)&&!retiring)
        encounter_outcome::Observe(encounter_outcome::Event::Hideout,sequence,place.node,place.sub);
    if(!paired||(previousTicket&&ticket!=previousTicket)){
        encounter_outcome::journal.Suspend();previousEncounter={};previousTicket=0;returned={};inHideout=false;
    }
    if(paired&&scene==Scene::Encounter&&place.start&&place.sub&&(previousEncounter!=place||previousTicket!=ticket)){
        previousEncounter=place;previousTicket=ticket;
        encounter_outcome::journal.Begin(ticket,place.start,place.sub,encounter_outcome::Snapshot(place.start),joinedGuest);
    }
    if(scene!=Scene::Hub){inHideout=false;returned={};}
    else if(paired&&encounter_outcome::journal.Active()){
        if(!inHideout){
            encounter_outcome::Observe(encounter_outcome::Event::Hideout,encounterStart.load(),place.node,place.sub);
            inHideout=true;
        }
        const auto seat=native::Seat(1);
        if(!failed_board::lifetime.Active()&&seat.slot&&seat!=returned&&seat==owned&&!retiring){
            const auto token=encounter_outcome::journal.Active();
            const auto arrival=encounter_outcome::Snapshot(encounterStart.load());
            if(arrival.partner.id&&arrival.partner.dead>=0&&arrival.partner.handle==seat.slot&&arrival.partner.generation==seat.generation){
                encounter_outcome::journal.Note(token,encounter_outcome::Event::Returned,arrival);returned=seat;
            }
        }
    }
    if(owned.slot&&(!native::Resolve(owned)||native::Seat(1)!=owned)){
        if(!retiring)++engineReleases;
        ForgetOwned();
    }
    ReconcileMode(vm,scene,place,owner,ticket,paired);
    if(firstHub&&run_end::observing.load()&&(!owned.slot||!ownedPlace.start||retiring))
        run_end::Refuse(run_end::observing.load(),retiring?"already retiring":"no owned encounter partner");
    if(run_end::observing.load()){
        run_end::guard.CheckSeats(owner,native::Seat(1));
        failed_board::ObserveRunEnd(vm,now);
    }
    if(failed_board::Hold(vm,scene,encounter_outcome::journal.Active(),now,disconnectedGuest)){
        partner_flashlight::Reset();
        animation::Bind({});return;
    }
    const bool peerLook=other.look!=0,fresh=PresentationFresh(received,now);
    const bool samePlace=SamePlace(scene,place,other.scene,other.place),paused=native::Paused();
    const bool present=local&&hasBody&&boards&&peerLook&&fresh&&other.bodyReady&&samePlace&&!paused;
    const bool returning=ReturningFromEncounter(scene==Scene::Encounter,place.start,encounter_outcome::journal.ClosingStart())||
                         CarriedIntoHub(scene==Scene::Hub,owned.slot!=0,ownedPlace.start);
    if(paired&&!owned.slot&&!departing&&!returning) {
        partner_wait::Inputs in{};
        in.local=local!=0;in.place=place.node&&place.sub;in.body=hasBody;in.hereBoard=hereBoard;in.peerBoard=peerBoard;
        in.boardEqual=boardEqual;in.rulesEqual=rulesEqual;in.peerLook=peerLook;in.fresh=fresh;in.peerBody=other.bodyReady;
        in.sceneEqual=scene==other.scene;in.nodeEqual=place.node==other.place.node;in.subEqual=place.sub==other.place.sub;
        in.startEqual=place.start==other.place.start;in.samePlace=samePlace;in.paused=paused;
        partner_wait::counters.Record(partner_wait::Missing(in),static_cast<unsigned>(scene),static_cast<unsigned>(other.scene));
    }
    if(!authenticated||!paired||!present||departing||retiring)partner_packages::monitor.Detach();
    switch(PlanPartner(owned.slot!=0,paired,ownedTicket==ticket,departing||returning,retiring,present,outfit.requested==other.look&&triedCharacter==other.character)){
        case PartnerAction::Hold:partner_flashlight::Reset();animation::Bind({});return;
        case PartnerAction::Release:{
            if(returning&&!retiring)++returnReleases;
            const auto result=firstHub?run_end::Release(returning,retiring,resultTicket,sequence,
                {arrivalToken,ownedTicket,ownedPlace.start},owned,owner,encounter_outcome::journal):encounter_outcome::ReturnKey{};
            RemoveOwned(result);
            if(result.token)failed_board::ObserveRunEnd(vm,now);
            return;
        }
        case PartnerAction::Present:break;
    }
    if(owned.slot) {
        if(ownedPlace!=place||ownerLife!=owner){
            // Reuse only the same actor we spawned, on its original seat, after both scenes agree.
            const auto actor=native::Resolve(owned);std::uint64_t actualLook{};std::uint32_t seat{};
            if(!actor||!native::Read(actor+0x5528,seat)||!native::Read(actor+0x180,actualLook)||
               !IsRetainedPartner(owner,owned,native::Seat(0),native::Seat(1),seat,ownedLook,actualLook)){
                partner_flashlight::Reset();
                animation::Bind({});return;
            }
            ownedPlace=place;ownerLife=owner;cameraPartner=actor;++travelRebinds;
            RetainPair(vm,owner,owned,place,ticket);
            if(assets){assets->partnerBanks.BeginAttempt();assets->detail.faceReadyAtSpawn=false;}
        }
        const auto actor=native::Resolve(owned);
        if(owned!=owner&&native::Seat(0)==owner&&native::Seat(1)==owned&&actor){
            if(authenticated&&paired&&present&&assets&&!departing&&!retiring){
                if(animation::ReplicaReady(actor,ownedLook)){
                    auto& packages=partner_packages::monitor;
                    packages.Bind(ticket,actor,owned.generation);
                    packages.Poll(packages.Token(actor,owned.generation),now,*assets,partner_packages::enabled.load());
                }else partner_packages::monitor.Detach();
                assets->RetainInventoryBanks(now);
                partner_backpack::ServiceDrawnBag(owner,owned,now,vm,*assets);
                partner_backpack::ServiceBag(owner,owned,now,assets.get(),[](void* data,std::uint64_t art){
                    return static_cast<appearance::NativeAssets*>(data)->PollBackpack(art);
                });
            }
            if(assets)nr_infected_clips::banks.Poll(paired&&present&&scene==Scene::Encounter&&!other.client&&
                !departing&&!native_join::practiceProfile.load(),now,*assets);
            if(assets&&assets->PollPartnerBanks(ownedLook,now,actor,[&]{
                return native::Seat(0)==owner&&native::Seat(1)==owned&&native::Resolve(owned)==actor&&animation::ReplicaReady(actor,ownedLook);
            })){
                assets->detail.partnerBanks=assets->partnerBanks.Status();
                std::lock_guard lock(shared.mutex);shared.RecordPartnerAssets(scene,ticket,owned.generation,assets->detail);
            }
            animation::Bind({owner,owned,place,ticket,other.look,received,other.body,ownedLook});
            equipment::Present(other.held,vm,now);
            partner_flashlight::Present(authenticated?owned:Handle{},ticket,other,now);
        }else{partner_flashlight::Reset();animation::Bind({});}
        return;
    }
    if(triedLife!=owner||triedPlace!=place||triedTicket!=ticket||triedLook!=other.look||triedCharacter!=other.character) {
        triedLife=owner;triedPlace=place;triedTicket=ticket;triedLook=other.look;attempted=false;firstTry=now;
        if(!assets)assets=std::make_unique<appearance::NativeAssets>(native::game);
        triedCharacter=other.character;outfit.Begin(other.look,other.character);retryAssetsAt=0;
        assets->Select(outfit.display,outfit.fallback);
        loader=std::make_unique<nr::AppearanceAssetLoader<appearance::NativeAssets>>(*assets);
        shared.assetFault=false;shared.assetsReady=0;
    }
    if(attempted||now<retryAssetsAt)return;
    if(retryAssetsAt){
        assets->Select(outfit.display,outfit.fallback);
        loader=std::make_unique<nr::AppearanceAssetLoader<appearance::NativeAssets>>(*assets);
        firstTry=now;retryAssetsAt=0;
    }
    if(!SeatAvailable()){shared.spawnCheck="second_player_slot_occupied";return;}
    assets->PollPartnerBanks(outfit.display,now,0,[&]{return native::Seat(0)==owner&&native::Resolve(owner)==local;});
    assets->RetainInventoryBanks(now);
    const bool ready=loader->Step(outfit.display,local,now,&assets->outfitPlan.seed);
    assets->detail.requestedLook=outfit.requested;assets->detail.fallbackReason=outfit.reason;
    assets->detail.partnerBanks=assets->partnerBanks.Status();
    ++shared.assetSteps;shared.assetLoaded=loader->loaded;shared.assetTotal=loader->total;
    shared.assetState=nr::AssetLoadResultName(loader->result);
    {std::lock_guard lock(shared.mutex);shared.assetDetail=assets->detail;shared.outfitAttempt=ticket;}
    if(!ready) {
        shared.spawnCheck="loading_partner_character";
        if(loader->result==nr::AssetLoadResult::Fault||loader->result==nr::AssetLoadResult::Capacity||
           loader->result==nr::AssetLoadResult::Unsupported||now-firstTry>=35000){
            const char* why=loader->result==nr::AssetLoadResult::Fault&&std::string_view(assets->detail.check)!="not_checked"?
                assets->detail.check:nr::AssetLoadResultName(loader->result);
            if(outfit.Substitute(why)){
                assets->detail.look=outfit.display;assets->detail.fallbackReason=why;
                {std::lock_guard lock(shared.mutex);shared.assetDetail=assets->detail;shared.outfitAttempt=ticket;}
                retryAssetsAt=now+1;
            }else{
                // A temporarily unavailable default can recover in this same authenticated session.
                retryAssetsAt=now+5000;shared.spawnCheck="retrying_verified_partner_outfit";
            }
        }
        return;
    }
    if(assets->partnerBanks.WaitingForFace(outfit.display,now)){shared.spawnCheck="loading_partner_face";return;}
    attempted=true;shared.assetsReady=outfit.display;++shared.spawnAttempts;
    if(Create(owner,place,ticket,outfit.display,other.body)) {
        const auto& banks=assets->detail.partnerBanks;
        assets->detail.faceReadyAtSpawn=banks.faceTotal&&banks.faceReady==banks.faceTotal;
        {std::lock_guard lock(shared.mutex);shared.RecordPartnerAssets(scene,ticket,owned.generation,assets->detail);}
        animation::Bind({owner,owned,place,ticket,other.look,received,other.body,ownedLook});shared.spawnCheck="partner_created";return;
    }
    ++refused;shared.spawnCheck="retail_partner_spawn_refused";shared.assetsReady=0;
    attempted=false;
    const bool changed=outfit.Substitute("retail_partner_spawn_refused");
    retryAssetsAt=now+(changed?1:5000);
}
}
