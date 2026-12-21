// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "enemy_wound_native_fields.hpp"
#include "lethal_contacts.hpp"
#include "enemy_wound_native_pins.hpp"
#include "enemy_wound_blood_scope.hpp"
#include "enemy_wound_wire.hpp"
#include "player_shot_surface_fields.hpp"
#include "player_shot_events.hpp"
#include "host_hit_writes.hpp"
#include "enemy_wound_actor.hpp"
#include "lib/join-run/body.hpp"
#include "tw_player_locator.hpp"
#include "enemy_animation.hpp"
#include <intrin.h>
#include "third_party/minhook/include/MinHook.h"

namespace standalone::enemy_wound_native {
namespace ident=r15_audio::identity;
using Ptr=std::uintptr_t;
inline void (*selectedLethalJoint)(Ptr,Ptr,Ptr,Id,Id,Id){};
using Decision=enemy_wounds::Decision;
inline constexpr Ptr Select=0x3c1340,Describe=0x3bca40,Apply=0x3be960,ApplyNamed=0x3c1c90;
inline constexpr Ptr FromAttack=0x3eefd5,FromSelection=0x3be82c,FromNamed=0x3c201f,PairLookup=0x13b9520;
using SelectFn=Ptr(__fastcall*)(Ptr,Ptr,Ptr);
using DescribeFn=bool(__fastcall*)(Id,Ptr,Ptr,Ptr,Ptr,std::uint8_t,std::uint8_t);
using ApplyFn=Ptr(__fastcall*)(Ptr,Ptr,Ptr,std::uint8_t,Ptr,std::uint8_t,Ptr);
using NamedFn=void(__fastcall*)(Id,Ptr,std::uint8_t,Ptr,Ptr,std::uint8_t,Ptr,std::uint8_t);
using PairFn=Ptr(__fastcall*)(Id,Id);
using BestFn=Ptr(__fastcall*)(Id,unsigned,Id*);
inline SelectFn selectOriginal{};
inline DescribeFn describeOriginal{};
inline ApplyFn applyOriginal{};
inline NamedFn namedOriginal{};
using RegionFn=Ptr(__fastcall*)(Id,unsigned);
using IndexFn=int(__fastcall*)(Ptr,Id,unsigned);
inline RegionFn regionOriginal{};
inline IndexFn indexOriginal{};
struct Peer {
    Ptr actor{},asset{},attack{};
    const Fields* fields{};
    bool inside{},entered{},matched{},applied{};
    Id finalEpoch{};
};
inline enemy_wound_fiber::Slot<Peer> receiving;
struct NamedCall {
    Id call{},actor{},effect{};
    unsigned applied{},suppressed{};
    int severity{-1};
};
inline enemy_wound_fiber::Slot<NamedCall> namedCall;
inline std::atomic<Id> namedSerial{};
// ApplyNamed, the region selector and the skin index are already typed and
// pinned by the renderer. Observe only their arguments and scalar returns.
// Never defer a read of a temporary program, attack or result buffer.
inline void __fastcall NamedHook(Id effect,Ptr actor,std::uint8_t mode,Ptr a,Ptr b,std::uint8_t secondary,Ptr extra,std::uint8_t option){
    const auto saved=GetLastError();
    const auto* p=limb_record::Current(actor);
    // The peer renderer can request the same named helper outside an attack.
    // It owns a private result, unlike the physical caller's transient out.
    const auto* peer=receiving.Get();
    NamedCall call{(p||(peer&&peer->actor==actor))&&obs::enabled.load()?++namedSerial:0,actor,effect};
    auto* parent=namedCall.Set(call.call?&call:nullptr);
    if(call.call){
        const limb_record::Shot empty{};
        const auto& s=p?p->shot:empty;
        obs::Note(obs::Limb,"named entry","call trace serial shooterHost actor generation slotTag bodyTag effect mode secondary option aTag bTag extraTag weapon joint",
            {call.call,s.trace,s.serial,s.shooterHost,s.life.who.id,s.life.who.generation,obs::Tag(s.life.who.entry),
             obs::Tag(actor),effect,mode,secondary,option,obs::Tag(a),obs::Tag(b),obs::Tag(extra),s.weapon,s.joint});
    }
    bool returned=false;
    __try{
        SetLastError(saved);namedOriginal(effect,actor,mode,a,b,secondary,extra,option);returned=true;
    }__finally{
        const auto error=GetLastError();namedCall.Set(parent);
        const bool suppressed=returned&&call.suppressed==1&&call.applied==1;
        if(call.call)obs::Note(obs::Limb,"named exit","call returned detachKnown delivered applications suppressed severityKnown severity",
            {call.call,returned,suppressed,suppressed?0:-1,call.applied,call.suppressed,call.severity>=0,call.severity});
        SetLastError(error);
    }
}
inline Ptr __fastcall RegionHook(Id joint,unsigned flags){
    const auto result=regionOriginal(joint,flags);
    if(auto* p=namedCall.Get())obs::Note(obs::Limb,"region","call joint flags regionTag",{p->call,joint,flags,obs::Tag(result)});
    return result;
}
inline int __fastcall IndexHook(Ptr collision,Id joint,unsigned flags){
    const auto result=indexOriginal(collision,joint,flags);
    if(auto* p=namedCall.Get())obs::Note(obs::Limb,"binding","call skinTag joint flags index",
        {p->call,obs::Tag(collision),joint,flags,result});
    return result;
}
inline PairFn lookupOriginal{};
inline BestFn bestOriginal{};
inline Ptr image{};
inline std::atomic<Id> candidates{},withoutPeer{},unidentified{},owners{},missingPose{};
inline std::atomic<Id> captured{},reconciled{},unresolved{},mismatches{},nativeFaults{},suppressed{},seenAppearance{},appearanceEpoch{};

struct Prepared {Ptr asset{};Id name{},table{};std::uint8_t flags{};};
struct Owner {
    Ptr actor{},shooter{},hit{};
    Id trace{};
    Fields input{};
    std::array<Prepared,64> names{};
    unsigned count{},appliers{};
    void Remember(Ptr candidate,Id name,Id table=0,std::uint8_t flags=0){
        if(!candidate||!name)return;
        for(unsigned i=0;i<count;++i)if(names[i].asset==candidate&&names[i].name==name&&
            (!table||!names[i].table||names[i].table==table)){if(table)names[i].table=table;else names[i].flags=flags;return;}
        if(count<names.size())names[count++]={candidate,name,table,flags};
    }
    Prepared Selection(Ptr asset,Id descriptorTable,const auto& resolve)const{
        // Some stock registrations omit the descriptor's table. Use the lookup
        // that returned this asset and verify the same name and table locally.
        Prepared choice{};
        for(unsigned i=0;i<count;++i){
            auto item=names[i];
            if(item.asset!=asset)continue;
            if(!item.table)item.table=descriptorTable;
            if(!item.table||resolve(item.name,item.table)!=asset)continue;
            if(choice.asset&&(choice.name!=item.name||choice.table!=item.table))return {};
            choice=item;
        }
        return choice;
    }
};
inline enemy_wound_fiber::Slot<Owner> observing;

template<class T> struct Scope {
    enemy_wound_fiber::Slot<T>& slot;T* prior;
    Scope(enemy_wound_fiber::Slot<T>& dest,T* value):slot(dest),prior(dest.Set(value)){}
    ~Scope(){slot.Set(prior);}
};

inline Ptr TypedAsset(Id name,Id table){
    if(!lookupOriginal||!name||!table)return 0;
    __try{return lookupOriginal(name,table);}
    __except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return 0;}
}
inline Ptr ModelAsset(Id name,Id table,Ptr actor){
    const auto typed=TypedAsset(name,table);
    if(typed||!bestOriginal)return typed;
    unsigned flags{};Id actualTable{};
    if(!ident::Read(actor+0x1a38,flags))return 0;
    __try{
        const auto model=bestOriginal(name,flags,&actualTable);
        return actualTable==table?model:0;
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return 0;}
}
inline Id AssetJoint(Ptr definition){
    unsigned count{};Id region{};
    if(!definition||!ident::Read(definition+8,count)||!ident::Read(definition+0x10,region))return 0;
    if(!count)return 0xe5986422566daccfULL;    // stock primary head target
    return region?region:0x48372f989dc9d75aULL; // stock fallback at 3bebf8
}
inline bool ReadPose(Ptr actor,Pose& pose){
    using Read=native_join::Body*(__fastcall*)(Ptr,native_join::Body*);
    alignas(16) native_join::Body body{};
    if(!image||!actor||!enemy_animation::RootParentReadable(actor,image+0x8f0b080))return false;
    __try{
        if(reinterpret_cast<Read>(image+0x133db30)(actor+0x100,&body)!=&body||!enemy_wound_actor::CanonicalPose(body))return false;
        std::copy_n(body.v.begin(),4,pose.position.begin());std::copy_n(body.v.begin()+4,4,pose.rotation.begin());
        return Usable(pose);
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return false;}
}
inline Ptr Empty(Ptr out){
    // Retail's "no gore" result is 0x48 bytes. It is separate from Attack damage and the AI response.
    if(out)std::memset(reinterpret_cast<void*>(out),0,0x48);
    return out;
}
inline bool MeasuredFirearm(Ptr hit,Id& weapon){
    unsigned type{};return hit&&ident::Read(hit+0x18,type)&&type==0&&ident::Read(hit+0x20,weapon)&&player_shot_surface::Firearm(weapon);
}
inline bool MatchingReplayComponent(Ptr component,Ptr victim){
    Ptr live{};return component&&victim&&ident::Read(victim+0x610,live)&&live==component;
}
inline bool MirroredFirearm(bool negotiated,Ptr component,Ptr victim,ident::Body source,ident::Body remote){
    return negotiated&&source&&source==remote&&MatchingReplayComponent(component,victim);
}
inline bool AttackSelector(Ptr caller){
    return caller==FromAttack||caller==retail::gunshot::NpcWoundReturn;
}
// A firearm selector can be the first witness if the attack wrapper didn't
// open a contact. Borrow the journal's verified shooter and victim in that
// case. Do not acquire the roster lock or guess a remote identity.
struct SelectionWitness {
    limb_record::Capture capture{};
    limb_record::Pending* pending{};
    void Enter(limb_record::Pending* hit){
        pending=hit;
        if(pending)pending->Add({0,0,0,limb_record::Kind::Selector});
    }
};
inline Ptr SelectFrom(Ptr out,Ptr hit,Ptr actor,Ptr caller,SelectionWitness* witness=nullptr){
    lethal_contacts::Selector(hit,actor,false);
    if(auto* physical=guest_combat::PhysicalAttack(hit,actor))++physical->observation.selectors;
    const auto* frame=gunshot_trace::active.Get();
    Id trace=frame&&frame->victim==actor&&frame->event==hit?frame->token:0;
    const auto unowned=[&](const char* reason){
        gunshot_trace::journal.Note(trace,reason,image&&caller>=image&&caller-image<0x3000000?caller-image:0);
        Scope<Owner> mask(observing,nullptr);enemy_wound_surface::OwnerScope blood(0,0,0);
        return selectOriginal(out,hit,actor);
    };
    Id weapon{};
    const bool firearm=actor&&MeasuredFirearm(hit,weapon);
    const auto now=firearm?GetTickCount64():0;
    if(witness)witness->Enter(limb_record::Current(actor,hit));
    if(!firearm)return unowned("injury firearm descriptor rejected");
    const auto source=enemy_wound_actor::ResolveHandle(hit+8);
    const bool physical=source&&source==enemy_wound_actor::ResolveHandle(image+0x41227b0);
    if(trace&&physical)trace=gunshot_trace::Token(ident::Resolve(source),actor,weapon);
    if(physical&&!trace){
        const auto ctx=player_shots::channel.Current(now);
        const auto victim=ident::BodyOf(actor);
        if(ctx.link.Fresh(now)&&victim&&victim!=source&&victim!=enemy_wound_actor::ResolveHandle(image+0x41227c0)){
            Vec p{},d{};
            const auto point=ident::Read(hit+0x110,p)?gunshot_trace::XYZ(std::optional{p}):gunshot_trace::Geometry{};
            const auto ray=ident::Read(hit+0x120,d)?gunshot_trace::XYZ(std::optional{d}):gunshot_trace::Geometry{};
            trace=gunshot_trace::journal.Begin({enemy_wounds::Scope(ctx.link),{},source,victim,weapon,now,point,ray,
                UINT32_MAX,ctx.link.host,gunshot_trace::Source::Selector});
            if(trace&&witness&&!witness->pending&&limb_record::enabled.load()){
                const auto saved=GetLastError();
                const auto contact=limb_record::Contact(enemy_wounds::Scope(ctx.link),hits::Target{},ctx.link.host,
                    ctx.link.host,victim,trace,0,weapon,0,0);
                witness->capture.Bind(contact,actor,hit,0,source,&enemy_animation::Family);
                witness->Enter(&witness->capture.pending);
                SetLastError(saved);
            }
        }
    }
    if(!AttackSelector(caller-image))return unowned("injury selector caller rejected");
    ++candidates;
    const bool injury=hit_visuals::channel.Current(now).generation||enemy_wounds::PeerCapable(enemy_wounds::Feature::Injury,now);
    if(!injury&&!enemy_wounds::PeerCapable(enemy_wounds::Feature::Blood,now)){
        ++withoutPeer;
        if(!physical||!trace)return unowned("injury peer unavailable");
        gunshot_trace::journal.Note(trace,"injury peer unavailable");
    }
    if(guest_combat::issuingComponent&&MirroredFirearm(injury,guest_combat::issuingComponent,actor,source,enemy_wound_actor::ResolveHandle(image+0x41227c0))){
        if(auto* p=limb_record::Current(actor,hit))p->Add({0,0,0,limb_record::Kind::Suppressed});
        ++suppressed;lethal_contacts::Selector(hit,actor,true);return Empty(out);
    }
    if(!physical){++unidentified;return unowned("injury shooter mismatch");}
    const Ptr shooter=ident::Resolve(source);
    if(!shooter||shooter==actor)return unowned("injury victim or shooter retired");
    Owner shot{};shot.actor=actor;shot.shooter=shooter;shot.hit=hit;shot.input.weapon=weapon;
    shot.trace=trace;
    Pose pose{};Vec point{},ray{};
    if((injury||trace)&&ident::Read(hit+0x110,point)&&ident::Read(hit+0x120,ray)&&ReadPose(actor,pose))Localize(shot.input,pose,point,ray);
    ++owners;if(injury&&!shot.input.contact)++missingPose;
    gunshot_trace::journal.Note(shot.trace,injury?(shot.input.contact?"injury selector entered":"injury selector without contact pose"):"injury feature unavailable");
    Scope ownerScope(observing,injury||trace?&shot:nullptr);
    enemy_wound_surface::OwnerScope blood(shooter,actor,weapon,false,trace);
    const auto selected=selectOriginal(out,hit,actor);
    const auto saved=GetLastError();
    if(!shot.appliers)gunshot_trace::journal.Note(trace,"selector returned without a native wound application");
    SetLastError(saved);return selected;
}
inline Ptr __fastcall SelectHook(Ptr out,Ptr hit,Ptr actor){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    if(!limb_record::enabled.load())return SelectFrom(out,hit,actor,caller);
    SelectionWitness witness{};
    __try{
        const auto result=SelectFrom(out,hit,actor,caller,&witness);
        const auto saved=GetLastError();
        // Stock owns the return buffer. Only the return itself was observed.
        if(witness.pending)witness.pending->Add({0,0,0,limb_record::Kind::Returned});
        SetLastError(saved);return result;
    }__finally{
        const auto saved=GetLastError();witness.capture.End();SetLastError(saved);
    }
}
inline bool __fastcall DescribeHook(Id name,Ptr previous,Ptr asset,Ptr region,Ptr targets,std::uint8_t first,std::uint8_t second){
    const bool ok=describeOriginal(name,previous,asset,region,targets,first,second);
    if(auto* p=namedCall.Get())obs::Note(obs::Limb,"description","call name assetTag regionTag previousTag targetsTag first second ok",
        {p->call,name,obs::Tag(asset),obs::Tag(region),obs::Tag(previous),obs::Tag(targets),first,second,ok});
    if(auto* owner=observing.Get();ok&&owner)owner->Remember(asset,name,0,static_cast<std::uint8_t>((first?1:0)|(second?2:0)));
    return ok;
}
inline Ptr __fastcall LookupHook(Id name,Id table){
    const auto r=lookupOriginal(name,table);
    if(auto* p=namedCall.Get())obs::Note(obs::Limb,"asset","call name table assetTag",{p->call,name,table,obs::Tag(r)});
    if(auto* owner=observing.Get();r&&owner)owner->Remember(r,name,table);
    return r;
}
inline Ptr __fastcall BestHook(Id name,unsigned flags,Id* table){
    const auto asset=bestOriginal(name,flags,table);
    const auto err=GetLastError();
    if(auto* p=namedCall.Get())obs::Note(obs::Limb,"model lookup","call name flags assetTag",{p->call,name,flags,obs::Tag(asset)});
    if(auto* owner=observing.Get();owner&&asset){
        Id selectedTable{};
        if(ident::Read(reinterpret_cast<Ptr>(table),selectedTable))owner->Remember(asset,name,selectedTable);
    }
    SetLastError(err);return asset;
}
inline void Differences(const Levels& before,const Levels& after,Fields& f){
    for(unsigned i=0;i<Regions;++i){
        f.before[i]=static_cast<std::uint16_t>(before[i]>>16);
        if(before[i]!=after[i]){
            f.changedRegions|=static_cast<std::uint16_t>(1u<<i);
            f.levels[i]=static_cast<std::uint16_t>(after[i]>>16);
        }
    }
}
inline bool FitsPlan(const Levels& current,const Levels& plan,const Fields& f){
    if(RegionPlan(plan)!=f.plan)return false;
    for(unsigned i=0;i<Regions;++i)
        if(((plan[i]>>16)||(f.changedRegions&(1u<<i)))&&(current[i]>>16)!=f.before[i])return false;
    return true;
}
inline bool MatchesRecordedRegions(const Levels& before,const Levels& after,const Fields& f){
    for(unsigned i=0;i<Regions;++i){
        if(f.changedRegions&(1u<<i)){if((after[i]>>16)!=f.levels[i])return false;}
        else if(before[i]!=after[i])return false;
    }
    return true;
}
inline bool SelectedFields(const Owner& shot,Ptr record,Fields& fields,const auto& resolve,const char** reason=nullptr){
    const auto fail=[&](const char* why){if(reason)*reason=why;return false;};
    Ptr selected{},binding{};Id table{};Levels plan{};std::array<std::uint8_t,2> flags{};
    fields=shot.input;
    if(!ident::Read(record,selected)||!selected||!ident::Read(record+0x18,table)||
        !ident::Read(record+0x10,binding)||!ident::Read(record+0x20,plan)||
        !ident::Read(record+0xe0,fields.distance)||!ident::Read(record+0xe4,flags))return fail("selected wound descriptor unreadable");
    const auto lookup=shot.Selection(selected,table,resolve);
    if(!lookup.asset)return fail("selected wound lacks a unique verified resource and table");
    fields.effect=lookup.name;fields.table=lookup.table;fields.joint=AssetJoint(selected);
    fields.boundJoint=binding!=0;fields.plan=RegionPlan(plan);fields.selectionFlags=static_cast<std::uint8_t>(lookup.flags|((flags[0]!=0)<<2)|((flags[1]!=0)<<3));
    obs::Note(obs::Limb,"selected program","trace effect table joint bound flags plan distanceBits contact xBits yBits zBits dxBits dyBits dzBits",
        {shot.trace,fields.effect,fields.table,fields.joint,fields.boundJoint,fields.selectionFlags,fields.plan,fields.distance,
         fields.contact,fields.point[0],fields.point[1],fields.point[2],fields.ray[0],fields.ray[1],fields.ray[2]});
    return fields.joint!=0||fail("selected wound joint unreadable");
}
inline bool Observed(Fields& fields,const Levels& before,const Levels& after,std::uint8_t severity,bool secondary){
    fields.severity=severity;fields.secondary=secondary;Differences(before,after,fields);
    return (fields.severity||fields.changedRegions)&&Valid(fields);
}
inline Ptr ShowSelected(Peer& peer,Ptr out,Ptr record,Ptr actor,Ptr emitted){
    // ApplyNamed reconstructed a descriptor with this actor's own skeleton, skin and resource tables.
    // Only allow the exact resource that the shooter actually applied. An unsupported model receives no substitute.
    peer.entered=true;
    Ptr selected{},binding{};Id table{};Levels plan{},before{};
    if(!ident::Read(record,selected)||selected!=peer.asset||!ident::Read(record+0x18,table)||
       (table&&table!=peer.fields->table)||AssetJoint(selected)!=peer.fields->joint||
       !ident::Read(record+0x10,binding)||(peer.fields->boundJoint&&!binding)||!ident::Read(record+0x20,plan)||
       !ident::Read(actor+0x1a40,before)||!FitsPlan(before,plan,*peer.fields))return Empty(out);
    peer.matched=true;peer.inside=true;
    alignas(16) std::array<std::byte,0x50> actual{};
    const auto ret=applyOriginal(reinterpret_cast<Ptr>(actual.data()),record,actor,2,peer.attack,peer.fields->secondary,emitted);
    peer.inside=false;
    peer.finalEpoch=appearanceEpoch.load(std::memory_order_acquire);
    Levels after{};
    const bool returned=ret==reinterpret_cast<Ptr>(actual.data());
    const int severity=returned?std::to_integer<int>(actual[0x18]):-1;
    peer.applied=returned&&severity==peer.fields->severity&&
                  ident::Read(actor+0x1a40,after)&&MatchesRecordedRegions(before,after,*peer.fields);
    if(auto* p=namedCall.Get();p&&p->actor==actor&&p->call){
        p->severity=severity;
        obs::Note(obs::Limb,"named peer result","call effect table joint plan expected severity returnedOut applied secondary",
            {p->call,p->effect,peer.fields->table,peer.fields->joint,RegionPlan(plan),peer.fields->severity,severity,returned,peer.applied,peer.fields->secondary});
    }
    // The nested call has already applied the mesh. Keep the scripted named helper from emitting an additional detach event.
    return Empty(out);
}
inline Ptr ApplyFrom(Ptr out,Ptr record,Ptr actor,std::uint8_t mode,Ptr hit,std::uint8_t secondary,Ptr emitted,Ptr from){
    ++appearanceEpoch;
    if(auto* peer=receiving.Get();peer&&!peer->inside&&from==image+FromNamed&&actor==peer->actor){
        const auto result=peer->entered?Empty(out):ShowSelected(*peer,out,record,actor,emitted);
        if(auto* p=namedCall.Get();p&&p->actor==actor){
            ++p->applied;++p->suppressed;
            obs::Note(obs::Limb,"named suppressed","call returnedOut matched applied",{p->call,out&&result==out,peer->matched,peer->applied});
        }
        if(auto* p=limb_record::Current(actor))p->Add({0,0,0,limb_record::Kind::NamedSuppressed});
        return result;
    }
    Owner* shot=observing.Get();
    if(!shot||from!=image+FromSelection||shot->actor!=actor||shot->hit!=hit||mode!=2){
        if(shot)gunshot_trace::journal.Note(shot->trace,"injury applier provenance rejected");
        auto* physical=from==image+FromSelection&&mode==2?guest_combat::PhysicalAttack(hit,actor):nullptr;
        Levels before{},after{};
        const bool measured=physical&&ident::Read(actor+0x1a40,before);
        const auto result=applyOriginal(out,record,actor,mode,hit,secondary,emitted);const auto error=GetLastError();
        if(from==image+FromNamed){
            if(auto* p=namedCall.Get();p&&p->actor==actor){
                ++p->applied;
                obs::Note(obs::Limb,"named application","call effect recordTag mode hitTag secondary emittedTag returnedOut severityKnown returnedNonNull",
                    {p->call,p->effect,obs::Tag(record),mode,obs::Tag(hit),secondary,obs::Tag(emitted),out&&result==out,false,result!=0});
            }
        }
        if(auto* pending=limb_record::Current(actor,hit))
            pending->Add({0,0,0,from==image+FromNamed?limb_record::Kind::NamedReturn:limb_record::Kind::Applied});
        if(physical){
            ++physical->observation.injuryApplications;
            if(measured&&result==out&&guest_combat::PhysicalAttack(hit,actor)==physical&&ident::Read(actor+0x1a40,after))
                for(unsigned i=0;i<Regions;++i)if(before[i]!=after[i])physical->observation.changedRegions|=1u<<i;
        }
        SetLastError(error);return result;
    }
    Fields fields{};
    Levels before{};
    ++shot->appliers;
    if(auto* physical=guest_combat::PhysicalAttack(hit,actor))++physical->observation.injuryApplications;
    const char* failure="initial wound regions unreadable";
    const bool prepared=SelectedFields(*shot,record,fields,[&](Id name,Id table){return ModelAsset(name,table,actor);},&failure)&&
        ident::Read(actor+0x1a40,before);
    const auto ret=applyOriginal(out,record,actor,mode,hit,secondary,emitted);
    const auto saved=GetLastError();
    Levels after{};
    std::uint8_t severity{};
    const bool known=prepared&&out&&ret==out&&ident::Read(out+0x18,severity);
    if(known&&ident::Read(actor+0x1a40,after)){
        if(Observed(fields,before,after,severity,secondary!=0)){
            if(auto* physical=guest_combat::PhysicalAttack(hit,actor))physical->observation.changedRegions|=fields.changedRegions;
            if(fields.contact&&selectedLethalJoint)
                selectedLethalJoint(hit,actor,shot->shooter,fields.weapon,fields.joint,shot->trace);
            const auto delivery=enemy_wounds::Capture(shot->shooter,actor,fields,GetTickCount64(),shot->trace);
            gunshot_trace::journal.Output(shot->trace,"native injury applied",fields.effect,delivery.serial,fields);
            if(delivery.serial)++captured;else gunshot_trace::journal.Note(shot->trace,delivery.reason,fields.effect);
        }else gunshot_trace::journal.Note(shot->trace,"injury result unchanged or unsupported",fields.effect);
    }else{++unresolved;gunshot_trace::journal.Note(shot->trace,prepared?"injury result unreadable":failure);}
    if(auto* pending=limb_record::Current(actor,hit)){
        pending->Add({0,0,0,limb_record::Kind::Applied,0,fields.joint,fields.effect,fields.table,
            -1,-1,prepared?fields.distance:-1.f,known?int(severity):-1,0,0,fields.changedRegions});
    }
    obs::Note(obs::Limb,"selection result","trace mode secondary known severity changed",
        {shot->trace,mode,secondary,known,known?int(severity):-1,fields.changedRegions});
    SetLastError(saved);return ret;
}
inline Ptr __fastcall ApplyHook(Ptr out,Ptr record,Ptr actor,std::uint8_t mode,Ptr hit,std::uint8_t secondary,Ptr emitted){
    return ApplyFrom(out,record,actor,mode,hit,secondary,emitted,reinterpret_cast<Ptr>(_ReturnAddress()));
}
struct alignas(16) Attack {std::array<std::byte,0xc00> data{};};
inline bool LocalAttack(Attack& attack,Ptr victim,const Fields& fields){
    // The optional attack is used only by the visual applier. Give it no damage or hit list.
    // The independent blood event owns the detached mark. Use a real world frame for directional emitters.
    Pose pose{};Vec point{},ray{};
    if(!ReadPose(victim,pose)||!Project(fields,pose,point,ray))return false;
    using Init=void(__fastcall*)(Ptr,int);
    __try{
        const Ptr at=reinterpret_cast<Ptr>(attack.data.data());
        reinterpret_cast<Init>(image+0x394c10)(at,0);
        const auto shooter=enemy_wound_actor::ResolveHandle(image+0x41227c0);
        if(shooter){std::memcpy(attack.data.data()+8,&shooter.entry,8);std::memcpy(attack.data.data()+0x10,&shooter.generation,4);}
        std::memcpy(attack.data.data()+0x20,&fields.weapon,8);
        const std::array<float,4> position{point[0],point[1],point[2],1.f},travel{ray[0],ray[1],ray[2],0.f};
        std::memcpy(attack.data.data()+0x110,position.data(),16);std::memcpy(attack.data.data()+0x120,travel.data(),16);
        tw_player_locator::detail::BoundFrame bound{};
        if(!ident::Read(victim+0x100,bound))return false;
        std::memcpy(attack.data.data()+0x8e0,&bound,sizeof(bound));
        const auto origin=ident::Resolve(shooter);
        if(origin&&ident::Read(origin+0x100,bound))std::memcpy(attack.data.data()+0x950,&bound,sizeof(bound));
        return true;
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return false;}
}
inline bool InvokeNamed(Ptr victim,const Fields& f){
    __try{
        reinterpret_cast<NamedFn>(image+ApplyNamed)(f.effect,victim,2,0,0,f.secondary,0,1);
        return true;
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return false;}
}
#include "enemy_wound_native_descriptor.inl"
inline enemy_wounds::Verdict Present(Ptr victim,const Fields& f,Id now,bool perHit=false){
    if(!image||!victim||!Valid(f)||!player_shot_surface::Firearm(f.weapon))return {Decision::Refused,"unsupported observer wound"};
    if(receiving.Get())return {Decision::Pending,"observer wound renderer already active"};
    const auto body=ident::BodyOf(victim);
    Ptr model{};Levels before{};
    if(!body)return {Decision::Pending,"wound body unavailable"};
    if(!ident::Read(victim+0x180,model)||!model||!ident::Read(victim+0x1a40,before))return {Decision::Pending,"wound model or regions unavailable"};
    const Ptr asset=ModelAsset(f.effect,f.table,victim);
    if(!asset)return {Decision::Pending,"named wound resource unavailable"};
    if(AssetJoint(asset)!=f.joint)return {Decision::Refused,"local wound joint differs"};
    const auto eligible=LocalModel(victim,asset,f);
    if(eligible!=Decision::Presented)return {eligible,"local model lacks the selected wound table"};
    if(!perHit&&lastAppearance.Covers(body,model,asset,appearanceEpoch.load(),now,f,before)){++seenAppearance;return {Decision::Presented,nullptr,"existing wound read back"};}
    alignas(16) Descriptor chosen{};
    const auto prepared=MakeDescriptor(victim,asset,f,chosen);
    if(prepared!=Decision::Presented)return {prepared,"local wound descriptor or joint does not match"};
    Levels plan{};
    if(!ident::Read(reinterpret_cast<Ptr>(chosen.program.data()),plan)||!FitsPlan(before,plan,f))return {Decision::Refused,"observer wound region prestate differs"};
    Attack attack{};
    const bool contact=f.contact&&LocalAttack(attack,victim,f);
    if(f.contact&&!contact)return {Decision::Pending,"observer wound contact frame unavailable"};
    Ptr component{},currentModel{};int hp{};
    const bool living=ident::Read(victim+0x610,component)&&component&&ident::Read(component+0x40,hp)&&hp>0;
    if(!ident::Read(victim+0x180,currentModel)||currentModel!=model||ident::BodyOf(victim)!=body)return {Decision::Pending,"wound body or model moved"};
    Peer replay{victim,asset,contact?reinterpret_cast<Ptr>(attack.data.data()):0,&f};
    Scope scope(receiving,&replay);enemy_wound_surface::PeerScope blood(victim);
    if(!perHit&&living&&!InvokeNamed(victim,f)){++mismatches;return {Decision::Refused,"named wound renderer faulted"};}
    if(!replay.matched){
        if(ident::BodyOf(victim)!=body||!ident::Read(victim+0x180,currentModel)||currentModel!=model)
            return {Decision::Refused,"body changed before selected wound submission"};
        ++appearanceEpoch;
        if(!FromCorpse(replay,chosen)){++mismatches;return {Decision::Refused,"selected wound renderer faulted"};}
    }
    if(!replay.matched||!replay.applied){++mismatches;return {Decision::Refused,
        replay.matched?"wound renderer result differs from owner":"observer wound descriptor rejected"};}
    Levels after{};
    if(f.changedRegions&&replay.finalEpoch==appearanceEpoch.load()&&ident::Read(victim+0x1a40,after))
        lastAppearance={body,model,asset,replay.finalEpoch,now,f,after};
    ++reconciled;return {Decision::Presented,nullptr,"stock injury applied and verified"};
}
inline bool Install(Ptr base){
    if(image)return image==base&&selectOriginal&&describeOriginal&&applyOriginal&&lookupOriginal&&bestOriginal;
    if(!Verify(base))return false;
    struct Hook{Ptr rva;void* replacement;void** original;};
    const std::array hooks{
        Hook{Select,reinterpret_cast<void*>(SelectHook),reinterpret_cast<void**>(&selectOriginal)},
        Hook{Describe,reinterpret_cast<void*>(DescribeHook),reinterpret_cast<void**>(&describeOriginal)},
        Hook{0x13b9570,reinterpret_cast<void*>(BestHook),reinterpret_cast<void**>(&bestOriginal)},
        Hook{PairLookup,reinterpret_cast<void*>(LookupHook),reinterpret_cast<void**>(&lookupOriginal)},
        Hook{Apply,reinterpret_cast<void*>(ApplyHook),reinterpret_cast<void**>(&applyOriginal)}};
    for(unsigned i=0;i<hooks.size();++i){
        if(MH_CreateHook(reinterpret_cast<void*>(base+hooks[i].rva),hooks[i].replacement,hooks[i].original)==MH_OK)continue;
        while(i){--i;MH_RemoveHook(reinterpret_cast<void*>(base+hooks[i].rva));*hooks[i].original=nullptr;}
        return false;
    }
    // Observation is optional to the existing renderer. Failure here must
    // never disable, downgrade or reroute a gameplay hook.
    const std::array taps{
        Hook{ApplyNamed,reinterpret_cast<void*>(NamedHook),reinterpret_cast<void**>(&namedOriginal)},
        Hook{0x3bb830,reinterpret_cast<void*>(RegionHook),reinterpret_cast<void**>(&regionOriginal)},
        Hook{0x1e04c00,reinterpret_cast<void*>(IndexHook),reinterpret_cast<void**>(&indexOriginal)}};
    if(obs::enabled.load())for(unsigned i=0;i<taps.size();++i){
        if(MH_CreateHook(reinterpret_cast<void*>(base+taps[i].rva),taps[i].replacement,taps[i].original)==MH_OK)
            obs::installed.fetch_or(1u<<i);
    }
    image=base;return true;
}
inline std::string Status(){
    return "{\"gunContacts\":"+std::to_string(candidates.load())+",\"withoutPeer\":"+std::to_string(withoutPeer.load())+
        ",\"otherOrUnidentifiedShooter\":"+std::to_string(unidentified.load())+",\"physicalOwner\":"+std::to_string(owners.load())+
        ",\"withoutImpactPose\":"+std::to_string(missingPose.load())+",\"captured\":"+std::to_string(captured.load())+",\"applied\":"+std::to_string(reconciled.load())+
        ",\"unresolvedOwnerSelections\":"+std::to_string(unresolved.load())+",\"localOutputMismatch\":"+std::to_string(mismatches.load())+
        ",\"alreadyVerified\":"+std::to_string(seenAppearance.load())+",\"mirroredSelectionSuppressed\":"+
        std::to_string(suppressed.load())+",\"nativeFaults\":"+std::to_string(nativeFaults.load())+"}";
}
} // namespace standalone::enemy_wound_native
