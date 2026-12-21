#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace standalone::r15_audio::identity {
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
template<class T> bool Read(Ptr at,T& value){
#ifdef NR_TEST_NATIVE_READ
    NR_TEST_NATIVE_READ(Identity,at,sizeof(value));
#endif
    if(at<0x10000||at>UINTPTR_MAX-sizeof(value))return false;
    __try{std::memcpy(&value,reinterpret_cast<const void*>(at),sizeof(value));return true;}
    __except(NR_FREEZE_FILTER(153, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct Body {
    Ptr entry{};Id id{};unsigned generation{};
    explicit operator bool()const{return entry&&id&&generation;}
    bool operator==(const Body&)const=default;
};
inline Body BodyOf(Ptr actor){
    Body result;Ptr resolved{};std::uint8_t flags{};unsigned again{};
    if(!actor||(actor&7)||!Read(actor+0xc,flags)||(flags&1)||!Read(actor+0x94,result.generation)||
       !Read(actor+0xc0,result.id)||!Read(actor+0x80,result.entry)||!result||!Read(result.entry+8,resolved)||
       resolved!=actor||!Read(actor+0x94,again)||again!=result.generation)return {};
    return result;
}
inline Ptr Resolve(Body body){
    Ptr actor{};return body&&Read(body.entry+8,actor)&&BodyOf(actor)==body?actor:0;
}
inline Body Handle(Ptr field){
    Ptr entry{},actor{};unsigned gen{};
    if(!Read(field,entry)||!entry||!Read(field+8,gen)||!gen||!Read(entry+8,actor))return {};
    const auto result=BodyOf(actor);
    return result.entry==entry&&result.generation==gen?result:Body{};
}

}

