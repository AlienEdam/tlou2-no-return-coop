// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_input_trace.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <intrin.h>
#include <climits>

#include "partner_motion_journal.hpp"
namespace standalone::leg_ground_trace {
namespace mj=motion_journal;
using Address = std::uintptr_t;
// The retail call returns its result buffer. Arguments 5-13 occupy ordinary
// x64 stack slots; argument 9 is the signed leg index.
using Apply = void* (__fastcall*)(Address,void*,Address,void*,void*,void*,void*,void*,
                                  int,const void*,const void*,void*,void*);
inline Apply stock{};
inline bool enabled=true;
inline constexpr std::uint64_t Magic = 0x314547415254474cull;
using JointReader = void* (__fastcall*)(void*,int);
inline JointReader stockJoint{};
struct JointSample {
    Address address{};
    std::uint32_t pose[8]{};
    unsigned mask{};
    int index{};
};
struct Lookup {
    void* callSlot{};
    void* result{};
    JointSample before{};
};
inline constinit thread_local Lookup lastLookup{};
struct Record {
    std::uint64_t magic, self, actor, state, leg, joint, readMask;
    std::uint32_t jointPose[8], legOffset[8], boundLocal[8], plane[4], origin[4];
    Address priorJoint;
    std::int64_t jointIndex;
    std::uint32_t priorPose[8];
};
static_assert(sizeof(Record)==232);

// A failed diagnostic read must never replace the outcome of the stock call.
template<size_t N> inline unsigned Sample(volatile std::uint32_t (&out)[N], Address address, unsigned bit) {
    __try {
        std::uint32_t raw[N];
        std::memcpy(raw,reinterpret_cast<const void*>(address),sizeof raw);
        for(size_t i=0;i<N;++i)out[i]=raw[i];
        return bit;
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION || GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
               ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return 0; }
}

// The getter prepares the indexed joint through its virtual evaluator before
// returning the current pose-bank row. A bank can be absent or change there.
inline JointSample BeforeLookup(Address context,int index){
    JointSample before{};
    before.index=index;
    if(!context||index<0)return before;
    __try {
        Address descriptor{},bank{};
        std::memcpy(&descriptor,reinterpret_cast<const void*>(context+0x20),sizeof descriptor);
        if(!descriptor)return before;
        std::memcpy(&bank,reinterpret_cast<const void*>(descriptor+8),sizeof bank);
        if(!bank)return before;
        before.address=bank+static_cast<Address>(index)*32;
        before.mask=Sample(before.pose,before.address,32);
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION || GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
               ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {}
    return before;
}
__declspec(noinline) inline void* __fastcall ObserveJoint(void* context,int index){
    const auto error=GetLastError();
    const auto before=BeforeLookup(reinterpret_cast<Address>(context),index);
    if(before.mask)partner_input::Observe(partner_input::Job(),partner_input::Stage::LegJointBefore,before.pose,8,
                                        static_cast<unsigned>(index),before.address);
    SetLastError(error);
    void* result=stockJoint(context,index);
    const auto returnedError=GetLastError();
    partner_input::Native(partner_input::Job(),partner_input::Stage::LegJoint,result,8,static_cast<unsigned>(index));
    lastLookup={_AddressOfReturnAddress(),result,before};
    SetLastError(returnedError);
    return result;
}

// The active worker stack is retained by WER even when it omits the rig heap.
// Each nested call owns its record. Clear the marker on return so a stale
// stack copy cannot be mistaken for the active leg.
__declspec(noinline) inline void* __fastcall Observe(Address state,void* result,Address actor,void* movement,
    void* origin,void* plane,void* surface,void* contact,int leg,const void* joint,const void* otherJoint,
    void* flag,void* weight) {
    const auto error=GetLastError();
    volatile Record row{};
    row.self=reinterpret_cast<Address>(&row);
    row.actor=actor;row.state=state;row.leg=static_cast<std::uint64_t>(leg);row.joint=reinterpret_cast<Address>(joint);
    const auto legPose=state+0x61b0+static_cast<Address>(leg)*32;
    unsigned mask=Sample(row.jointPose,row.joint,1);
    mask|=Sample(row.legOffset,legPose,2);
    mask|=Sample(row.boundLocal,actor+0x130,4);
    mask|=Sample(row.plane,reinterpret_cast<Address>(plane),8);
    mask|=Sample(row.origin,reinterpret_cast<Address>(origin),16);
    // These two direct calls share one outgoing stock stack area, with no
    // intervening call. A nested evaluator publishes its outer lookup last.
    if(lastLookup.callSlot==_AddressOfReturnAddress()&&lastLookup.result==joint){
        row.priorJoint=lastLookup.before.address;
        row.jointIndex=lastLookup.before.index;
        for(unsigned i=0;i<8;++i)row.priorPose[i]=lastLookup.before.pose[i];
        mask|=64|lastLookup.before.mask;
    }
    lastLookup.callSlot=nullptr;
    const auto trace=motion_journal::Actor(actor);
    const auto record=[&](unsigned bit,partner_input::Stage stage,const volatile void* data,unsigned count,Address address){
        if(mask&bit)partner_input::Observe(trace,stage,const_cast<const void*>(data),count,static_cast<unsigned>(leg),address);
    };
    using enum partner_input::Stage;
    if(mask&1)partner_input::Observe(trace,LegJoint,const_cast<const std::uint32_t*>(row.jointPose),8,
                                    mask&64?static_cast<unsigned>(row.jointIndex):UINT_MAX,row.joint);record(2,LegOffset,row.legOffset,8,legPose);
    record(4,LegLocal,row.boundLocal,8,actor+0x130);record(8,LegPlane,row.plane,4,reinterpret_cast<Address>(plane));
    record(16,LegOrigin,row.origin,4,reinterpret_cast<Address>(origin));
    mj::Event ground(trace,mj::GroundIn,legPose,static_cast<unsigned>(leg),state);
    ground.Add(0,joint,8);ground.Add(8,otherJoint,8);ground.Add(16,reinterpret_cast<void*>(legPose),8);
    ground.Add(24,plane,4);ground.Add(28,origin,4);ground.Add(32,contact,4);
    ground.Add(36,reinterpret_cast<void*>(state+0x6440),8);
    if(mask&32)ground.Add(44,lastLookup.before.pose,8);
    if(mask&64){
        ground.Add(52,&lastLookup.before.address,2);ground.Add(54,&lastLookup.before.index,1);
    }
    ground.Send();
    row.readMask=mask;
    row.magic=Magic;
    _ReadWriteBarrier();
    SetLastError(error);
    void* returned=stock(state,result,actor,movement,origin,plane,surface,contact,leg,joint,otherJoint,flag,weight);
    mj::Event after(trace,mj::GroundOut,legPose,static_cast<unsigned>(leg),state);
    after.Add(0,returned,8);after.Add(8,contact,4);after.Add(12,origin,4);after.Add(16,plane,4);after.Add(20,weight,4);after.Send();
    row.magic=0;
    return returned;
}
}
