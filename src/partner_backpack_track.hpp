// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/join-run/menu_document.hpp"
#include "tw_movement.hpp"
#include <array>
#include <atomic>
#include <cstring>
#include <cmath>
#include <cstdint>

namespace standalone::backpack_track {
inline std::atomic<bool> negotiated{};
using Point=tw_movement::V3;
void OwnerLayer(std::uintptr_t ac,std::uint8_t clip,float frame,unsigned count,float fps) noexcept;
using native_join::menu::Sid;
inline constexpr std::uint64_t Capability=Sid("backpack-drawn-track");
enum class Stage : std::uint8_t { Worn, Opening, Holding, Returning };
struct Clip {std::uint64_t body,prop;Stage stage;bool loop;};
// Retail overlays pair each craft with its --backpack clip. The large-weapon
// body variants share the regular prop clip, as in Twelve Weeks' bp_prop_clip_name.
#define NR_BAG_SET(prefix,stance,intro,loop,outro) \
    Clip{Sid(prefix intro),Sid(prefix stance "--backpack"),Stage::Opening,false}, \
    Clip{Sid(prefix loop),Sid(prefix loop "--backpack"),Stage::Holding,true}, \
    Clip{Sid(prefix outro),Sid(prefix outro "--backpack"),Stage::Returning,false}
#define NR_BAG_BANK(prefix) \
    NR_BAG_SET(prefix,"stand^craft-intro","stand^craft-intro","crouch-craft-idle","stand^craft-outro"), \
    NR_BAG_SET(prefix,"crouch-craft-intro","crouch-craft-intro","crouch-craft-idle","crouch-craft-outro"), \
    NR_BAG_SET(prefix,"prone-craft-intro","prone-craft-intro","prone-craft-idle","prone-craft-outro"), \
    NR_BAG_SET(prefix,"supine-craft-intro","supine-craft-intro","supine-craft-idle","supine-craft-outro"), \
    Clip{Sid(prefix "lg-stand^craft-intro"),Sid(prefix "stand^craft-intro--backpack"),Stage::Opening,false}, \
    Clip{Sid(prefix "lg-stand^craft-outro"),Sid(prefix "stand^craft-outro--backpack"),Stage::Returning,false}, \
    Clip{Sid(prefix "lg-crouch-craft-intro"),Sid(prefix "crouch-craft-intro--backpack"),Stage::Opening,false}, \
    Clip{Sid(prefix "lg-crouch-craft-outro"),Sid(prefix "crouch-craft-outro--backpack"),Stage::Returning,false}, \
    Clip{Sid(prefix "lg-supine-craft-intro"),Sid(prefix "supine-craft-intro--backpack"),Stage::Opening,false}, \
    Clip{Sid(prefix "lg-supine-craft-outro"),Sid(prefix "supine-craft-outro--backpack"),Stage::Returning,false}
inline constexpr std::array Clips{NR_BAG_BANK(""),NR_BAG_BANK("abby-")};
#undef NR_BAG_BANK
#undef NR_BAG_SET
inline constexpr unsigned BankSize=static_cast<unsigned>(Clips.size()/2);
inline unsigned IntroSlot(unsigned clip){
    const auto slot=clip%BankSize;
    // Ordinary rows contain intro/loop/outro, large-weapon rows intro/outro.
    constexpr std::array<unsigned,3> largeIntro{0,3,9};
    return slot<12?slot/3*3:largeIntro[(slot-12)/2];
}
inline std::uint8_t ClipId(std::uint64_t name){
    struct Cached {std::uint64_t name{};std::uint8_t clip{};};
    static thread_local std::array<Cached,64> cache{};
    auto& entry=cache[(name^(name>>32))%cache.size()];
    if(entry.name!=name){
        entry={name,0};
        for(unsigned i=0;i<Clips.size();++i)if(Clips[i].body==name){entry.clip=static_cast<std::uint8_t>(i+1);break;}
    }
    return entry.clip;
}
struct Sample {
    std::uint8_t clip{};float phase{},seconds{};
    bool drawn{},floor{},loose{};
    Stage stage{};
    Point relative{},world{};float height{};
    // Zero is legacy inventory. An enabled sample may have only a clip or only a draw.
    bool enabled{};
};
inline bool Bounded(const Point& p,float limit){
    for(float x:p)if(!std::isfinite(x)||std::abs(x)>limit)return false;
    return true;
}
inline bool Valid(const Sample& s){
    return s.enabled&&s.clip<=Clips.size()&&std::isfinite(s.phase)&&s.phase>=0&&s.phase<=1&&
        (s.clip?(std::isfinite(s.seconds)&&s.seconds>.05f&&s.seconds<=30):(s.phase==0&&s.seconds==0))&&static_cast<unsigned>(s.stage)<4&&(!s.floor||s.drawn)&&
        (!s.drawn||(Bounded(s.relative,8)&&Bounded(s.world,100000)))&&
        (!s.floor||(std::isfinite(s.height)&&std::abs(s.height)<=8));
}
inline Sample At(const Sample& a,const Sample& b,float t){
    if(!Valid(a)||!Valid(b)||a.clip!=b.clip||a.stage!=b.stage||a.loose!=b.loose)return a;
    Sample out=a;
    float end=b.phase;
    if(a.clip&&Clips[a.clip-1].loop&&a.phase>end+.5f)end+=1;
    out.phase=std::lerp(a.phase,end,t);if(out.phase>1)out.phase-=1;
    out.drawn=a.drawn&&b.drawn;out.floor=out.drawn&&a.floor&&b.floor;
    if(out.drawn)for(unsigned i=0;i<3;++i){
        out.relative[i]=std::lerp(a.relative[i],b.relative[i],t);
        out.world[i]=std::lerp(a.world[i],b.world[i],t);
    }
    if(out.floor)out.height=std::lerp(a.height,b.height,t);
    return out;
}
// Fixed extension, sent only after a signed clock offer. Keep world coordinates
// as floats so a millimetre quantizer never wraps a world-space coordinate.
inline constexpr unsigned WireBytes=36;
inline void Write(std::uint8_t* p,const Sample& s){
    p[0]=s.clip;p[1]=static_cast<unsigned>(s.stage)|(s.drawn?4:0)|(s.floor?8:0)|(s.loose?16:0);
    auto phase=static_cast<std::uint16_t>(std::lround(s.phase*65535));std::memcpy(p+2,&phase,2);
    std::memcpy(p+4,s.relative.data(),12);std::memcpy(p+16,s.world.data(),12);std::memcpy(p+28,&s.height,4);std::memcpy(p+32,&s.seconds,4);
}
inline bool Read(const std::uint8_t* p,Sample& s){
    if(p[1]&0xe0)return false;
    s={};s.enabled=true;s.clip=p[0];s.stage=static_cast<Stage>(p[1]&3);
    s.drawn=(p[1]&4)!=0;s.floor=(p[1]&8)!=0;s.loose=(p[1]&16)!=0;
    std::uint16_t phase{};std::memcpy(&phase,p+2,2);s.phase=float(phase)/65535;
    std::memcpy(s.relative.data(),p+4,12);std::memcpy(s.world.data(),p+16,12);std::memcpy(&s.height,p+28,4);std::memcpy(&s.seconds,p+32,4);
    return Valid(s);
}
}
