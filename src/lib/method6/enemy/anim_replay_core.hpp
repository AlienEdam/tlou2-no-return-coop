#pragma once
// r44 enemy AnimCmdList replay, pure part (no game calls; compiled by replay_tests.cpp too).
//
// Lists are the translated form anim_census_core.hpp produces on P1 (clip d1 = the clip's own skeleton id, d2:d3 = its
// nameId). ListValid is Twelve Weeks' AnimListValid (GPL-3.0, winmm/src/net/anim/anim-codec.cpp) for the opcodes zombies
// use: a malformed count or slot index is a memory-corruption primitive (the interpreter bounds-checks nothing), so a list
// that fails is never executed, not even partly.
// Wire payload (ours, lossless, one list, independent of every other packet except the clip table, which is resent):
//   u8 version | u32 skelId (hoisted) | u32 tableHash | u8 tableCount | u8 flags (1 = table follows) | [tableCount x u64]
//   u16 dwords | u16 commands | commands: u8 code + fields (codes below). Exact 32-bit floats, nothing quantized.
// Interpolation: two lists of the same shape (same dwords except clip phases and blend weights) blend phases and weights
// at the playback time; a shape change switches at the midpoint; past the newest list phases run on at the last rate for
// at most ExtrapolateUs, then the list holds.
#include "anim_census_core.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace nr_replay {
using nr_census::CmdOp;using nr_census::CmdSize;using nr_census::MakeCmd;
inline constexpr std::uint32_t MaxDwords=768,MaxTable=64,MaxPoseSlots=nr_census::MaxPoseSlots;
inline constexpr std::uint8_t PayloadVersion=1,PlayerPayloadVersion=2;
inline constexpr auto PlayerMaxDwords=nr_census::MaxDwords;
inline constexpr float MaxPhaseStep=30.0f;              // frames between two samples that still interpolate (else: switch)
inline constexpr std::int64_t ExtrapolateUs=100000;      // phases run on past the newest list for at most this long
enum : std::uint8_t {CHeader=0,CTerm=1,CClip=2,CClipSkel=3,CBlend1=4,CBlend0=5,CBlendW=6,CBlendX=7,CEmpty=8,CFlip=9,CMirror=10,CRaw=11,CLegFix=12,CFeather=13,CSlotMask=14};

// ---------------------------------------------------------------- validation (Twelve Weeks AnimListValid)
inline bool ListValid(const std::uint32_t* c,std::uint32_t n,bool player=false){
    using namespace nr_census;
    if(n<4||n>(player?PlayerMaxDwords:MaxDwords)||CmdOp(c[0])!=OpHeader)return false;
    const std::uint32_t count=c[1];if(count<1||count>MaxPoseSlots)return false;
    std::uint32_t headers=0,terms=0,i=0;bool writesSlot0=false,termLast=false;
    const auto finite=[](std::uint32_t word){float f{};std::memcpy(&f,&word,4);return std::isfinite(f);};
    const auto read=[&](std::uint32_t s){return s<count;};
    const auto write=[&](std::uint32_t s){if(s>=count)return false;if(s==0)writesSlot0=true;return true;};
    while(i<n){
        const std::uint32_t sz=CmdSize(c[i]),op=CmdOp(c[i]);
        if(sz<1||i+sz>n)return false;termLast=false;
        if(player&&(op==OpClip||op==OpBlend||op==OpFeather)&&(sz<6||!finite(c[i+5])))return false;
        if(player&&op==OpClip&&(!c[i+1]||!(c[i+2]|c[i+3])))return false;
        switch(op){
        case OpHeader:if(++headers!=1||i!=0||sz!=2)return false;break;
        case OpTerm:if(++terms!=1||sz!=2)return false;termLast=true;break;
        case OpClip:if(sz!=6||!write(c[i+4]))return false;break;
        case OpBlend:if(sz!=6||!read(c[i+1])||!read(c[i+2])||!write(c[i+3]))return false;break;
        case OpFeather:if(sz!=12||!read(c[i+1])||!read(c[i+2])||!write(c[i+3]))return false;
            if(player&&(c[i+6]||c[i+7]||c[i+8]||c[i+9]||!(c[i+10]|c[i+11])||c[i+4]>2))return false;
            break; // 0x08/0x09 share the handler: d1 is a slot
        case OpFlip:case OpMirror:case OpEmpty:if(sz!=2||!write(c[i+1]))return false;break;
        case OpPlugin:{
            if(!player||sz!=10||!read(c[i+6])||!read(c[i+7]))return false;
            std::uint64_t sid{};std::memcpy(&sid,c+i+2,8);
            if(sid!=SidLegFixIk||c[i+1]||c[i+4]||c[i+5]||c[i+8]||c[i+9])return false;
            break;}
        case Op0F:if((player&&sz!=4)||sz<3||!read(c[i+1])||!read(c[i+2]))return false;break;                        // read-only operands
        default:return false;                                                                       // allowlist only (no plugins on the wire)
        }
        i+=sz;
    }
    return i==n&&headers==1&&terms==1&&termLast&&writesSlot0;
}
// P1 side: feathers name a LOCAL feather-table index (not portable, GetFeatherBlendId takes an engine lock), so they
// become plain blends over the same slots and weight (Twelve Weeks' sender downgrade; d4 must be the literal 1).
inline unsigned DowngradeFeathers(std::uint32_t* c,std::uint32_t& n){
    unsigned changed=0;std::uint32_t i=0,o=0;
    while(i<n){const std::uint32_t sz=CmdSize(c[i]);if(!sz||i+sz>n)break;
        if(CmdOp(c[i])==nr_census::OpFeather&&sz>=6){std::memmove(c+o,c+i,24);c[o]=MakeCmd(nr_census::OpBlend,6);c[o+4]=1u;o+=6;++changed;}
        else{if(o!=i)std::memmove(c+o,c+i,sz*4ull);o+=sz;}
        i+=sz;}
    n=o;return changed;
}

// ---------------------------------------------------------------- clip table
inline std::uint32_t TableHash(const std::uint64_t* ids,std::uint32_t n){
    std::uint32_t h=0x811c9dc5u;for(std::uint32_t i=0;i<n;++i)for(unsigned b=0;b<8;++b)h=(h^static_cast<std::uint8_t>(ids[i]>>(8*b)))*0x01000193u;return h^n;
}
struct Table {std::uint32_t hash{},count{};std::uint64_t ids[MaxTable]{};};
// clips in order of first appearance; false when more than MaxTable distinct clips
inline bool BuildTable(const std::uint32_t* c,std::uint32_t n,Table& t){
    t.count=0;
    for(std::uint32_t i=0;i<n;){const auto sz=CmdSize(c[i]);if(!sz)return false;
        if(CmdOp(c[i])==nr_census::OpClip&&sz==6){std::uint64_t id{};std::memcpy(&id,c+i+2,8);bool seen=false;
            for(std::uint32_t k=0;k<t.count;++k)if(t.ids[k]==id){seen=true;break;}
            if(!seen){if(t.count>=MaxTable)return false;t.ids[t.count++]=id;}}
        i+=sz;}
    t.hash=TableHash(t.ids,t.count);return true;
}

// ---------------------------------------------------------------- payload codec
struct Writer {std::vector<std::uint8_t>& b;void Put(std::uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(8*i)));}};
struct Reader {const std::uint8_t* p;std::size_t n,at{};bool ok{true};
    std::uint64_t Get(unsigned k){if(at>n||k>n-at){ok=false;return 0;}std::uint64_t v{};for(unsigned i=0;i<k;++i)v|=std::uint64_t(p[at++])<<(8*i);return v;}};
// Appends the payload of list c (valid, translated) to out. false = not encodable (caller skips this list).
inline bool Encode(const std::uint32_t* c,std::uint32_t n,const Table& t,bool withTable,std::vector<std::uint8_t>& out,bool player=false){
    using namespace nr_census;
    if(!ListValid(c,n,player))return false;
    std::uint32_t skel=0;for(std::uint32_t i=0;i<n;){const auto sz=CmdSize(c[i]);if(CmdOp(c[i])==OpClip){skel=c[i+1];break;}i+=sz;}
    const auto index=[&](std::uint64_t id)->int{for(std::uint32_t k=0;k<t.count;++k)if(t.ids[k]==id)return static_cast<int>(k);return -1;};
    Writer w{out};w.Put(player?PlayerPayloadVersion:PayloadVersion,1);w.Put(skel,4);w.Put(t.hash,4);w.Put(t.count,1);w.Put(withTable?1:0,1);
    if(withTable)for(std::uint32_t k=0;k<t.count;++k)w.Put(t.ids[k],8);
    w.Put(n,2);const auto countAt=out.size();w.Put(0,2);std::uint32_t commands=0;
    const auto small=[](std::uint32_t v){return v<256;};
    for(std::uint32_t i=0;i<n;){const auto sz=CmdSize(c[i]),op=CmdOp(c[i]);const std::uint32_t* d=c+i;bool raw=false;
        switch(op){
        case OpPlugin:w.Put(CLegFix,1);w.Put(d[6],1);w.Put(d[7],1);break;
        case OpFeather:
            if(!player){raw=true;break;}
            w.Put(CFeather,1);for(unsigned j=1;j<=4;++j)w.Put(d[j],1);
            w.Put(d[5],4);w.Put(d[10],4);w.Put(d[11],4);break;
        case Op0F:
            if(!player){raw=true;break;}
            w.Put(CSlotMask,1);w.Put(d[1],1);w.Put(d[2],1);w.Put(d[3],4);break;
        case OpHeader:w.Put(CHeader,1);w.Put(d[1],1);break;
        case OpTerm:w.Put(CTerm,1);w.Put(d[1],4);break;
        case OpClip:{std::uint64_t id{};std::memcpy(&id,d+2,8);const int k=index(id);if(k<0||!small(d[4])){raw=true;break;}
            if(d[1]==skel){w.Put(CClip,1);w.Put(static_cast<std::uint32_t>(k),1);w.Put(d[4],1);w.Put(d[5],4);}
            else{w.Put(CClipSkel,1);w.Put(static_cast<std::uint32_t>(k),1);w.Put(d[4],1);w.Put(d[5],4);w.Put(d[1],4);}break;}
        case OpBlend:{if(!small(d[1])||!small(d[2])||!small(d[3])){raw=true;break;}
            const std::uint32_t one=0x3f800000u,zero=0u;
            if(d[4]==1&&d[5]==one){w.Put(CBlend1,1);}else if(d[4]==1&&d[5]==zero){w.Put(CBlend0,1);}
            else if(d[4]==1){w.Put(CBlendW,1);}else{w.Put(CBlendX,1);}
            w.Put(d[1],1);w.Put(d[2],1);w.Put(d[3],1);
            if(d[4]==1&&d[5]!=one&&d[5]!=zero)w.Put(d[5],4);else if(d[4]!=1){w.Put(d[4],4);w.Put(d[5],4);}break;}
        case OpEmpty:case OpFlip:case OpMirror:if(!small(d[1])){raw=true;break;}w.Put(op==OpEmpty?CEmpty:op==OpFlip?CFlip:CMirror,1);w.Put(d[1],1);break;
        default:raw=true;
        }
        if(raw){if(player||sz>255)return false;w.Put(CRaw,1);w.Put(sz,1);for(std::uint32_t k=0;k<sz;++k)w.Put(d[k],4);}
        ++commands;i+=sz;}
    out[countAt]=static_cast<std::uint8_t>(commands);out[countAt+1]=static_cast<std::uint8_t>(commands>>8);return true;
}
// Decodes one payload into c (MaxDwords). table: the receiver's stored table for this enemy, replaced when the payload
// carries one. Result: 0 ok, 1 bad payload, 2 table missing (hash not known yet), 3 invalid list.
inline int Decode(const std::uint8_t* p,std::size_t size,Table& table,std::uint32_t* c,std::uint32_t& n,bool player=false){
    using namespace nr_census;
    Reader r{p,size};n=0;
    if(r.Get(1)!=(player?PlayerPayloadVersion:PayloadVersion))return 1;
    const auto skel=static_cast<std::uint32_t>(r.Get(4)),hash=static_cast<std::uint32_t>(r.Get(4)),count=static_cast<std::uint32_t>(r.Get(1));const auto flags=r.Get(1);
    if(!r.ok||count>MaxTable||flags>1)return 1;
    if(flags){Table t{};t.count=count;for(std::uint32_t k=0;k<count;++k)t.ids[k]=r.Get(8);t.hash=TableHash(t.ids,t.count);if(!r.ok||t.hash!=hash)return 1;table=t;}
    else if(table.hash!=hash||table.count!=count)return 2;
    const auto dwords=static_cast<std::uint32_t>(r.Get(2)),commands=static_cast<std::uint32_t>(r.Get(2));
    if(!r.ok||dwords>(player?PlayerMaxDwords:MaxDwords)||!commands||commands>dwords)return 1;
    const auto room=[&](std::uint32_t k){return n+k<=dwords;};
    for(std::uint32_t i=0;i<commands;++i){const auto code=r.Get(1);if(!r.ok)return 1;
        switch(code){
        case CLegFix:{
            if(!player||!room(10))return 1;auto* d=c+n;std::memset(d,0,10*sizeof(*d));
            d[0]=MakeCmd(OpPlugin,10);std::memcpy(d+2,&SidLegFixIk,8);
            d[6]=static_cast<std::uint32_t>(r.Get(1));d[7]=static_cast<std::uint32_t>(r.Get(1));n+=10;break;}
        case CFeather:{
            if(!player||!room(12))return 1;auto* d=c+n;std::memset(d,0,12*sizeof(*d));d[0]=MakeCmd(OpFeather,12);
            for(unsigned j=1;j<=4;++j)d[j]=static_cast<std::uint32_t>(r.Get(1));
            d[5]=static_cast<std::uint32_t>(r.Get(4));d[10]=static_cast<std::uint32_t>(r.Get(4));d[11]=static_cast<std::uint32_t>(r.Get(4));n+=12;break;}
        case CSlotMask:
            if(!player||!room(4))return 1;c[n++]=MakeCmd(Op0F,4);c[n++]=static_cast<std::uint32_t>(r.Get(1));
            c[n++]=static_cast<std::uint32_t>(r.Get(1));c[n++]=static_cast<std::uint32_t>(r.Get(4));break;
        case CHeader:if(!room(2))return 1;c[n++]=MakeCmd(OpHeader,2);c[n++]=static_cast<std::uint32_t>(r.Get(1));break;
        case CTerm:if(!room(2))return 1;c[n++]=MakeCmd(OpTerm,2);c[n++]=static_cast<std::uint32_t>(r.Get(4));break;
        case CClip:case CClipSkel:{if(!room(6))return 1;const auto k=static_cast<std::uint32_t>(r.Get(1)),slot=static_cast<std::uint32_t>(r.Get(1)),phase=static_cast<std::uint32_t>(r.Get(4));
            const auto own=code==CClipSkel?static_cast<std::uint32_t>(r.Get(4)):skel;if(!r.ok||k>=table.count)return 1;
            c[n++]=MakeCmd(OpClip,6);c[n++]=own;std::memcpy(c+n,&table.ids[k],8);n+=2;c[n++]=slot;c[n++]=phase;break;}
        case CBlend1:case CBlend0:case CBlendW:case CBlendX:{if(!room(6))return 1;
            const auto a=static_cast<std::uint32_t>(r.Get(1)),b=static_cast<std::uint32_t>(r.Get(1)),d=static_cast<std::uint32_t>(r.Get(1));
            std::uint32_t mode=1,weight=code==CBlend1?0x3f800000u:0u;
            if(code==CBlendW)weight=static_cast<std::uint32_t>(r.Get(4));if(code==CBlendX){mode=static_cast<std::uint32_t>(r.Get(4));weight=static_cast<std::uint32_t>(r.Get(4));}
            c[n++]=MakeCmd(OpBlend,6);c[n++]=a;c[n++]=b;c[n++]=d;c[n++]=mode;c[n++]=weight;break;}
        case CEmpty:case CFlip:case CMirror:if(!room(2))return 1;c[n++]=MakeCmd(code==CEmpty?OpEmpty:code==CFlip?OpFlip:OpMirror,2);c[n++]=static_cast<std::uint32_t>(r.Get(1));break;
        case CRaw:{if(player)return 1;const auto sz=static_cast<std::uint32_t>(r.Get(1));if(!sz||!room(sz))return 1;for(std::uint32_t k=0;k<sz;++k)c[n++]=static_cast<std::uint32_t>(r.Get(4));
            if(CmdSize(c[n-sz])!=sz)return 1;break;}
        default:return 1;
        }
        if(!r.ok)return 1;}
    if(n!=dwords||r.at!=size)return 1;
    return ListValid(c,n,player)?0:3;
}

// ---------------------------------------------------------------- interpolation
inline float F(std::uint32_t u){float f;std::memcpy(&f,&u,4);return f;}
inline std::uint32_t U(float f){std::uint32_t u;std::memcpy(&u,&f,4);return u;}
// same dwords except clip phases (d5) and blend weights (d5)
inline bool SameShape(const std::uint32_t* a,std::uint32_t na,const std::uint32_t* b,std::uint32_t nb){
    if(na!=nb)return false;
    for(std::uint32_t i=0;i<na;){const auto sz=CmdSize(a[i]),op=CmdOp(a[i]);if(!sz||i+sz>na||a[i]!=b[i])return false;
        for(std::uint32_t k=1;k<sz;++k){if(k==5&&(op==nr_census::OpClip||op==nr_census::OpBlend||op==nr_census::OpFeather))continue;if(a[i+k]!=b[i+k])return false;}
        i+=sz;}
    return true;
}
inline bool Steps(float a,float b){return std::isfinite(a)&&std::isfinite(b)&&b>=a&&b-a<=MaxPhaseStep;}
// out = a..b at t in [0,1] (shapes equal): phases and weights blended; a phase that wraps or jumps switches at t >= 0.5
inline void Lerp(const std::uint32_t* a,const std::uint32_t* b,std::uint32_t n,float t,std::uint32_t* out){
    std::memcpy(out,b,n*4ull);
    for(std::uint32_t i=0;i<n;){const auto sz=CmdSize(b[i]),op=CmdOp(b[i]);
        if(op==nr_census::OpClip){const float pa=F(a[i+5]),pb=F(b[i+5]);out[i+5]=Steps(pa,pb)?U(pa+(pb-pa)*t):(t<0.5f?a[i+5]:b[i+5]);}
        else if(op==nr_census::OpBlend||op==nr_census::OpFeather){const float wa=F(a[i+5]),wb=F(b[i+5]);out[i+5]=std::isfinite(wa)&&std::isfinite(wb)?U(wa+(wb-wa)*t):b[i+5];}
        i+=sz;}
}
// out = b advanced by dt past it, phases at the a -> b rate (shapes equal, span = b time - a time > 0)
inline void Extrapolate(const std::uint32_t* a,const std::uint32_t* b,std::uint32_t n,std::int64_t spanUs,std::int64_t dtUs,std::uint32_t* out){
    std::memcpy(out,b,n*4ull);if(spanUs<=0||dtUs<=0)return;if(dtUs>ExtrapolateUs)dtUs=ExtrapolateUs;
    const float k=static_cast<float>(dtUs)/static_cast<float>(spanUs);
    for(std::uint32_t i=0;i<n;){const auto sz=CmdSize(b[i]);
        if(CmdOp(b[i])==nr_census::OpClip){const float pa=F(a[i+5]),pb=F(b[i+5]);if(Steps(pa,pb))out[i+5]=U(pb+(pb-pa)*k);}
        i+=sz;}
}
// A second graph in the same job may only read values it initialized itself.
inline bool IndependentGraph(const std::uint32_t* d,unsigned n){
    if(n<4||d[1]>MaxPoseSlots)return false;
    std::array<bool,MaxPoseSlots> set{};
    for(unsigned i=2;i<n;){
        const auto* w=d+i;const auto sz=CmdSize(w[0]);if(!sz||sz>n-i)return false;
        switch(CmdOp(w[0])){
        case nr_census::OpClip:set[w[4]]=true;break;
        case nr_census::OpEmpty:set[w[1]]=true;break;
        case nr_census::OpBlend:case nr_census::OpFeather:
            if(!set[w[1]]||!set[w[2]])return false;set[w[3]]=true;break;
        case nr_census::OpFlip:case nr_census::OpMirror:if(!set[w[1]])return false;break;
        case nr_census::Op0F:if(!set[w[1]]||!set[w[2]])return false;break;
        case nr_census::OpPlugin:if(!set[w[6]]||!set[w[7]])return false;break;
        case nr_census::OpTerm:break;
        default:return false;
        }
        i+=sz;
    }
    return set[0];
}

// Evaluate two different portable graphs in one native job when the endpoint
// stores cannot supply both poses. Keep the original native slots for the graph
// that might read them. Only a self-contained graph can move to scratch slots.
inline unsigned ComposeBracket(const unsigned* older,unsigned oldSize,const unsigned* newer,unsigned newSize,
                               float alpha,unsigned* out,unsigned capacity){
    const unsigned size=oldSize+newSize+2; // one header, two bodies, one blend and one terminator
    if(size>capacity || older[1]+newer[1]>MaxPoseSlots)return 0;
    const bool moveOlder=IndependentGraph(older,oldSize);
    if(!moveOlder && !IndependentGraph(newer,newSize))return 0;
    const auto* moved=moveOlder?older:newer;
    const auto* original=moveOlder?newer:older;
    const unsigned movedSize=moveOlder?oldSize:newSize, originalSize=moveOlder?newSize:oldSize;
    const unsigned offset=original[1];
    out[0]=MakeCmd(nr_census::OpHeader,2);out[1]=offset+moved[1];
    std::memcpy(out+2,moved+2,(movedSize-4)*sizeof(*out));
    for(unsigned i=2;i<movedSize-2;i+=CmdSize(out[i])){
        auto* cmd=out+i;
        switch(CmdOp(*cmd)){
        case nr_census::OpClip: cmd[4]+=offset;break;
        case nr_census::OpBlend: case nr_census::OpFeather:
            cmd[1]+=offset;cmd[2]+=offset;cmd[3]+=offset;break;
        case nr_census::OpFlip: case nr_census::OpMirror: case nr_census::OpEmpty:
            cmd[1]+=offset;break;
        case nr_census::Op0F: cmd[1]+=offset;cmd[2]+=offset;break;
        case nr_census::OpPlugin: cmd[6]+=offset;cmd[7]+=offset;break;
        default:return 0;
        }
    }
    unsigned n=movedSize-2;
    std::memcpy(out+n,original+2,(originalSize-4)*sizeof(*out));n+=originalSize-4;
    // TW uses newer as A, older as B, and writes their weighted pose into zero.
    out[n++]=MakeCmd(nr_census::OpBlend,6);out[n++]=moveOlder?0:offset;out[n++]=moveOlder?offset:0;
    out[n++]=0;out[n++]=1;out[n++]=U(1.f-alpha);
    out[n++]=MakeCmd(nr_census::OpTerm,2);out[n++]=0;
    return n;
}

// A short underrun may cross a layer change while a walk or reaction clip continues.
// Only advance an unambiguous match (skeleton, clip name and output slot) with forward phase.
inline bool ContinuePhases(const std::uint32_t* previous,unsigned nPrev,const std::uint32_t* latest,unsigned nLatest,
                           std::int64_t span,std::int64_t late,std::uint32_t* out){
    std::memcpy(out,latest,nLatest*4ull);
    if(span<=0||span>150000||late<=0)return false;
    const float k=static_cast<float>((std::min)(span,(std::min<std::int64_t>)(late,33333)))/static_cast<float>(span);
    bool advanced=false;
    for(unsigned at=2;at<nLatest;at+=CmdSize(latest[at])){
        if(CmdOp(latest[at])!=nr_census::OpClip)continue;
        const std::uint32_t* match=nullptr;
        for(unsigned p=2;p<nPrev;p+=CmdSize(previous[p])){
            if(CmdOp(previous[p])!=nr_census::OpClip||std::memcmp(latest+at+1,previous+p+1,4*sizeof(std::uint32_t)))continue;
            if(match){match=nullptr;break;}match=previous+p;
        }
        if(match){
            const auto from=F(match[5]),to=F(latest[at+5]);
            if(to>from&&Steps(from,to)){out[at+5]=U(to+(to-from)*k);advanced=true;}
        }
    }
    return advanced;
}

// Return the owner-time step that can be drawn from matching, forward-moving clip layers.
// Changed graphs use the shorter continuation of their uniquely matched clips.
inline std::int64_t AdvanceGapClips(const std::uint32_t* prior,unsigned priorCount,const std::uint32_t* latest,unsigned count,
                                    std::int64_t span,std::int64_t ahead,std::uint32_t* out){
    if(span<8000||span>150000||ahead<=0)return 0;
    const bool same=SameShape(prior,priorCount,latest,count);
    const auto step=same?(std::min)(ahead,ExtrapolateUs):(std::min)(span,(std::min<std::int64_t>)(ahead,33333));
    if(same)std::memcpy(out,latest,count*sizeof(*out));
    else if(!ContinuePhases(prior,priorCount,latest,count,span,step,out))return 0;
    const float limit=120.f*static_cast<float>(step)/1000000.f;
    bool moving=false;
    for(unsigned i=2;i<count;i+=CmdSize(latest[i])){
        if(CmdOp(latest[i])!=nr_census::OpClip)continue;
        const float base=F(latest[i+5]);
        float phase=F(out[i+5]);
        if(same){
            const float previous=F(prior[i+5]);
            if(previous<0||!Steps(previous,base))continue;
            phase=base+(base-previous)*static_cast<float>(step)/static_cast<float>(span);
        }
        if(base>=0&&phase>base&&phase-base<=limit+.00001f){out[i+5]=U(phase);moving=true;}
        else out[i+5]=latest[i+5];
    }
    return moving?step:0;
}

}
