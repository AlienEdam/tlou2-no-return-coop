#pragma once
#include "../src/leg_ground_trace.hpp"
#include <array>
#include <cstdio>
#include <stdexcept>
namespace leg_ground_tests {
using namespace standalone::leg_ground_trace;
inline std::array<std::uint32_t,0x6400/4> state{};
inline std::array<std::uint32_t,0x180/4> actor{};
inline std::array<std::uint32_t,8> joint{};
inline std::array<std::uint32_t,16> args{};
inline unsigned calls{}, expectedMask{};
struct Descriptor { Address reserved{},bank{}; };
struct Context { Address reserved[4]{},descriptor{}; };
inline Descriptor descriptor{};
inline Context context{};
inline std::array<std::uint32_t,16> prior{};
__declspec(noinline) inline void* __fastcall Evaluate(void* object,int index){
    if(object!=&context||index!=1||GetLastError()!=321)throw std::runtime_error("joint reader arguments");
    const bool same=descriptor.bank+32==reinterpret_cast<Address>(joint.data());
    descriptor.bank=reinterpret_cast<Address>(joint.data())-32;
    SetLastError(321);
    if(same)joint[0]=0xffc00123U;
    return joint.data();
}
inline void Check(bool ok){if(!ok)throw std::runtime_error("leg ground stack trace fixture");}
__declspec(noinline) inline void* __fastcall Consumer(Address s,void* result,Address body,void* move,
    void* origin,void* plane,void* surface,void* contact,int leg,const void* pose,const void* second,
    void* flag,void* weight){
    Check(GetLastError()==321);
    Check(s==reinterpret_cast<Address>(state.data())&&body==reinterpret_cast<Address>(actor.data()));
    Check(result==&args[0]&&move==&args[1]&&origin==&args[2]&&plane==&args[6]&&surface==&args[10]&&
          contact==&args[11]&&leg==1&&second==&args[12]&&flag==&args[13]&&weight==&args[14]);
    const auto stackEnd=reinterpret_cast<Address>(reinterpret_cast<const NT_TIB*>(NtCurrentTeb())->StackBase);
    const auto start=reinterpret_cast<Address>(_AddressOfReturnAddress());
    const auto end=stackEnd-start>4096?start+4096:stackEnd;
    bool found=false;
    for(auto p=start;p+sizeof(Record)<=end;p+=8){
        const auto* row=reinterpret_cast<const volatile Record*>(p);
        if(row->magic!=Magic||row->self!=p)continue;
        Check(!found&&row->actor==body&&row->state==s&&row->leg==1&&row->joint==reinterpret_cast<Address>(pose));
        Check(row->readMask==expectedMask);
        if(expectedMask&64)Check(row->jointIndex==1);
        const bool same=row->priorJoint==row->joint;
        if(expectedMask&32)Check(row->priorJoint==reinterpret_cast<Address>(same?joint.data():&prior[8]));
        for(unsigned i=0;i<8;++i){
            if(expectedMask&32)Check(row->priorPose[i]==(same?(i?joint[i]:0x3f800000U):prior[8+i]));
            if(expectedMask&1)Check(row->jointPose[i]==joint[i]);
            Check(row->legOffset[i]==state[(0x61b0+32)/4+i]&&row->boundLocal[i]==actor[0x130/4+i]);
            if(i<4)Check(row->plane[i]==args[6+i]&&row->origin[i]==args[2+i]);
        }
        found=true;
    }
    Check(found);++calls;
    args[13]=calls;SetLastError(456);return &args[15];
}
inline void Run(){
    auto previous=stock;stock=&Consumer;calls=0;
    for(unsigned i=0;i<8;++i){
        joint[i]=0xffc00000U+i;
        state[(0x61b0+32)/4+i]=100+i;actor[0x130/4+i]=200+i;
    }
    for(unsigned i=0;i<args.size();++i)args[i]=300+i;
    auto previousJoint=stockJoint;stockJoint=&Evaluate;
    context.descriptor=reinterpret_cast<Address>(&descriptor);
    for(unsigned i=0;i<8;++i)prior[8+i]=400+i;
    for(unsigned mode=0;mode<4;++mode){
        descriptor.bank=mode==0?reinterpret_cast<Address>(prior.data()):0;
        if(mode==3){
            descriptor.bank=reinterpret_cast<Address>(joint.data())-32;
            joint[0]=0x3f800000U;
        }
        expectedMask=(mode==0||mode==3)?127U:mode==1?95U:30U;
        SetLastError(321);
        const void* ptr=mode!=2?ObserveJoint(&context,1):nullptr;
        SetLastError(321);
        const auto result=Observe(reinterpret_cast<Address>(state.data()),&args[0],reinterpret_cast<Address>(actor.data()),
            &args[1],&args[2],&args[6],&args[10],&args[11],1,ptr,&args[12],&args[13],&args[14]);
        Check(GetLastError()==456&&result==&args[15]&&args[13]==calls);
    }
    stock=previous;stockJoint=previousJoint;
    std::puts("PASS leg ground trace preserves stock arguments, output and joint inputs before and after evaluation");
}
}
