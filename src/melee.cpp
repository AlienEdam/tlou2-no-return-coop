#include <winsock2.h>
#include <windows.h>
#include <cstdint>
#define NR_NATIVE_COMBAT_R1
#define NR_NATIVE_COMBAT_R2
#include "script_context.hpp"
#include "melee_arguments.hpp"
#include "infected_melee_frame.hpp"
#include "guest_dodge.hpp"
#include "grab.hpp"
#include "melee_start.hpp"
#include "runner_swing_names.hpp"
#include "stalker_swings.hpp"
// Apply the standalone exception contract while compiling the archived adapter.
// The original archive is also built by its own independent regression suites.
#pragma push_macro("EXCEPTION_EXECUTE_HANDLER")
#undef EXCEPTION_EXECUTE_HANDLER
#define EXCEPTION_EXECUTE_HANDLER ::standalone::r15_context::NativeException(GetExceptionCode())
#define nr_enemy r97_melee_enemy
#include "lib/method6/enemy/native.hpp"
#include "lib/method6/enemy/interaction_probe.hpp"
#include "lib/method6/enemy/hub_mirror.hpp"
#include "lib/method6/enemy/sync_moves.hpp"
#undef nr_enemy
#pragma pop_macro("EXCEPTION_EXECUTE_HANDLER")
#include "lib/method6/enemy/rescue_pins.hpp"
#include "melee_getter.hpp"
namespace standalone::r28_grab {
Phase Classify(Id name){
    namespace ia=r97_melee_enemy::interaction;
    if(!name)return Phase::None;
    if(ia::GrabConnect(name))return Phase::Connected;
    if(ia::GrabSuccess(name))return Phase::Escape;
    if(std::binary_search(nr_rescue::GrabFinishers.begin(),nr_rescue::GrabFinishers.end(),name))return Phase::Terminal;
    if(!ia::GrabMove(name))return Phase::None;
    switch(name){
        case 0x1a0dc09c5c69c980ULL: // crawler
        case 0x67c90880aef3cf14ULL: // shambler
        case 0x714700d5cfcec424ULL: // contextual
        case 0x8f5f473974727195ULL: // standing
            return Phase::Lunge;
        default:return Phase::Tell;
    }
}
namespace {
using Getter=std::uintptr_t(__fastcall*)(std::uintptr_t);
std::uintptr_t Get(std::uintptr_t function,std::uintptr_t object){
    if(!function||!object)return 0;
    __try{return reinterpret_cast<Getter>(function)(object);}
    __except(NR_FREEZE_FILTER(167, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
        ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return 0;}
}
bool ParticipantReaders(std::uintptr_t game){
    namespace mem=native_join::native;
    using namespace native_join::pin;
    static std::atomic<std::uintptr_t> verified{};
    if(!game||mem::game!=game)return false;
    if(verified.load(std::memory_order_acquire)==game)return true;
    // The same 32-byte retail fingerprints used by Method6's local grab/death resolver.
    if(!mem::Match({Module::Game,0xede220,32,0x1402016aa08fce93ULL})||
       !mem::Match({Module::Game,0xedc870,32,0xff6be412df7815ebULL})||
       !mem::Match({Module::Game,0xedce80,32,0xff6be412df7815ebULL}))return false;
    verified.store(game,std::memory_order_release);return true;
}
}
Phase NativePhase(std::uintptr_t game,std::uintptr_t enemyActor,std::uint32_t enemyGeneration,
                  std::uintptr_t playerActor,std::uint32_t playerGeneration,unsigned seat){
    namespace mem=native_join::native;
    if(seat>1||!enemyGeneration||!playerGeneration||!playerActor||!enemyActor||playerActor==enemyActor||
       !ParticipantReaders(game))return Phase::None;
    const auto player=guest_combat::Identify(playerActor),enemy=guest_combat::Identify(enemyActor);
    const auto bound=[&]{
        return player.id&&enemy.id&&player.id!=enemy.id&&player.handle.generation==playerGeneration&&
            enemy.handle.generation==enemyGeneration&&mem::Seat(seat)==player.handle&&
            mem::Player(seat^1u)!=enemyActor&&player.Matches(playerActor)&&enemy.Matches(enemyActor);
    };
    const auto object=[&](unsigned slot){
        std::uintptr_t table{},getter{};
        return mem::Read(playerActor,table)&&table&&mem::Read(table+slot,getter)?Get(getter,playerActor):0;
    };
    const auto action=[&]{
        Action result{};result.address=Get(game+0xede220,object(0xe90));
        return result.address&&mem::Read(result.address,result.name)?result:Action{};
    };
    const auto sides=[&]{
        const auto participants=object(0xe98);
        return Bodies{Get(game+0xedc870,participants),Get(game+0xedce80,participants)};
    };
    return ResolveNative(enemyActor,playerActor,bound,action,sides);
}
bool EnemyHoldsPlayer(std::uintptr_t game,std::uintptr_t enemyActor,std::uint32_t enemyGeneration,
                         std::uintptr_t playerActor,std::uint32_t playerGeneration,unsigned seat){
    namespace mem=native_join::native;
    if(seat>1||!enemyGeneration||!playerGeneration||!playerActor||!enemyActor||playerActor==enemyActor||
       !ParticipantReaders(game))return false;
    const auto player=guest_combat::Identify(playerActor),enemy=guest_combat::Identify(enemyActor);
    const auto bound=[&]{
        return player.id&&enemy.id&&player.id!=enemy.id&&player.handle.generation==playerGeneration&&
            enemy.handle.generation==enemyGeneration&&mem::Seat(seat)==player.handle&&
            mem::Player(seat^1u)!=enemyActor&&player.Matches(playerActor)&&enemy.Matches(enemyActor);
    };
    // Only the retail player-class getters run (r217): anything else reads as no hold.
    const auto object=[&](std::uintptr_t slot,std::uintptr_t expected){
        std::uintptr_t table{},getter{};
        return mem::Read(playerActor,table)&&table&&mem::Read(table+slot,getter)&&getter==game+expected?Get(getter,playerActor):0;
    };
    const auto action=[&]{
        Action result{};result.address=Get(game+0xede220,object(melee_getter::Slot,melee_getter::PlayerGetter));
        return result.address&&mem::Read(result.address,result.name)?result:Action{};
    };
    if(!bound())return false;
    const auto first=action();
    if(!first.address)return false;
    const auto participants=object(melee_getter::ParticipantsSlot,melee_getter::PlayerParticipants);
    const Bodies sides{Get(game+0xedc870,participants),Get(game+0xedce80,participants)};
    return sides.attacker==enemyActor&&sides.defender==playerActor&&action()==first&&bound();
}
}
namespace standalone::infected_melee_frame {
namespace alignment=r97_melee_enemy::interaction::align;
using Retail=r97_melee_enemy::Adapter;
namespace {
constexpr std::uintptr_t firstLocator=0x50,secondLocator=0xa0;
std::optional<Frame> WorldFrame(std::uintptr_t address){
    alignment::Frame value{};
    std::array<float,8> parent{};
    if(!address||!r97_melee_enemy::Read(address+alignment::FrameParent,parent)||
       !std::all_of(parent.begin(),parent.end(),[](float v){return std::isfinite(v);})||
       !Retail::ReadFrame(address,value))return {};
    Frame frame{value.pos,value.yaw};
    return Valid(frame)?std::optional{frame}:std::nullopt;
}
bool Near(const Frame& a,const Frame& b,float radius,float rise){
    return std::hypot(a.position[0]-b.position[0],a.position[2]-b.position[2])<=radius&&
           std::abs(a.position[1]-b.position[1])<=rise;
}
std::optional<nr_enemy::Pose> WorldPose(std::uintptr_t at){
    std::array<float,8> parent{};
    nr_enemy::Pose pose{};
    if(!at||!r97_melee_enemy::Read(at+alignment::FrameParent,parent)||
       !std::all_of(parent.begin(),parent.end(),[](float v){return std::isfinite(v);})||!alignment::WorldParent(parent)||
       !r97_melee_enemy::Read(at+alignment::FramePos,pose.position)||
       !r97_melee_enemy::Read(at+alignment::FrameRot,pose.rotation)||!nr_enemy::Valid(pose))return {};
    return pose;
}
bool Within(const nr_enemy::Pose& a,const nr_enemy::Pose& b,float radius,float rise){
    return Near({a.position,0},{b.position,0},radius,rise);
}
}
std::optional<nr_enemy::Pose> ReadWorldInput(std::uintptr_t locator){
    return locator?WorldPose(locator):std::nullopt;
}
std::optional<ContactFrames> ReadContactInputs(std::uintptr_t descriptor){
    if(!descriptor)return {};
    const auto first=WorldPose(descriptor+firstLocator),second=WorldPose(descriptor+secondLocator);
    if(!first||!second)return {};
    return ContactFrames{*first,*second};
}
bool ContactActorsInReach(std::uintptr_t player,std::uintptr_t infected){
    if(!player||!infected||player==infected)return false;
    const auto attacker=WorldPose(player+0x100),victim=WorldPose(infected+0x100);
    return attacker&&victim&&Within(*attacker,*victim,alignment::MaxReach,alignment::MaxRise);
}
bool ContactInputsMatchActors(const ContactFrames& frames,std::uintptr_t player,std::uintptr_t infected){
    if(!player||!infected||player==infected)return false;
    const auto attacker=WorldPose(player+0x100),victim=WorldPose(infected+0x100);
    if(!attacker||!victim||!Within(*attacker,*victim,alignment::MaxReach,alignment::MaxRise))return false;
    for(const auto* input:{&frames.primary,&frames.secondary})
        if(!Within(*input,*attacker,alignment::MaxReach,alignment::MaxRise)&&
           !Within(*input,*victim,alignment::MaxReach,alignment::MaxRise))return false;
    return true;
}
std::optional<ContactFrames> ReadContactFrames(std::uintptr_t descriptor,std::uintptr_t player,std::uintptr_t infected){
    if(!player||!infected||player==infected)return {};
    const auto inputs=ReadContactInputs(descriptor);
    return inputs&&ContactInputsMatchActors(*inputs,player,infected)?inputs:std::nullopt;
}
std::optional<ContactFrames> ReadHumanContactFrames(std::uintptr_t descriptor,std::uintptr_t player,std::uintptr_t human,bool attackerOnly){
    const auto frames=ReadContactInputs(descriptor);
    if(!frames||!player||!human||player==human)return {};
    if(ContactInputsMatchActors(*frames,player,human))return frames;
    // A stock parry can select both frames at one bound role before the other
    // closes to strike distance. The caller verifies the accepted allocation.
    const auto a=WorldPose(player+0x100),b=WorldPose(human+0x100);
    if(!a||!b)return {};
    const auto atRole=[&](const nr_enemy::Pose& body){
        return Within(frames->primary,body,alignment::SameFrame,alignment::SameFrame)&&
               Within(frames->secondary,body,alignment::SameFrame,alignment::SameFrame);
    };
    // An attacker-only windup can start before its target closes. Both input origins
    // must still be on the human and inside the observer's ordinary placement bound.
    if(attackerOnly&&atRole(*b)&&ContactFramesEligible(*frames,*a,*b))return frames;
    if(!Within(*a,*b,alignment::ConformFar,alignment::ConformRise))return {};
    return (atRole(*a)||atRole(*b))?frames:std::nullopt;
}
bool ContactFramesEligible(const ContactFrames& frames,const nr_enemy::Pose& attacker,const nr_enemy::Pose& victim){
    for(const auto* input:{&frames.primary,&frames.secondary})
        if(!Within(*input,attacker,alignment::ConformFar+alignment::MaxReach,alignment::ConformRise+alignment::MaxRise)||
           !Within(*input,victim,alignment::ConformFar+alignment::MaxReach,alignment::ConformRise+alignment::MaxRise)||
           (!Within(*input,attacker,alignment::ConformFar,alignment::ConformRise)&&
            !Within(*input,victim,alignment::ConformFar,alignment::ConformRise)))return false;
    return nr_enemy::Valid(frames.primary)&&nr_enemy::Valid(frames.secondary);
}
bool PrepareContactReach(std::uintptr_t partner,std::uintptr_t infected,std::uintptr_t physical,
                         const ContactFrames* owner,std::optional<ContactFrames>& prepared,ReachSample* sample,WorldBodyReader parentedBody,
                         const nr_enemy::Pose* proposedPartner){
    host_frame::Timer cost(host_frame::Part::Reach);
    prepared.reset();
    if(sample){*sample={};sample->carried=owner!=nullptr;}
    if(!partner||!infected||!physical||partner==physical||infected==physical||partner==infected)return false;
    const auto world=[&](std::uintptr_t actor){
        const auto direct=WorldPose(actor+0x100);
        return direct||!parentedBody?direct:parentedBody(actor);
    };
    if(proposedPartner&&!nr_enemy::Valid(*proposedPartner))return false;
    const auto attacker=proposedPartner?std::optional{*proposedPartner}:world(partner),victim=world(infected);
    if(!attacker||!victim)return false;
    if(owner&&ContactFramesEligible(*owner,*attacker,*victim))prepared=*owner;
    if(sample){
        const auto& a=attacker->position;const auto& v=victim->position;
        const auto distanceToVictim=[&](const nr_enemy::Pose& pose){
            const auto& pos=pose.position;
            return std::hypot(pos[0]-v[0],pos[1]-v[1],pos[2]-v[2]);
        };
        sample->partnerDistance=distanceToVictim(*attacker);
        if(const auto localPose=world(physical))sample->physicalDistance=distanceToVictim(*localPose);
        sample->horizontal=std::hypot(a[0]-v[0],a[2]-v[2]);
        sample->rise=std::abs(a[1]-v[1]);
        if(owner){
            const auto distance=[&](const nr_enemy::Pose& pose){
                const auto& p=pose.position;
                return std::hypot(p[0]-v[0],p[1]-v[1],p[2]-v[2]);
            };
            sample->primaryToInfected=distance(owner->primary);
            sample->secondaryToInfected=distance(owner->secondary);
            sample->eligible=prepared.has_value();
        }
    }
    return Within(*attacker,*victim,alignment::MaxReach,alignment::MaxRise);
}
bool PlaceContactFrames(std::span<std::byte> descriptor,const ContactFrames& frames,std::uintptr_t partner,
                        std::uintptr_t infected,std::uintptr_t physical){
    if(descriptor.size()!=0x440||!partner||!infected||!physical||partner==infected||partner==physical||infected==physical||
       !nr_enemy::Valid(frames.primary)||!nr_enemy::Valid(frames.secondary))return false;
    const auto attacker=WorldPose(partner+0x100),victim=WorldPose(infected+0x100);
    const auto addr=reinterpret_cast<std::uintptr_t>(descriptor.data());
    if(!attacker||!victim||!WorldPose(addr+firstLocator)||!WorldPose(addr+secondLocator))return false;
    if(!ContactFramesEligible(frames,*attacker,*victim))return false;
    // The descriptor is the observer's private copy. Keep its actor handles,
    // parent bindings and padding. Only the two measured world poses cross PCs.
    const auto put=[&](std::size_t offset,const nr_enemy::Pose& pose){
        std::memcpy(descriptor.data()+offset+alignment::FramePos,pose.position.data(),sizeof(pose.position));
        std::memcpy(descriptor.data()+offset+alignment::FrameRot,pose.rotation.data(),sizeof(pose.rotation));
    };
    put(firstLocator,frames.primary);put(secondLocator,frames.secondary);
    return true;
}
std::optional<WindupFrames> ReadWindup(std::uintptr_t descriptor,std::uintptr_t player,std::uintptr_t infected){
    if(!descriptor||!player||!infected||player==infected)return {};
    const auto first=WorldFrame(descriptor+firstLocator),second=WorldFrame(descriptor+secondLocator);
    const auto attacker=WorldFrame(player+0x100),victim=WorldFrame(infected+0x100);
    if(!first||!second||!attacker||!victim||!Near(*attacker,*victim,alignment::MaxReach,alignment::MaxRise))return {};
    for(const auto* frame:{&*first,&*second})
        if(!Near(*frame,*attacker,alignment::MaxReach,alignment::MaxRise))return {};
    return WindupFrames{*first,*second};
}
bool SetWindupOnCopy(std::uintptr_t copy,const WindupFrames& frames,std::uintptr_t partner,
                     std::uintptr_t infected,std::uintptr_t physical){
    if(!copy||!physical||!partner||!infected||partner==physical||infected==physical||partner==infected||
       !Valid(frames.first)||!Valid(frames.second))return false;
    // Only the caller's private descriptor is ever passed in. The ordinary script
    // supplies the displayed attacker's own locator in BOTH slots before this copy.
    const auto attacker=WorldFrame(partner+0x100),victim=WorldFrame(infected+0x100);
    if(!attacker||!victim)return false;
    for(const auto offset:{firstLocator,secondLocator}){
        const auto local=WorldFrame(copy+offset);
        if(!local||!alignment::Same({local->position,local->yaw},{attacker->position,attacker->yaw}))return false;
    }
    for(const auto* frame:{&frames.first,&frames.second}){
        if(!Near(*frame,*attacker,alignment::ConformFar,alignment::ConformRise)||
           !Near(*frame,*victim,alignment::ConformFar+alignment::MaxReach,alignment::ConformRise+alignment::MaxRise))return false;
    }
    const auto put=[&](std::uintptr_t offset,const Frame& frame){
        const alignment::Frame selected{frame.position,frame.yaw};
        alignment::Frame actual{};
        return Retail::WriteFrame(copy+offset,selected)&&Retail::ReadFrame(copy+offset,actual)&&alignment::Same(actual,selected);
    };
    return put(firstLocator,frames.first)&&put(secondLocator,frames.second);
}
std::optional<Frame> Measured(std::uintptr_t instance,std::uintptr_t player,std::uintptr_t infected){
    alignment::Frame attacker{},victim{},reference{};
    alignment::Local relative{};
    std::array<float,4> rotation{};
    if(!instance||!player||!infected||player==infected||
       !Retail::ReadFrame(player+0x100,attacker)||!Retail::ReadFrame(infected+0x100,victim)||
       !r97_melee_enemy::Read(instance+alignment::ApRefPos,reference.pos)||
       !r97_melee_enemy::Read(instance+alignment::ApRefRot,rotation)||!alignment::YawOf(rotation,reference.yaw)||
       alignment::Measure(attacker,reference,&victim,relative)!=alignment::Measured::Frame||
       std::abs(reference.pos[1]-victim.pos[1])>alignment::MaxRise)return {};
    const Frame source{reference.pos,reference.yaw};
    return Valid(source)?std::optional{source}:std::nullopt;
}
bool Restore(std::uintptr_t locator,const Original& original){
    __try{
        std::memcpy(reinterpret_cast<void*>(locator+alignment::FramePos),original.position.data(),sizeof(original.position));
        std::memcpy(reinterpret_cast<void*>(locator+alignment::FrameRot),original.rotation.data(),sizeof(original.rotation));
        return true;
    }__except(NR_FREEZE_FILTER(168, r15_context::NativeException(GetExceptionCode()))){return false;}
}
Prepared Prepare(std::uintptr_t locator,std::uintptr_t partner,std::uintptr_t infected,std::uintptr_t physical,
                 const Frame& source,Original& original){
    if(!locator||!partner||!infected||!physical||partner==infected||partner==physical||infected==physical||!Valid(source))
        return Prepared::Unchanged;
    for(const auto body:{partner,infected,physical}){
        const auto live=body+0x100;
        if((live>locator?live-locator:locator-live)<0x50)return Prepared::Unchanged;
    }
    alignment::Frame copy{},attacker{},victim{};
    if(!Retail::ReadFrame(locator,copy)||!Retail::ReadFrame(partner+0x100,attacker)||!alignment::Same(copy,attacker)||
       !Retail::ReadFrame(infected+0x100,victim)||
       alignment::Classify(victim.pos,source.position)==alignment::ConformCase::Far||
       std::hypot(source.position[0]-attacker.pos[0],source.position[2]-attacker.pos[2])>alignment::ConformFar+alignment::MaxReach||
       std::abs(source.position[1]-attacker.pos[1])>alignment::ConformRise+alignment::MaxRise||
       !r97_melee_enemy::Read(locator+alignment::FramePos,original.position)||
       !r97_melee_enemy::Read(locator+alignment::FrameRot,original.rotation))return Prepared::Unchanged;
    const alignment::Frame selected{source.position,source.yaw};
    alignment::Frame check{};
    if(Retail::WriteFrame(locator,selected)&&Retail::ReadFrame(locator,check)&&alignment::Same(selected,check))return Prepared::Applied;
    return Restore(locator,original)?Prepared::Unchanged:Prepared::Retry;
}
void Release(std::uintptr_t locator,const Frame& source,const Original& original){
    alignment::Frame current{};
    // The script may have reused this temporary during a nested operation.
    if(Retail::ReadFrame(locator,current)&&alignment::Same(current,{source.position,source.yaw}))Restore(locator,original);
}
}

namespace standalone::r97_melee {
using Id=std::uint64_t;
using Native=r97_melee_enemy::Adapter;
namespace al=r97_melee_enemy::interaction::align;
Id Alignment(std::uintptr_t attacker,std::uintptr_t defender){
    if(!attacker||!defender)return 0;
    al::Frame self{},target{},ref{};std::uintptr_t table{},fn{},controller{};
    if(!Native::ReadFrame(attacker+0x100,self)||!Native::ReadFrame(defender+0x100,target)||
       !r97_melee_enemy::Read(attacker,table)||!r97_melee_enemy::Read(table+melee_getter::Slot,fn)||!fn||
       !melee_getter::Allow(native_join::native::game,table,fn))return 0;
    using Get=std::uintptr_t(__fastcall*)(std::uintptr_t);
    __try{controller=reinterpret_cast<Get>(fn)(attacker);}__except(NR_FREEZE_FILTER(169, EXCEPTION_EXECUTE_HANDLER)){return 0;}
    std::array<float,4> rotation{};
    if(!controller||!r97_melee_enemy::Read(controller+al::ApRefPos,ref.pos)||!r97_melee_enemy::Read(controller+al::ApRefRot,rotation)||!al::YawOf(rotation,ref.yaw))return 0;
    al::Local local{};return al::Measure(self,ref,&target,local)==al::Measured::Frame?al::Pack(local):0;
}
namespace ia=r97_melee_enemy::interaction;
namespace hub=r97_melee_enemy::hub;
bool NpcStage(Id name){return ia::AttackMove(name)||ia::GrabMove(name);}
bool PairedAction(Id name){return ia::frames::SyncMove(name)||ia::GrabMove(name)||ia::GrabSuccess(name);}
bool Spore(Id name){return ia::SporeStage(name);}
bool OrdinaryNpcAttack(Id name){return ia::AttackMove(name)&&!ia::GrabMove(name)&&!Spore(name);}
bool VictimAttack(Id name){return StandingTell(name)||OrdinaryNpcAttack(name);}
bool NativeWindupFor(Id windup,Id strike){return windup&&strike&&ia::NativeNextPhase(windup)==strike;}
bool CanEnter(bool npc,Id name,Id currentNpc,bool occupiedPlayer,bool incompatiblePair,bool controlled){
    if(!npc||!name||incompatiblePair||occupiedPlayer||r28_grab::VictimOwned(r28_grab::Classify(name)))return false;
    const auto busy=ia::CopyBusyFor(currentNpc,currentNpc!=0,false,name,true);
    return ia::DecideCopyStart(2,true,true,name,ia::CopyBusy(busy),controlled)==ia::CopyStart::Start;
}
bool NpcInReach(Id name,const std::array<float,3>& attacker,const std::array<float,3>& target){
    // Original r97 InReach limits for the local player's actual position.
    const float distance=std::hypot(target[0]-attacker[0],target[2]-attacker[2]);
    return std::isfinite(distance)&&distance<=(hub::LongReachMove(name)?4.0f:2.5f)&&std::fabs(target[1]-attacker[1])<=1.8f;
}
StartResult StartNpcAgainstDefender(std::uintptr_t game,void* context,Id attacker,std::uintptr_t attackerActor,std::uint32_t attackerGeneration,
                  Id defender,std::uintptr_t defenderActor,std::uint32_t defenderGeneration,Id name,Id packed,const std::array<float,3>& localPosition,NpcAuthority authority,bool& relative){
    relative=false;
    const auto path=authority.current&&authority.data?authority.current(authority.data):Playback::Invalid;
    const bool copiedGrab=CanCopyStandingGrab(path,authority.confirmedStandingGrab,name);
    const bool contact=path==Playback::PartnerDefender&&authority.confirmedRunnerContact&&
        runner_swing::Part(name)!=runner_swing::ContactPart::Other;
    if(r28_grab::VictimOwned(r28_grab::Classify(name))&&!copiedGrab)return StartResult::Unavailable;
    const bool ownFrame=StartFromAttackerFrame(name,path);
    if((RunnerTaunt(name)||ClickerFrenzy(name))&&(!ownFrame||packed))return StartResult::Unavailable;
    const bool stalkerTell=path==Playback::PartnerDefender&&authority.confirmedStalkerTell&&stalker_swings::ComboTell(name);
    const bool human=path==Playback::PartnerDefender&&authority.confirmedHumanAttack;
    if(path==Playback::PartnerDefender&&!VictimRootMove(name)&&!contact&&!stalkerTell&&!human)return StartResult::Unavailable;
    const bool supportedStage=human||ownFrame||copiedGrab||contact||stalkerTell||NpcStage(name);
    const auto participants=[&]{
        namespace mem=native_join::native;
        if(!authority.current||!authority.data||(copiedGrab&&authority.current(authority.data)!=Playback::PartnerDefender))return false;
        const auto local=mem::Seat(0),partner=mem::Seat(1);
        if(!NativeActors(authority.current(authority.data),supportedStage,attackerActor,defenderActor,
                         mem::Resolve(local),mem::Resolve(partner))||(path==Playback::PartnerDefender?partner:local).generation!=defenderGeneration)return false;
        r97_melee_enemy::Binding actual{};
        return r97_melee_enemy::RawBinding(attackerActor,actual)&&actual.id==attacker&&actual.generation==attackerGeneration&&
            melee_arguments::Match(game,attacker,attackerActor,attackerGeneration,defender,defenderActor,defenderGeneration)&&
            mem::Seat(0)==local&&mem::Seat(1)==partner&&authority.current(authority.data)==path;
    };
    if(!game||!context||!name||!r15_context::OwnsIdleFrame()||!participants())return StartResult::Unavailable;
    al::Local local{};
    if(packed&&!al::Unpack(packed,local))return StartResult::Unavailable;
    const auto locate=[&](Id id){
        Id frame[2]{};
        return r97_melee_enemy::GuardedNative(reinterpret_cast<r97_melee_enemy::Native>(game+0xd45510),frame,1,&id,context)?frame[0]:0;
    };
    const bool plain=human||ownFrame||contact||Spore(name);
    al::Frame target{};
    bool haveTarget=false;
    const bool ordinary=stalkerTell||OrdinaryNpcAttack(name);
    if(ordinary){
        // The reach test just read the generation-checked physical P2 world position.
        // Reuse it even when the defender's local frame is tilted or parented.
        target.pos=localPosition;haveTarget=true;
    }else if(!plain&&!packed){
        const auto other=locate(defender);
        haveTarget=other&&Native::ReadFrame(other,target);
    }
    const auto align=[&](std::uintptr_t frame){
        al::Frame copy{},live{};
        const bool separate=frame+0x50<=attackerActor||frame>=attackerActor+0x2000;
        if(separate&&Native::ReadFrame(frame,copy)&&Native::ReadFrame(attackerActor+0x100,live)&&al::Same(copy,live)){
            auto aligned=packed?al::FromLocal(copy,local):al::FacingAttacker(copy,target);
            bool useRelative=packed!=0;
            if(ordinary&&haveTarget&&(!useRelative||!guest_dodge::FitsDefender(aligned.pos,target.pos,al::MaxFromDefender))){
                aligned=al::FacingAttacker(copy,target);
                aligned.yaw=guest_dodge::TowardAttacker(copy.pos,target.pos,aligned.yaw);
                useRelative=false;
            }
            if(!Native::WriteFrame(frame,aligned))return false;
            relative=useRelative;
        }
        return true;
    };
    const auto submit=[&](std::uintptr_t frame){
        const std::array<Id,8> args{attacker,defender,name,frame,0,0,0,0};Id out[2]{};
        // Recheck the exact local participants after preparing the engine's input frame.
        if(!participants())return StartResult::Unavailable;
        return InvokeStockIfOwned(authority.current(authority.data),supportedStage,attackerActor,defenderActor,
            native_join::native::Player(0),native_join::native::Player(1),[&]{
                if(authority.searchArgs)*authority.searchArgs=args.data();
                const bool accepted=r97_melee_enemy::GuardedNative(reinterpret_cast<r97_melee_enemy::Native>(game+0xe79ec0),out,args.size(),args.data(),context)&&out[0];
                if(authority.searchArgs)*authority.searchArgs=nullptr;
                return accepted;
            });
    };
    return CommitNpcFrame(locate(attacker),plain||(!packed&&!haveTarget),align,submit);
}
}
