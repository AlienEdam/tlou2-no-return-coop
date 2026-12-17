// SPDX-License-Identifier: GPL-3.0-only
// Retail flashlight presentation follows Twelve Weeks' flashlight.c. The SP spawn
// event writes a global player lamp. Its lower-level container constructor accepts
// an explicit attachment owner and leaves that singleton alone.
#pragma once
#include "partner_flashlight.hpp"
#include "partner_flashlight_pins.hpp"
#include "partner_flashlight_frame.hpp"
#include "body_read.hpp"
#include <sstream>

namespace standalone::partner_flashlight {
namespace mem=native_join::native;
using Handle=mem::Handle;
inline FrameRequest<Handle> frameRequest;
inline RetiringLights<Handle> retiringLights;
inline std::atomic<bool> frameReady{};
inline Aim DrawnOwnerAim(Handle,bool allowPending=true);
inline State SubmittedOwnerLight(Handle,Id);
inline void ScopeProjection(Handle,native_join::Place);
inline void ForgetProjectedOwner();
inline std::atomic<bool> projectionReady{};
inline constexpr std::uintptr_t PlayerLamp=0x4103b08,Pool=0x40d7910,PlayerDefine=0x3f03b28;
inline constexpr Id Military=0x6b15cf8de1fadeULL,FlashlightAttach=0xf2612aea948e517eULL,Root=0xa354fd1ff0c467c5ULL;
struct alignas(16) Attachment {
    std::array<std::uint8_t,0xb0> bytes{};
    template<class T> void Set(unsigned offset,const T& value){std::memcpy(bytes.data()+offset,&value,sizeof(value));}
    explicit Attachment(Handle actor){
        Set(0x1c,1.f);Set(0x3c,1.f);Set(0x40,actor);Set(0x50,Military);
        Set(0x70,FlashlightAttach);Set(0x78,Root);bytes[0xa0]=0xff;
    }
};
static_assert(sizeof(Attachment)==0xb0);
struct Counters {
    std::atomic<Id> captures{},ownerOn{},wantOn{},wantOff{},attachments{},ownerDrawnAim{},ownerCameraAim{},appliedOn{},appliedOff{},failed{},retired{};
} inline counts;
inline bool Available(){
    static const bool ok=Verified(mem::game);
    return ok;
}
inline bool Invoke(const Pin& pin,void* vm,const Id* arg,Id& result){
    alignas(16) Id out[2]{};
    using Fn=tw_player_inputs::detail::Native;
    __try{
        if(reinterpret_cast<Fn>(mem::game+pin.rva)(out,arg?1:0,arg,vm)!=out)return false;
        result=out[0];return true;
    }__except(NR_FREEZE_FILTER(187,r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool CameraDirection(void* vm,Aim& direction){
    Id locator{},rotation{};
    std::array<float,4> q{};
    if(vm&&Available()&&Invoke(Reticle,vm,nullptr,locator)&&locator&&locator!=UINT64_MAX&&
       Invoke(Rotation,vm,&locator,rotation)&&rotation&&rotation!=UINT64_MAX&&mem::Read(rotation,q))
        {direction=CameraAim(q);return true;}
    return false;
}
inline Sample Capture(Handle owner,native_join::Place place,Id now,void* vm){
    static Handle previous{};
    static native_join::Place previousPlace{};
    static Sample last{};
    if(!owner.slot||!vm){ScopeProjection({},{});previous={};previousPlace={};last={};return {};}
    if(owner==previous&&place==previousPlace&&last.at&&now>=last.at&&now-last.at<65)return last;
    if(owner!=previous||place!=previousPlace)ScopeProjection(owner,place);
    previous=owner;previousPlace=place;last={};
    if(!Available()||mem::Seat(0)!=owner)return {};
    Id on{};
    if(!Invoke(OwnerOn,vm,nullptr,on)||on>1)return {};
    last={{true,on!=0,{}},now};
    if(on){
        const auto submitted=SubmittedOwnerLight(owner,now);
        if(submitted.known)last.state=submitted;
        else last.state.aim=DrawnOwnerAim(owner,!projectionReady.load(std::memory_order_acquire));
        if(last.state.aim!=Aim{})++counts.ownerDrawnAim;
        else if(CameraDirection(vm,last.state.aim))++counts.ownerCameraAim;
        ++counts.ownerOn;
    }else ForgetProjectedOwner();
    ++counts.captures;return last;
}
struct PoolEntry {Handle light{};int on=-1;};
inline PoolEntry Find(Handle container){
    for(unsigned i=0;i<32;++i){
        const auto slot=mem::game+Pool+i*0xd0;
        Handle light{},owner{};std::uint8_t flags{};
        if(!mem::Read(slot,light)||!light.slot)continue;
        const auto process=mem::Resolve(light);
        if(process&&mem::Read(process+0x190,owner)&&owner.slot==container.slot&&owner.generation==container.generation&&
           mem::Read(slot+0x10,flags)){light.reserved=0;return {light,(flags>>1)&1};}
    }
    return {};
}
struct Native {
    bool Partner(Handle actor)const{return actor.slot&&actor!=mem::Seat(0)&&actor==mem::Seat(1);}
    // Recheck the viewer's stock singleton even on cleanup after a room or role change.
    std::uintptr_t Private(Handle container)const{
        Handle stock{};
        if(!container.slot||!mem::Read(mem::game+PlayerLamp,stock)||
           (stock.slot==container.slot&&stock.generation==container.generation)||
           container==mem::Seat(0)||container==mem::Seat(1))return 0;
        return mem::Resolve(container);
    }
    Handle Spawn(Handle actor)const{
        if(!Partner(actor))return {};
        using Lookup=std::uintptr_t(__fastcall*)(Id);
        using Construct=std::uintptr_t(__fastcall*)(const Attachment*,unsigned,Id,Id,Id,unsigned);
        __try{
            Id standard{},definition{};mem::Read(mem::game+PlayerDefine,standard);
            const Id variants[]{standard,0x125a98770fdf00b4ULL,0x7bc1e8f0754a263fULL,0x07da56a5e26b135fULL};
            for(Id candidate:variants){
                if(!candidate)continue;
                const auto row=reinterpret_cast<Lookup>(mem::game+Define.rva)(candidate);
                std::uintptr_t value{};std::uint8_t flags{};
                if(row&&mem::Read(row,value)&&value&&mem::Read(value+0x78,flags)){definition=candidate;break;}
            }
            if(!definition)return {};
            const Attachment settings(actor);
            const auto result=reinterpret_cast<Construct>(mem::game+SpawnContainer.rva)(&settings,4,definition,0,1,actor.generation);
            Handle created{};
            if(result&&mem::Read(result+0x80,created.slot)&&mem::Read(result+0x94,created.generation)&&Private(created)==result){
                frameRequest.Bound(actor,created);++counts.attachments;return created;
            }
        }__except(NR_FREEZE_FILTER(187,r15_context::NativeException(GetExceptionCode()))){}
        ++counts.failed;return {};
    }
    int ReadState(Handle container)const{return Private(container)?Find(container).on:-1;}
    void Switch(Handle container,bool on)const{
        const auto process=Private(container);
        if(!process||Find(container).on<0)return;
        using SwitchFn=void(__fastcall*)(std::uintptr_t,std::uint8_t,void*,std::uint8_t);
        __try{reinterpret_cast<SwitchFn>(mem::game+SetOn.rva)(process,static_cast<std::uint8_t>(on),nullptr,1);}
        __except(NR_FREEZE_FILTER(187,r15_context::NativeException(GetExceptionCode()))){++counts.failed;return;}
        if(ReadState(container)==static_cast<int>(on)){if(on)++counts.appliedOn;else ++counts.appliedOff;}
        else ++counts.failed;
    }
    void Point(Handle container,const Aim& aim)const{
        if(frameReady.load(std::memory_order_acquire))return;
        const auto process=Private(container);
        if(!process)return;
        // +0x130 is the container's world locator on THIS partner's strap. The
        // source stays just forward of it. Only the owner samples a camera.
        alignas(16) std::array<float,4> source{},direction{};
        if(!mem::Read(process+0x130,source))return;
        for(unsigned i=0;i<3;++i){
            if(!std::isfinite(source[i])||std::abs(source[i])>100000.f)return;
            direction[i]=aim[i]/32767.f;source[i]+=0.15f*direction[i];
        }
        source[3]=1;
        using Src=void(__fastcall*)(std::uintptr_t,const float*);
        using Dir=void(__fastcall*)(std::uintptr_t,const float*,float);
        __try{
            reinterpret_cast<Src>(mem::game+Source.rva)(process,source.data());
            reinterpret_cast<Dir>(mem::game+Direction.rva)(process,direction.data(),-1.f);
        }__except(NR_FREEZE_FILTER(187,r15_context::NativeException(GetExceptionCode()))){++counts.failed;}
    }
    void Retire(Handle container)const{
        frameRequest.Unbound(container);
        retiringLights.Remember(container,GetTickCount64());
        if(!Private(container))return;
        const auto entry=Find(container);
        if(entry.on==1)Switch(container,false);
        using RetireFn=void(__fastcall*)(const Handle*);
        __try{
            const auto retire=reinterpret_cast<RetireFn>(mem::game+Remove.rva);
            if(entry.light.slot)retire(&entry.light);
            if(Private(container))retire(&container);
            ++counts.retired;
        }__except(NR_FREEZE_FILTER(187,r15_context::NativeException(GetExceptionCode()))){++counts.failed;}
    }
};
inline Native nativeLight;
#include "partner_flashlight_frame_native.inl"
inline Display<Handle> display;
inline State wanted{};
inline void Reset(){
    frameRequest.Clear();display.Reset(nativeLight);wanted={};
}
inline void Present(Handle actor,Id ticket,const native_join::Presence& peer,Id now){
    if(!actor.slot||!ticket||!peer.flashlightUntil||now>=peer.flashlightUntil||!peer.flashlight.Sane()||!Available()){
        Reset();return;
    }
    if(!wanted.known||wanted.on!=peer.flashlight.on){if(peer.flashlight.on)++counts.wantOn;else ++counts.wantOff;}
    wanted=peer.flashlight;
    frameRequest.Update(actor,ticket,peer.fxIncarnation,wanted,peer.flashlightUntil,RelativeOrigin(peer.body,wanted.source));
    display.Update(nativeLight,actor,ticket,peer.fxIncarnation,wanted,now);
}
inline std::string Status(){
    std::ostringstream out;
    out<<"{\"ownerSamples\":"<<counts.captures.load()<<",\"ownerOnSamples\":"<<counts.ownerOn.load()
       <<",\"peerOnTransitions\":"<<counts.wantOn.load()<<",\"peerOffTransitions\":"<<counts.wantOff.load()
       <<",\"partnerAttachments\":"<<counts.attachments.load()<<",\"poolOnWritesConfirmed\":"<<counts.appliedOn.load()
       <<",\"poolOffWritesConfirmed\":"<<counts.appliedOff.load()<<",\"failures\":"<<counts.failed.load()
       <<",\"retired\":"<<counts.retired.load()<<",\"nativeFrameHook\":"<<(frameReady.load()?"true":"false")
       <<",\"partnerLightingFrames\":"<<frameCounts.frames.load()<<",\"verifiedOverrides\":"<<frameCounts.latched.load()
       <<",\"matchingOutputFrames\":"<<frameCounts.solved.load()<<",\"differentOutputFrames\":"<<frameCounts.different.load()
       <<",\"bothLampsOnFrames\":"<<frameCounts.bothOn.load()<<",\"maximumLitRowsForContainer\":"<<frameCounts.largestOwnedCount.load()
       <<",\"sameContainerMultipleOnSamples\":"<<frameCounts.multipleEntries.load()<<",\"expiredFrameOffs\":"<<frameCounts.expired.load()
       <<",\"retiredButLitSwitchOffs\":"<<frameCounts.retiredOn.load()<<",\"localDrawnAimSamples\":"<<counts.ownerDrawnAim.load()
       <<",\"localCameraFallbackSamples\":"<<counts.ownerCameraAim.load()
       <<",\"submittedProjectionHook\":"<<(projectionReady.load()?"true":"false")
       <<",\"ownerProjectedRays\":"<<projectionCounts.ownerFrames.load()<<",\"ownerProjectedSamples\":"<<projectionCounts.ownerSamples.load()
       <<",\"receivedSignedLampStates\":"<<signedLightStates.load()<<",\"receivedSignedLampOrigins\":"<<signedLightOrigins.load()
       <<",\"projectionFramesWithBoundPartner\":"<<projectionCounts.signedFrames.load()<<",\"selectedProjectionRows\":"<<projectionCounts.selected.load()
       <<",\"correctedProjectionDirections\":"<<projectionCounts.corrected.load()<<",\"submittedPartnerDirections\":"<<projectionCounts.readbacks.load()
       <<",\"submittedPartnerOrigins\":"<<projectionCounts.origins.load()<<",\"signedOriginTooFar\":"<<projectionCounts.tooFar.load()
       <<",\"strapCallbacks\":"<<projectionCounts.strapCallbacks.load()<<",\"strapWrongOwner\":"<<projectionCounts.strapOwner.load()
       <<",\"strapInvalidPose\":"<<projectionCounts.strapPose.load()<<",\"strapSetterRejected\":"<<projectionCounts.strapSetter.load()
       <<",\"lastOwnerSubmittedDirection\":"<<AimJSON(projectionCounts.ownerAxis.load())
       <<",\"lastPartnerSubmittedDirection\":"<<AimJSON(projectionCounts.peerAxis.load())<<"}";return out.str();
}
}
