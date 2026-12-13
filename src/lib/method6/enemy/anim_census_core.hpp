#pragma once
// r43 animation-command census, pure part (no game calls, compiled by census_tests.cpp too).
//
// Ported from Twelve Weeks (GPL-3.0, https://twelve-weeks.com): winmm/src/net/anim/anim-tx.cpp CaptureLocalList and the
// opcode / plugin constants of winmm/src/net/anim/anim-internal.hpp. Same rules: every command is carried verbatim,
// substituted in place with a command that writes the same pose slot, or the whole frame is skipped. Plugins are kept
// only on ND's own whitelist (leg-fix-ik). The census only MEASURES the translated list on P1's (or P2's) own zombies;
// nothing here is sent or replayed in r43.
//
// Differences from Twelve Weeks' sender, both deliberate:
//  - feather blends (op 0x09) are not named: GetFeatherBlendId (0x14f1b40) takes an engine lock and the census makes no
//    game calls from animation jobs. They are counted and copied with their local index (non-portable; offline only).
//  - a header pose-slot count above MaxPoseSlots skips the frame here (their receiver rejects it, AnimListValid).
#include <cstdint>
#include <cstring>

namespace nr_census {
inline constexpr std::uintptr_t ClipNameId=0x18,ClipSkelId=0x50; // ArtItemAnim: precomputed nameId / its own skeleton id
inline constexpr std::uint32_t MaxDwords=1280,MaxPoseSlots=64,MaxFramePlugins=16;
enum : std::uint32_t {
    OpHeader=0x03,OpTerm=0x04,OpClip=0x07,OpBlend=0x08,OpFeather=0x09,OpFlip=0x0A,OpMirror=0x0B,OpJointPose=0x0C,OpEmpty=0x0D,Op0F=0x0F,
    OpPlugin=0x19,OpRetarget=0x1A,OpMarkLayer=0x1B,OpMarkSub=0x1C,OpMarkState=0x1D,Op20=0x20,Op21=0x21,Op22=0x22,
};
inline constexpr std::uint64_t SidLegFixIk=0xAE11F3FB9EB0B934ULL,SidAnkleBlendIk=0x1AF9425621463F95ULL,SidSubsystemIkNode=0xFC73468A1FEA1582ULL,
    SidJointSpring=0xF2C21B6CF6F13D1EULL,SidWeaponIkFeather=0x0BD2E9D87D2E194AULL,SidFallbackClip=0x9900A350C28C2705ULL; // fallback = tense-idle (ND's player rule)
enum class Skip:std::uint8_t {None,Empty,TooLong,Malformed,Header,Term,TermNotLast,Retarget,UnknownOp,SlotCount,UnnamedOutput};
inline const char* SkipName(Skip s){
    switch(s){case Skip::None:return "none";case Skip::Empty:return "empty";case Skip::TooLong:return "tooLong";case Skip::Malformed:return "malformed";
        case Skip::Header:return "header";case Skip::Term:return "term";case Skip::TermNotLast:return "termNotLast";case Skip::Retarget:return "retarget";
        case Skip::UnknownOp:return "unknownOp";case Skip::SlotCount:return "slotCount";case Skip::UnnamedOutput:return "unnamedOutput";}return "?";}
inline constexpr unsigned SkipKinds=static_cast<unsigned>(Skip::UnnamedOutput)+1;
inline std::uint32_t CmdOp(std::uint32_t d0){return d0&0xFFFFu;}
inline std::uint32_t CmdSize(std::uint32_t d0){return d0>>16;}
inline std::uint32_t MakeCmd(std::uint32_t op,std::uint32_t size){return (size<<16)|op;}
struct Result {
    Skip skip{};std::uint32_t outDwords{},unknownOp{},slots{};
    std::uint32_t clips{},unnamedClips{},feathers{},jointPose{},rawPointer{},markers{},pluginsCarried{},pluginsDropped{},blends{};
    std::uint32_t ops[64]{};std::uint32_t opOther{};
    std::uint64_t plugins[MaxFramePlugins]{};std::uint16_t pluginSize[MaxFramePlugins]{};std::uint8_t pluginCarried[MaxFramePlugins]{};std::uint32_t pluginKinds{};
};
inline void NotePlugin(Result& r,std::uint64_t sid,std::uint32_t size,bool carried){
    for(std::uint32_t i=0;i<r.pluginKinds;++i)if(r.plugins[i]==sid)return;
    if(r.pluginKinds<MaxFramePlugins){r.plugins[r.pluginKinds]=sid;r.pluginSize[r.pluginKinds]=static_cast<std::uint16_t>(size);r.pluginCarried[r.pluginKinds]=carried?1:0;++r.pluginKinds;}
}
// in = the commands CreateAnimCmds appended (cursorIn..cursorOut), n dwords. out must hold MaxDwords.
// clipName(pointer, nameId&, skelId&) -> bool reads ArtItemAnim +0x18 (nameId) / +0x50 (skelId).
enum class Subject { Player, Enemy };
template<class ClipName> Result Translate(const std::uint32_t* in,std::uint32_t n,std::uint32_t* out,ClipName&& clipName,Subject subject=Subject::Player){
    Result r;std::uint32_t o=0,headers=0,terms=0;
    std::uint32_t anonymousBaseEnd=0;
    if(!n){r.skip=Skip::Empty;return r;}
    if(n>MaxDwords){r.skip=Skip::TooLong;return r;}
    for(std::uint32_t i=0;i<n;){
        const std::uint32_t sz=CmdSize(in[i]),op=CmdOp(in[i]);
        if(op<64)++r.ops[op];else ++r.opOther;
        if(!sz||i+sz>n||sz>n){r.skip=Skip::Malformed;return r;}
        if(o+sz+6>MaxDwords){r.skip=Skip::TooLong;return r;}
        switch(op){
        case OpHeader:
            if(++headers!=1||o!=0||sz<2){r.skip=Skip::Header;return r;}
            r.slots=in[i+1];if(r.slots>MaxPoseSlots){r.skip=Skip::SlotCount;return r;}
            std::memcpy(out+o,in+i,sz*4ull);o+=sz;break;
        case OpClip:{
            if(sz<5){r.skip=Skip::Malformed;return r;}
            std::uint64_t pointer{};std::memcpy(&pointer,in+i+2,8);std::uint64_t nameId{};std::uint32_t skelId{};
            ++r.clips;std::memcpy(out+o,in+i,sz*4ull);
            if(pointer&&clipName(pointer,nameId,skelId)&&nameId){std::memcpy(out+o+2,&nameId,8);out[o+1]=skelId;o+=sz;}
            else{
                ++r.unnamedClips;out[o]=MakeCmd(OpEmpty,2);out[o+1]=in[i+4];o+=2;
                if(subject==Subject::Enemy && in[i+4]==0)anonymousBaseEnd=o;
            }
            break;}
        case OpFeather:
            ++r.feathers;std::memcpy(out+o,in+i,sz*4ull);
            if(sz>=10){std::memset(out+o+6,0,16);} // counts/factors are re-derived by a receiver; d10 stays a LOCAL index here
            o+=sz;break;
        case OpJointPose: // 3 raw joint-pose pointers: ND's own translation is a fallback clip at phase 0 into the same slot
            if(sz<2){r.skip=Skip::Malformed;return r;}
            ++r.jointPose;out[o]=MakeCmd(OpClip,6);out[o+1]=0;{const std::uint64_t f=SidFallbackClip;std::memcpy(out+o+2,&f,8);}
            out[o+4]=in[i+1];{const float zero=0.0f;std::memcpy(out+o+5,&zero,4);}o+=6;break;
        case Op22:
            // TW's interpreter captures FROM d1 into a local snapshot. Exporting
            // the snapshot has no effect on the source pose or its joint mask.
            if(subject==Subject::Enemy){
                if(sz!=4||in[i+1]>=r.slots){r.skip=Skip::Malformed;return r;}
                ++r.rawPointer;
                break;
            }
            [[fallthrough]];
        case Op20:case Op21: // locally addressed pose operations
            if(sz<2){r.skip=Skip::Malformed;return r;}
            ++r.rawPointer;out[o]=MakeCmd(OpEmpty,2);out[o+1]=in[i+1];o+=2;break;
        case OpPlugin:{
            if(sz<4){r.skip=Skip::Malformed;return r;}
            std::uint64_t sid{};std::memcpy(&sid,in+i+2,8);
            const bool carry=sid==SidLegFixIk&&sz==10; // ND's whitelist; every other plugin is an in-place modifier and is dropped
            NotePlugin(r,sid,sz,carry);
            if(!carry){++r.pluginsDropped;break;}
            ++r.pluginsCarried;std::memcpy(out+o,in+i,40);out[o+1]=0;out[o+4]=0;out[o+5]=0;std::memset(out+o+8,0,8);o+=10;break;}
        case OpMarkLayer:case OpMarkSub:case OpMarkState:++r.markers;break; // metadata, never executed (0x1c executed = assert + int3)
        case OpTerm:
            if(++terms!=1){r.skip=Skip::Term;return r;}
            // The interpreter publishes slot zero. This exact anonymous-clip
            // substitution would publish the reference body as a valid pose.
            // The TW sender skips an unnameable sample. Limit this refusal to
            // a proven final slot write; stripped metadata emits no command.
            if(anonymousBaseEnd && anonymousBaseEnd==o){r.skip=Skip::UnnamedOutput;return r;}
            std::memcpy(out+o,in+i,sz*4ull);o+=sz;break;
        case OpBlend:++r.blends;[[fallthrough]];
        case OpFlip:case OpMirror:case OpEmpty:case Op0F:
            std::memcpy(out+o,in+i,sz*4ull);o+=sz;break;
        case OpRetarget:r.skip=Skip::Retarget;r.unknownOp=op;return r; // ArtItemSkeleton* at d10:d11
        default:r.skip=Skip::UnknownOp;r.unknownOp=op;return r;          // unknown -> never guess
        }
        i+=sz;
    }
    if(headers!=1){r.skip=Skip::Header;return r;}
    if(terms!=1){r.skip=Skip::Term;return r;}
    if(o<2||CmdOp(out[o-2])!=OpTerm){r.skip=Skip::TermNotLast;return r;}
    r.outDwords=o;return r;
}
}
