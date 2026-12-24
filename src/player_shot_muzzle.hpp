#pragma once
#include "player_shot_muzzle_groups.hpp"
#include "player_shot_events.hpp"
#include "equipment_state.hpp"
#include "tw_player_locator.hpp"
#include "equipment_observation.hpp"
#include "audio.hpp"
#include "body_read.hpp"
#include "player_fire_twelve_weeks.hpp"

namespace standalone::player_shot_muzzle {
namespace shot=player_shots;
namespace id=r15_audio::identity;
namespace locator=tw_player_locator;
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
using Pose=native_join::Body;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr Ptr Target=0x1189f30,ParticleManager=0x92d9720,StockFile=0x2db0fa0;
inline constexpr Pin Producer{"process-weapon authored muzzle effect",Target,0x327,0x39fd1627a872f721ULL};
inline constexpr Pin Selector{"select muzzle group including equipped suppressor",0x1185bf0,0x1b0,0xaa34faf249192620ULL};
inline constexpr Pin Spawn{"particle manager spawn with BoundFrame",0x1b5eb70,0x2b5,0x3099a64eeaaed111ULL};
inline constexpr Pin FireArt{"lookup firearm art",0x11619f0,0x26,0x921e9a77f0afe46fULL};
inline constexpr Pin SetOptions{"apply authored particle instance parameters",0x1b5d4f0,0x318,0x815c52e63033c2ecULL};
inline constexpr Pin SetActorParameter{"apply stock muzzle particle owner parameter",0x1b5e240,0x10f,0x34ac6357b41e6656ULL};
inline constexpr Pin ActorParameter{"read four-float player muzzle parameter",0x3049b0,0x10,0xb7bd3b6a3e7fab31ULL};
inline constexpr Pin HasParent{"resolve BoundFrame parent",0x133e2e0,0x18,0x3fc3c1effe818ff1ULL};
inline constexpr Pin WorldPose{"read stock muzzle frame in world space",0x133db30,0x112,0xa7fb8a0de78cd044ULL};
inline bool Verify(Ptr base){
    for(const auto& pin:{Producer,Selector,Spawn,FireArt,SetOptions,SetActorParameter,ActorParameter,HasParent,WorldPose,
                         locator::ParentConstructor,locator::FrameConstructor})
        if(!tw_player_inputs::detail::Matches(base,pin))return false;
    return locator::MatchImagePointers(base,[base](Ptr code){
        Ptr target{},parameter{};
        return id::Read(base+0x2da3df0+0xc78,target)&&target==code+Target&&
               id::Read(base+locator::PlayerVtable+0x6a0,parameter)&&parameter==code+ActorParameter.rva;
    });
}
using ProducerFn=void(__fastcall*)(Ptr,Ptr,const Pose*);
inline ProducerFn stock{};
struct alignas(16) Particle {Ptr slot{};unsigned generation{},padding{};};
static_assert(sizeof(Particle)==16);
// Particle handles dereference slot+0 and generation+0. Unlike actors they do not use slot+8.
template<class Read> inline Id Group(const Particle& handle,Read read){
    Ptr root{},group{},after{};unsigned gen{};Id sid{},definition{};
    if(!handle.slot||!handle.generation||!read(handle.slot,root)||!root||!read(root,gen)||gen!=handle.generation||
       !read(root+0x30,sid)||!Authored(sid)||!read(root+0x48,group)||!group||!read(group+8,definition)||
       sid!=definition||!read(handle.slot,after)||after!=root||!read(root,gen)||gen!=handle.generation)return 0;
    return sid;
}
struct Read {template<class T> bool operator()(Ptr at,T& value)const{return id::Read(at,value);}};
inline Id Created(Ptr gun,unsigned before){
    unsigned current{};Particle handle{};
    return before<4&&id::Read(gun+0xc50,current)&&current==((before+1u)&3u)&&
           id::Read(gun+0xbd8+16u*before,handle)?Group(handle,Read{}):0;
}
inline Id Selection(Ptr base,Ptr gun){
    using Select=Id*(__fastcall*)(Ptr,Id*);
    Id value{};__try{return reinterpret_cast<Select>(base+Selector.rva)(gun,&value)==&value&&Authored(value)?value:0;}
    __except(NR_FREEZE_FILTER(125, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
// A pose composed with an attached parent can read back any w. It is not position.
inline bool Usable(Pose& value,bool* fixed=nullptr){
    if(fixed)*fixed=*fixed||body_read::LaneNeedsFix(value);
    body_read::FixLane(value);return native_join::ValidBody(value);
}
inline bool FramePose(Ptr base,Ptr gun,Pose& value,bool* fixed=nullptr){
    using ReadWorld=Pose*(__fastcall*)(const void*,Pose*);
    __try{if(reinterpret_cast<ReadWorld>(base+WorldPose.rva)(reinterpret_cast<void*>(gun+0xc60),&value)!=&value)return false;}
    __except(NR_FREEZE_FILTER(126, EXCEPTION_EXECUTE_HANDLER)){return false;}
    return Usable(value,fixed);
}
// Why the shooter's own flash was not sent. Stock always draws it locally.
enum class Refusal:unsigned {Input,Held,Ring,Group,Moved,Pose,Event,Send,Count};
inline constexpr std::array<const char*,static_cast<std::size_t>(Refusal::Count)> RefusalNames{
    "input","held","ring","group","moved","pose","event","send"};
struct Tally {
    std::array<std::atomic<Id>,static_cast<std::size_t>(Refusal::Count)> refused{};
    std::atomic<Id> lane{},lastWeapon{};
    void Refuse(Refusal why,Id weapon){++refused[static_cast<std::size_t>(why)];lastWeapon=weapon;}
    std::string Json()const{
        std::string out="{\"laneFixed\":"+std::to_string(lane.load())+",\"lastWeapon\":\""+std::to_string(lastWeapon.load())+"\"";
        for(std::size_t i=0;i<refused.size();++i)out+=",\""+std::string(RefusalNames[i])+"\":"+std::to_string(refused[i].load());
        return out+"}";
    }
};
inline Tally tally;
inline shot::Event Event(Id sid,Id weapon,const Pose& world){
    shot::Event e;e.kind=shot::Kind::Muzzle;e.cue=sid;e.joint=weapon;
    std::copy_n(world.v.begin(),3,e.start.begin());std::copy_n(world.v.begin()+4,4,e.rotation.begin());return e;
}
inline bool Qualified(const shot::Event& e){
    return e.kind==shot::Kind::Muzzle&&Authored(e.cue)&&e.joint&&e.direction==shot::Vec{}&&
           e.rotation!=std::array<float,4>{}&&shot::Valid(e);
}
inline equipment::Observation Held(id::Body body,Ptr actor){
    if(!body||!actor||id::Resolve(body)!=actor)return {};
    return equipment::Selected({body.entry,body.generation},actor);
}
inline bool SameGun(const equipment::Observation& item,Ptr gun,Id weapon){
    return gun&&weapon&&item.valid&&!item.switching&&item.object==gun&&item.id==weapon;
}
inline bool Current(const shot::Context& expected,const shot::BodyPair& bodies,Id now){
    const auto latest=shot::channel.Current(now);
    return latest.Fresh(now)&&expected.Same(latest)&&expected.binding==latest.binding&&shot::channel.Bodies(now)==bodies;
}
struct Seen {
    struct Row {shot::Context ctx{};id::Body who{};shot::Event event{};Id at{};bool network{};};
    std::array<Row,64> rows{};unsigned next{};
    bool Take(const shot::Context& ctx,id::Body who,const shot::Event& e,bool network,Id now){
        Row* oldest{};
        for(auto& r:rows){
            if(!r.at||LocalObservationAge(now,r.at)>180||r.network!=network||r.who!=who||!r.ctx.Same(ctx)||r.ctx.binding!=ctx.binding||
               r.event.cue!=e.cue||r.event.joint!=e.joint)continue;
            float drift{};for(unsigned i=0;i<3;++i){const auto d=r.event.start[i]-e.start[i];drift+=d*d;}
            float dot{},left{},right{};
            for(unsigned i=0;i<4;++i){
                dot+=r.event.rotation[i]*e.rotation[i];
                left+=r.event.rotation[i]*r.event.rotation[i];right+=e.rotation[i]*e.rotation[i];
            }
            // The quaternion and its negation describe the same rotation. A
            // native muzzle pointing more than 12 degrees away cannot cover this event.
            if(drift<=.64f&&dot*dot>=.9890738f*left*right&&(!oldest||r.at<oldest->at))oldest=&r;
        }
        if(!oldest)return false;
        *oldest={};return true;
    }
    void Add(const shot::Context& ctx,id::Body who,const shot::Event& e,bool network,Id now){
        rows[next++%rows.size()]={ctx,who,e,now,network};
    }
};
inline Seen covered;
inline std::recursive_mutex peerVisual;

// A direct stock virtual receives the weapon, its owner and the muzzle WORLD pose.
// It constructs gun+0xc60 and stores the spawned particle into gun+0xbd8[old index].
inline void __fastcall Hook(Ptr gun,Ptr actor,const Pose* world){
    const auto incoming=GetLastError();
    if(!shot::channel.Enabled()){SetLastError(incoming);stock(gun,actor,world);return;}
    const auto now=GetTickCount64();const auto ctx=shot::channel.Current(now);const auto bodies=shot::channel.Bodies(now);
    const auto local=id::Resolve(bodies.local),remote=id::Resolve(bodies.remote);
    const bool own=actor&&actor==local;
    if(!ctx.Fresh(now)||!local||!remote||local==remote||(!own&&actor!=remote)){
        SetLastError(incoming);stock(gun,actor,world);return;
    }
    const auto who=own?bodies.local:bodies.remote;
    const auto item=Held(who,actor);const auto base=mem::game;
    unsigned before{};alignas(16) Pose input{};
    const bool held=base&&SameGun(item,gun,item.id);
    const bool ring=held&&id::Read(gun+0xc50,before)&&before<=3;
    const bool read=ring&&id::Read(reinterpret_cast<Ptr>(world),input);
    bool lane=read&&body_read::LaneNeedsFix(input);
    if(!read||!Usable(input)){
        if(own)tally.Refuse(!held?Refusal::Held:!ring?Refusal::Ring:Refusal::Input,item.id);
        SetLastError(incoming);stock(gun,actor,world);return;
    }
    std::unique_lock guard(peerVisual,std::defer_lock);
    if(!own){
        guard.lock();
        if(player_fire_twelve_weeks::AuthoredMuzzle(gun,actor,input))world=&input;
        const auto predicted=Event(Selection(base,gun),item.id,input);
        if(Qualified(predicted)&&Current(ctx,bodies,now)&&covered.Take(ctx,who,predicted,true,now)){
            player_fire_twelve_weeks::ObservedMuzzle(gun,actor);
            SetLastError(incoming);return;
        }
    }
    SetLastError(incoming);stock(gun,actor,world);const auto lastError=GetLastError();
    const auto group=Created(gun,before);alignas(16) Pose output{};
    const bool same=group&&Current(ctx,bodies,GetTickCount64())&&SameGun(Held(who,actor),gun,item.id);
    const bool posed=same&&FramePose(base,gun,output,&lane);
    const auto event=posed?Event(group,item.id,output):shot::Event{};
    const bool qualified=posed&&Qualified(event);
    if(own&&!qualified)tally.Refuse(!group?Refusal::Group:!same?Refusal::Moved:!posed?Refusal::Pose:Refusal::Event,item.id);
    if(posed){
        if(qualified){
            if(own){
                if(lane)++tally.lane;
                player_fire_twelve_weeks::OwnerWorld(gun,actor,output);
                r15_audio::PlayerMuzzle(ctx,local,event.start,now);
                if(!shot::channel.Publish(ctx,event,now))tally.Refuse(Refusal::Send,item.id);
            }else{
                covered.Add(ctx,who,event,false,now);
                player_fire_twelve_weeks::ObservedMuzzle(gun,actor);
            }
        }
    }
    SetLastError(lastError);
}

// These defaults are the exact stack fields at the muzzle-specific manager call.
struct alignas(16) Defaults {
    std::array<unsigned,24> words{};
    Defaults(){words[0x2c/4]=words[0x3c/4]=1;words[0x4c/4]=words[0x50/4]=UINT32_MAX;}
};
inline bool Draw(Ptr base,Ptr gun,Ptr peer,Id cue,const Pose& pose){
    using Create=Particle*(__fastcall*)(Ptr,Particle*,const locator::detail::BoundFrame*,Id,const Particle*,const Defaults*,const char*,unsigned);
    using Art=Ptr(__fastcall*)(Ptr);
    using Apply=void(__fastcall*)(Ptr,const Particle*,Ptr);
    using ApplyParam=void(__fastcall*)(Ptr,const Particle*,Id,const void*);
    using Attached=bool(__fastcall*)(Ptr);
    const auto makeParent=reinterpret_cast<locator::detail::InitParent>(base+locator::ParentConstructor.rva);
    const auto makeFrame=reinterpret_cast<locator::detail::MakeFrame>(base+locator::FrameConstructor.rva);
    locator::detail::Parent parent{};locator::detail::BoundFrame frame{};
    Particle output{},empty{};Defaults defaults;Ptr params{},firstPerson{},playerParams{};
    alignas(16) std::array<float,4> ownerParameter{};
    __try{
        if(makeParent(&parent,nullptr)!=&parent)return false;
        Ptr inventory{},holder{};
        if(!id::Read(gun+0x4b0,inventory))return false;
        if(inventory)holder=id::Resolve(id::Handle(inventory+0x10));
        if(holder&&holder!=peer)return false;
        const auto hasParent=reinterpret_cast<Attached>(base+HasParent.rva);
        // Same priority as stock: attached player's parent, gun's parent, then world.
        // Only the receiving game's current generation and its own parent frame are referenced.
        Ptr source{};
        if(holder&&hasParent(holder+0x100))source=holder+0x100;
        else if(hasParent(gun+0x100))source=gun+0x100;
        if(source&&!id::Read(source,parent))return false;
        if(holder&&!id::Read(holder+0x280,ownerParameter))return false;
        if(makeFrame(&frame,&pose,&parent)!=&frame)return false;
        const auto art=reinterpret_cast<Art>(base+FireArt.rva)(gun);unsigned char npc{};
        if(!art||!id::Read(art+0x98,params)||!id::Read(art+0x88,firstPerson)||!id::Read(base+0x4104590,npc))return false;
        if(firstPerson&&!npc&&id::Read(art+0xa0,playerParams)&&playerParams)params=playerParams;
        const auto manager=base+ParticleManager;
        if(reinterpret_cast<Create>(base+Spawn.rva)(manager,&output,&frame,cue,&empty,&defaults,
            reinterpret_cast<const char*>(base+StockFile),0xfbe)!=&output||Group(output,Read{})!=cue)return false;
        if(params)reinterpret_cast<Apply>(base+SetOptions.rva)(manager,&output,params);
        reinterpret_cast<ApplyParam>(base+SetActorParameter.rva)(manager,&output,0x91f899196161fc73ULL,ownerParameter.data());
        return true;
    }__except(NR_FREEZE_FILTER(127, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class Dispatch> inline shot::Presentation Submit(const shot::Event& event,const equipment::Observation& item,
                                                         bool distinct,Dispatch draw){
    if(!Qualified(event)||!distinct)return shot::Presentation::Dropped;
    if(!SameGun(item,item.object,event.joint))return shot::Presentation::Pending;
    return draw()?shot::Presentation::Played:shot::Presentation::Dropped;
}
inline shot::Presentation Present(const shot::Event& event,const shot::BodyPair& bodies,Id now){
    if(!Qualified(event)||!bodies||!mem::game)return shot::Presentation::Dropped;
    const auto ctx=shot::channel.Current(now);const auto peer=id::Resolve(bodies.remote),mine=id::Resolve(bodies.local);
    if(!Current(ctx,bodies,now)||!peer||!mine||mine==peer)return shot::Presentation::Dropped;
    std::lock_guard guard(peerVisual);
    if(covered.Take(ctx,bodies.remote,event,false,now))return shot::Presentation::Played;
    const auto held=Held(bodies.remote,peer);
    return Submit(event,held,mine!=peer,[&]{
        alignas(16) const Pose pose{{event.start[0],event.start[1],event.start[2],1.f,
                                     event.rotation[0],event.rotation[1],event.rotation[2],event.rotation[3]}};
        if(!Current(ctx,bodies,GetTickCount64())||id::Resolve(bodies.remote)!=peer||!SameGun(Held(bodies.remote,peer),held.object,event.joint))return false;
        const auto saved=GetLastError();const bool live=Draw(mem::game,held.object,peer,event.cue,pose);SetLastError(saved);
        if(live)covered.Add(ctx,bodies.remote,event,true,now);
        return live;
    });
}
} // namespace standalone::player_shot_muzzle
