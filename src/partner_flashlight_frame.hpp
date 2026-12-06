#pragma once
#include "partner_flashlight.hpp"
#include <algorithm>
#include <atomic>
#include <mutex>

namespace standalone::partner_flashlight {
using Axis=std::array<float,4>;
inline float Dot(const Axis& a,const Axis& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Axis Normal(Axis a){
    const float length=std::sqrt(Dot(a,a));if(!std::isfinite(length)||length<.001f)return {};
    for(unsigned i=0;i<3;++i)a[i]/=length;
    a[3]=0;return a;
}
inline Axis Smoothed(Axis from,const Axis& to,float fraction){
    if(from==Axis{}||fraction>=1.f)return to;
    const float cosine=std::clamp(Dot(from,to),-1.f,1.f);
    if(cosine>.9998f)return to;
    Axis tangent{};for(unsigned i=0;i<3;++i)tangent[i]=to[i]-cosine*from[i];
    tangent=Normal(tangent);
    if(tangent==Axis{}){
        // A 180-degree turn has no preferred side. Pick a perpendicular world axis.
        tangent=std::abs(from[1])<.9f?Normal({from[2],0,-from[0],0}):Normal({-from[1],from[0],0,0});
    }
    const float turn=std::acos(cosine)*fraction;
    for(unsigned i=0;i<3;++i)from[i]=from[i]*std::cos(turn)+tangent[i]*std::sin(turn);
    return Normal(from);
}
template<class Handle> class FrameRequest {
    mutable std::mutex lock_;
    std::atomic<std::uintptr_t> containerSlot_{};
    Handle actor_{},container_{};
    Id ticket_{},incarnation_{},until_{},lastFrame_{};
    State request_{};
    LocalOrigin localSource_{};
    Axis current_{};
public:
    struct AimAt {Handle actor{};Axis aim{};bool on{};LocalOrigin source{};};
    bool Active()const{return containerSlot_.load(std::memory_order_acquire)!=0;}
    bool Possible(std::uintptr_t slot)const{return slot&&slot==containerSlot_.load(std::memory_order_acquire);}
    void Clear(){
        std::lock_guard lock(lock_);containerSlot_.store(0,std::memory_order_release);
        actor_={};container_={};ticket_=incarnation_=until_=lastFrame_=0;request_={};current_={};localSource_={};
    }
    void Update(Handle actor,Id ticket,Id incarnation,State state,Id until,LocalOrigin localSource={}){
        std::lock_guard lock(lock_);
        if(actor!=actor_||ticket!=ticket_||incarnation!=incarnation_){
            containerSlot_.store(0,std::memory_order_release);container_={};current_={};lastFrame_=0;
        }
        actor_=actor;ticket_=ticket;incarnation_=incarnation;request_=state;until_=until;localSource_=localSource;
        if(!state.on){current_={};lastFrame_=0;}
    }
    void Bound(Handle actor,Handle container){
        std::lock_guard lock(lock_);
        if(actor==actor_&&container.slot){container_=container;containerSlot_.store(container.slot,std::memory_order_release);}
    }
    void Unbound(Handle container){
        std::lock_guard lock(lock_);
        if(container_==container){containerSlot_.store(0,std::memory_order_release);container_={};current_={};lastFrame_=0;}
    }
    AimAt At(Handle container,Id now){
        if(!Possible(container.slot))return {};
        std::lock_guard lock(lock_);
        if(container_!=container||!actor_.slot)return {};
        if(!request_.known||!request_.on||!until_||now>=until_)return {actor_,{},false};
        if(request_.aim==Aim{})return {actor_,{},true};
        Axis to{};for(unsigned i=0;i<3;++i)to[i]=static_cast<float>(request_.aim[i])/32767.f;
        to=Normal(to);
        if(!lastFrame_||now<lastFrame_||now-lastFrame_>250)current_=to;
        else if(now>lastFrame_){
            const float fraction=1.f-std::exp2(-static_cast<float>(now-lastFrame_)/28.f);
            current_=Smoothed(current_,to,fraction);
        }
        lastFrame_=now;return {actor_,current_,true,localSource_};
    }
};
template<class Handle> class RetiringLights {
    struct Row {Handle handle{};Id until{};};
    mutable std::mutex lock_;std::array<Row,8> rows_{};unsigned next_{};
    std::atomic<Id> lastUntil_{};
public:
    bool Possible(Id now)const{return now<lastUntil_.load(std::memory_order_acquire);}
    void Remember(Handle h,Id now){
        if(!h.slot||!h.generation)return;
        std::lock_guard lock(lock_);rows_[next_++%rows_.size()]={h,now+2500};
        lastUntil_.store(now+2500,std::memory_order_release);
    }
    bool Has(Handle h,Id now)const{
        if(!Possible(now))return false;
        std::lock_guard lock(lock_);
        for(const auto& row:rows_)if(now<row.until&&row.handle==h)return true;
        return false;
    }
};
} // namespace standalone::partner_flashlight
