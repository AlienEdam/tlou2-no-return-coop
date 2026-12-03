#pragma once
#include "appearance_core.hpp"
#include "pose_wire.hpp"
#include "human_ground.hpp"
#include "enemy_root_clock.hpp"
#include <bitset>
#include <cstring>
#include <algorithm>
#include <vector>
#include <bit>
#include <atomic>
#include <string>
#include "../../pose_lossless.hpp"
#include "segment_transport.hpp"
#include "../native-owner-candidate-v37/motion_state.hpp"

namespace nr_enemy::segmented {
using Clock=std::uint64_t;
using Row=std::array<float,16>;
inline constexpr unsigned Slots=32, MaxSegments=8, MaxRows=1024, MaxCore=128;
inline constexpr unsigned Magic=0x5350454e, HeaderBytes=84, MacBytes=32, DatagramBytes=1200;
inline constexpr unsigned ChunkBytes=DatagramBytes-HeaderBytes-MacBytes, MaxDecodedBytes=ChunkBytes*80, MaxFrameBytes=MaxDecodedBytes+static_cast<unsigned>(nr_pose_transport::EnvelopeBytes)+transport::Envelope, MaxFragments=(MaxFrameBytes+ChunkBytes-1)/ChunkBytes;
inline constexpr Clock HoldMs=1000, PartHoldMs=500, AssemblyMs=500;
// Method6 r4: main NPC InputData producer, hooked by the enemy receiver (FNV-1a over 40 bytes).
inline constexpr std::uintptr_t NpcProducerRva=0x615e10;inline constexpr std::uint64_t NpcProducerFnv40=0x518297c8bd8aa19bULL;
struct Frame {
    nr_appearance::Key key{}; std::uint32_t sequence{}, capturedUs{};
    std::uint64_t archetype{}, look{}; nr_appearance::Geometry geometry{};
    pose::NativePose root{}; std::uint16_t mask{};
    std::array<std::uint16_t,MaxSegments> ages{};
    std::array<pose::LocalJoint,MaxCore> locals{};
    std::array<Row,MaxRows> rows{};
    // Method6 r4: host motion-match input; the copy animates natively and only the root is written.
    nr::fullpose::motion::State motion{};bool stateOnly{};
};
inline bool Layout(const nr_appearance::Geometry& g) {
    return nr_appearance::Valid(g)&&g.segments<=MaxSegments&&g.core<=MaxCore&&g.segments>1&&
        static_cast<unsigned>(g.layout[g.segments-1][0])+g.layout[g.segments-1][1]<=MaxRows;
}
inline unsigned Required(const nr_appearance::Geometry& g) {
    unsigned mask=1;
    for(unsigned i=1;i<g.segments;++i)if(g.layout[i][2])mask|=1u<<i;
    // These measured infected rigs advertise animation in their optional jobs
    // even when the engine does not schedule them. The r5 capture produced
    // only 0/1/4 for both rigs: requiring 3 suppressed every outgoing pose.
    // Optional rows still travel when captured in this exact animation cycle;
    // neither sender nor receiver borrows them from a previous frame.
    if(g.segments==7&&(g.count==179||g.count==181)&&g.layout[2][1]==50&&g.layout[2][2]==50)mask&=~4u;
    if(g.segments==7&&(g.count==179||g.count==181)&&g.layout[3][1]==97&&g.layout[3][2]==95)mask&=~8u;
    return mask;
}
inline bool Floats(const float* p,unsigned count,float limit=1000000) {
    // Positive IEEE-754 magnitudes sort as integers. This rejects infinity and
    // NaN too, without slow floating-point comparisons on subnormal joints.
    const auto bound=std::bit_cast<std::uint32_t>(limit);
    for(unsigned i=0;i<count;++i)if((std::bit_cast<std::uint32_t>(p[i])&0x7fffffffu)>bound)return false;
    return true;
}
static_assert(std::endian::native==std::endian::little&&sizeof(float)==4&&
    sizeof(pose::LocalJoint)==48&&sizeof(Row)==64);
inline void PutBlock(pose::Out& out,const void* data,std::size_t size){
    const auto at=out.bytes.size();out.bytes.resize(at+size);std::memcpy(out.bytes.data()+at,data,size);
}
inline bool GetBlock(pose::In& in,void* data,std::size_t size){
    if(!in.ok||in.at>in.bytes.size()||size>in.bytes.size()-in.at){in.ok=false;return false;}
    std::memcpy(data,in.bytes.data()+in.at,size);in.at+=size;return true;
}
inline bool Valid(const Frame& f) {
    if(f.stateOnly)return f.key&&f.sequence&&nr_appearance::Supported(f.archetype)&&f.look&&Layout(f.geometry)&&pose::Finite(f.root)&&
        f.mask==0&&(f.motion.flags&nr::fullpose::motion::Present)&&nr::fullpose::motion::Valid(f.motion);
    if(f.motion.flags)return false;
    if(!f.key||!f.sequence||!nr_appearance::Supported(f.archetype)||!f.look||!Layout(f.geometry)||!pose::Finite(f.root)||
       (f.mask>>f.geometry.segments)||(f.mask&Required(f.geometry))!=Required(f.geometry))return false;
    for(unsigned i=0;i<f.geometry.core;++i) {
        const auto& l=f.locals[i];
        if(!Floats(l.scale.data(),4)||!Floats(l.rotation.data(),4)||!Floats(l.position.data(),4))return false;
    }
    for(unsigned s=0;s<f.geometry.segments;++s)if(f.mask&(1u<<s)) {
        if(f.ages[s]>PartHoldMs)return false;
        const auto& l=f.geometry.layout[s];
        for(unsigned j=l[0];j<static_cast<unsigned>(l[0])+l[1];++j)if(!Floats(f.rows[j].data(),16))return false;
    }
    return true;
}
inline std::vector<std::uint8_t> Encode(const Frame& f) {
    if(!Valid(f))return {};
    pose::Out o;o.bytes.reserve(65536);
    const auto& g=f.geometry;
    o.Put(f.archetype,8);o.Put(f.look,8);o.Put(g.topology,8);o.Put(g.segmentsHash,8);
    o.Put(g.skeleton,4);o.Put(g.count,2);o.Put(g.core,2);o.Put(g.segments,1);o.Put(f.mask,2);o.Put(f.capturedUs,4);
    for(unsigned s=0;s<g.segments;++s){for(auto v:g.layout[s])o.Put(v,2);o.Put(f.ages[s],2);}
    PutBlock(o,f.root.position.data(),16);PutBlock(o,f.root.rotation.data(),16);
    if(f.stateOnly){const auto& m=f.motion;o.Put(nr::fullpose::motion::Tag,4);o.Put(m.flags,4);
        PutBlock(o,m.desired.data(),16);PutBlock(o,m.facing.data(),16);PutBlock(o,&m.speedScale,4);PutBlock(o,&m.camera,4);
        o.Put(m.motionSet,8);o.Put(m.context,8);o.Put(m.ageMs,2);o.Put(0,2);return o.bytes;}
    PutBlock(o,f.locals.data(),g.core*sizeof(pose::LocalJoint));
    for(unsigned s=0;s<g.segments;++s)if(f.mask&(1u<<s))
        PutBlock(o,f.rows.data()+g.layout[s][0],g.layout[s][1]*sizeof(Row));
    if(o.bytes.size()>MaxDecodedBytes)return {};
    return o.bytes;
}
inline bool Decode(std::span<const std::uint8_t> bytes,Frame& f) {
    pose::In in{bytes};auto& g=f.geometry;g={};
    f.archetype=in.Get(8);f.look=in.Get(8);g.topology=in.Get(8);g.segmentsHash=in.Get(8);
    g.skeleton=static_cast<std::uint32_t>(in.Get(4));g.count=static_cast<std::uint32_t>(in.Get(2));g.core=static_cast<std::uint16_t>(in.Get(2));
    g.segments=static_cast<std::uint8_t>(in.Get(1));g.valid=1;f.mask=static_cast<std::uint16_t>(in.Get(2));f.capturedUs=static_cast<std::uint32_t>(in.Get(4));
    if(!g.segments||g.segments>MaxSegments)return false;
    for(unsigned s=0;s<g.segments;++s){for(auto& v:g.layout[s])v=static_cast<std::uint16_t>(in.Get(2));f.ages[s]=static_cast<std::uint16_t>(in.Get(2));}
    if(!in.ok||!Layout(g)||(f.mask>>g.segments))return false;
    f.motion={};f.stateOnly=false;
    if(!GetBlock(in,f.root.position.data(),16)||!GetBlock(in,f.root.rotation.data(),16))return false;
    if(f.mask==0){auto& m=f.motion;if(in.Get(4)!=nr::fullpose::motion::Tag)return false;m.flags=static_cast<std::uint32_t>(in.Get(4));
        if(!GetBlock(in,m.desired.data(),16)||!GetBlock(in,m.facing.data(),16)||!GetBlock(in,&m.speedScale,4)||!GetBlock(in,&m.camera,4))return false;
        m.motionSet=in.Get(8);m.context=in.Get(8);m.ageMs=static_cast<std::uint16_t>(in.Get(2));if(in.Get(2)!=0)return false;
        f.stateOnly=true;return in.ok&&in.at==bytes.size()&&Valid(f);}
    if(!GetBlock(in,f.locals.data(),g.core*sizeof(pose::LocalJoint)))return false;
    for(unsigned s=0;s<g.segments;++s)if(f.mask&(1u<<s))
        if(!GetBlock(in,f.rows.data()+g.layout[s][0],g.layout[s][1]*sizeof(Row)))return false;
    return in.ok&&in.at==bytes.size()&&Valid(f);
}
// ---- Method6 r9: per-enemy state stream (root + motion-match input + mode), batched at 30 Hz,
// independent of skeleton copy-out cycles. Datagram: header 66 bytes, records 107 bytes, MAC 32.
inline constexpr unsigned StateMagic=0x5453454e; // "NEST"
inline constexpr unsigned StateHeaderBytes=66,StateRecordBytes=109,StateMaxRecords=10;
enum : std::uint8_t {StateLocomotion=1,StateFacing=4};
#pragma warning(push)
#pragma warning(disable:4324) // aligned NativePose members (same as the project's other pose structs)
struct StateRecord {std::uint64_t spawner{};std::uint16_t occurrence{};std::uint32_t sequence{},capturedUs{};std::uint8_t flags{};
    pose::NativePose root{};nr::fullpose::motion::State motion{};std::int16_t clearance{ground::Unknown};};
static_assert(StateHeaderBytes+StateRecordBytes*StateMaxRecords+MacBytes<=DatagramBytes);
struct StateHeader {nr_appearance::Context context{};std::uint32_t datagram{};std::uint8_t count{};};
inline bool IsStateDatagram(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='E'&&w[2]=='S'&&w[3]=='T';}
inline bool ValidRecord(const StateRecord& r){
    namespace m6=nr::fullpose::motion;
    if(r.clearance!=ground::Unknown&&!ground::Valid(r.clearance))return false;
    if(!r.spawner||!r.sequence||(r.flags&~(StateLocomotion|StateFacing))||!pose::Finite(r.root))return false;
    if(r.flags&StateLocomotion)return (r.motion.flags&m6::Present)&&m6::Valid(r.motion)&&(((r.flags&StateFacing)!=0)==((r.motion.flags&m6::FacingValid)!=0));
    return !(r.flags&StateFacing)&&r.motion==m6::State{};
}
inline std::vector<std::uint8_t> EncodeState(const StateHeader& h,std::span<const StateRecord> records){
    if(!h.count||h.count!=records.size()||h.count>StateMaxRecords||!h.context||!h.datagram)return {};
    pose::Out o;o.bytes.reserve(StateHeaderBytes+StateMaxRecords*StateRecordBytes);const auto& c=h.context;const auto& s=c.scene;
    o.Put(StateMagic,4);o.Put(2,1);o.Put(h.count,1);o.Put(c.hostBoot,8);o.Put(c.joinBoot,8);o.Put(c.run,4);o.Put(c.encounter,4);
    o.Put(s.world,8);o.Put(s.node,8);o.Put(s.subnode,8);o.Put(s.seed,4);o.Put(s.mode,4);o.Put(h.datagram,4);
    for(const auto& r:records){if(!ValidRecord(r))return {};
        o.Put(r.spawner,8);o.Put(r.occurrence,2);o.Put(r.sequence,4);o.Put(r.capturedUs,4);o.Put(r.flags,1);
        PutBlock(o,r.root.position.data(),16);PutBlock(o,r.root.rotation.data(),16);
        PutBlock(o,r.motion.desired.data(),16);PutBlock(o,r.motion.facing.data(),16);PutBlock(o,&r.motion.speedScale,4);PutBlock(o,&r.motion.camera,4);
        o.Put(r.motion.motionSet,8);o.Put(r.motion.context,8);o.Put(static_cast<std::uint16_t>(r.clearance),2);}
    return o.bytes;
}
inline bool DecodeState(std::span<const std::uint8_t> b,StateHeader& h,std::array<StateRecord,StateMaxRecords>& out,unsigned& n){
    namespace m6=nr::fullpose::motion;n=0;
    pose::In in{b};if(b.size()<StateHeaderBytes||in.Get(4)!=StateMagic||in.Get(1)!=2)return false;
    const auto count=static_cast<unsigned>(in.Get(1));
    if(!count||count>StateMaxRecords||b.size()!=StateHeaderBytes+count*StateRecordBytes)return false;
    auto& c=h.context;auto& s=c.scene;c.hostBoot=in.Get(8);c.joinBoot=in.Get(8);c.run=static_cast<std::uint32_t>(in.Get(4));c.encounter=static_cast<std::uint32_t>(in.Get(4));
    s.world=in.Get(8);s.node=in.Get(8);s.subnode=in.Get(8);s.seed=static_cast<std::uint32_t>(in.Get(4));s.mode=static_cast<std::uint32_t>(in.Get(4));
    h.datagram=static_cast<std::uint32_t>(in.Get(4));h.count=static_cast<std::uint8_t>(count);
    if(!in.ok||!c||!h.datagram)return false;
    for(unsigned i=0;i<count;++i){auto& r=out[i];r={};
        r.spawner=in.Get(8);r.occurrence=static_cast<std::uint16_t>(in.Get(2));r.sequence=static_cast<std::uint32_t>(in.Get(4));
        r.capturedUs=static_cast<std::uint32_t>(in.Get(4));r.flags=static_cast<std::uint8_t>(in.Get(1));
        if(!GetBlock(in,r.root.position.data(),16)||!GetBlock(in,r.root.rotation.data(),16))return false;
        m6::State m{};
        if(!GetBlock(in,m.desired.data(),16)||!GetBlock(in,m.facing.data(),16)||!GetBlock(in,&m.speedScale,4)||!GetBlock(in,&m.camera,4))return false;
        m.motionSet=in.Get(8);m.context=in.Get(8);r.clearance=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(in.Get(2)));
        if(r.flags&StateLocomotion){m.flags=m6::Present|((r.flags&StateFacing)?static_cast<std::uint32_t>(m6::FacingValid):0u);r.motion=m;}
        else if(!(m==m6::State{}))return false;
        if(!in.ok||!ValidRecord(r))return false;
    }
    n=count;return in.ok&&in.at==b.size();
}
// ---- Method6 r11: enemy action commands. A host original's state-layer request (kind, layer SID,
// state/transition SID, 0x120-byte FadeToStateParams) replayed on the copy. "NECM" datagram:
// 66-byte header (as NEST), up to 3 records of 324 bytes, MAC 32. Each command is sent in three
// consecutive sends; the client applies strictly increasing sequences only.
inline constexpr unsigned CommandMagic=0x4d43454e; // "NECM"
inline constexpr unsigned CommandHeaderBytes=66,CommandParamsBytes=0x120,CommandRecordBytes=36+CommandParamsBytes,CommandMaxRecords=3,CommandSends=3;
enum : std::uint8_t {CommandHasParams=1,CommandLoco=2};
enum : std::uint8_t {CommandTransition=2,CommandFade=4};
struct CommandRecord {std::uint64_t spawner{};std::uint16_t occurrence{};std::uint32_t sequence{},capturedUs{};std::uint8_t kind{},flags{};
    std::uint64_t layer{},sid{};std::array<std::uint8_t,CommandParamsBytes> params{};};
inline bool IsCommandDatagram(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='E'&&w[2]=='C'&&w[3]=='M';}
// Motion matching (ApplyBestSample) and the NPC locomotion controller; every other caller is an action.
inline bool LocoCaller(std::uint32_t rva){return rva==0x1f7638e||rva==0x614ef8;}
// r17: melee (CharacterMeleeControl 0xe2efab, melee "end"/"end-no-fight" transitions) and AnimAction (0x1609000..0x160b000)
// states take their clip from a controller the copy does not run; replaying them shows the bind pose. Melee travels as events.
inline bool ControllerCaller(std::uint32_t rva){return rva==0xe2efab||rva==0xe9a67b||rva==0xe9c30a||(rva>=0x1609000&&rva<0x160b000);}
// Parameters may travel only if no qword field can be a process-local pointer. r12: only the fields
// the copy constructor moves as qwords (BoundFrame +0x00..+0x48, +0xb0..+0xd8) are checked; the rest
// are vec4/dword/byte fields, and +0x119..+0x11f is uninitialised padding (r11 false positives).
inline constexpr unsigned CommandPaddingAt=0x119;
inline std::uintptr_t CommandQwordAt(unsigned i){return i<10?i*8u:0xb0u+(i-10)*8u;}
template<class IsPointer> bool PortableParams(const std::uint8_t* p,IsPointer&& isPointer){
    for(unsigned i=0;i<16;++i){std::uint64_t v{};std::memcpy(&v,p+CommandQwordAt(i),8);if(v&&isPointer(v))return false;}
    return true;
}
inline void ClearPadding(std::array<std::uint8_t,CommandParamsBytes>& p){for(unsigned i=CommandPaddingAt;i<CommandParamsBytes;++i)p[i]=0;}
inline bool ValidCommand(const CommandRecord& r){
    if(!r.spawner||!r.sequence||(r.kind!=CommandTransition&&r.kind!=CommandFade)||(r.flags&~(CommandHasParams|CommandLoco))||!r.layer||!r.sid)return false;
    if(r.kind==CommandFade&&!(r.flags&CommandHasParams))return false;
    if(!(r.flags&CommandHasParams))for(const auto b:r.params)if(b)return false;
    return true;
}
inline std::vector<std::uint8_t> EncodeCommands(const StateHeader& h,std::span<const CommandRecord> records){
    if(!h.count||h.count!=records.size()||h.count>CommandMaxRecords||!h.context||!h.datagram)return {};
    pose::Out o;o.bytes.reserve(CommandHeaderBytes+CommandMaxRecords*CommandRecordBytes);const auto& c=h.context;const auto& s=c.scene;
    o.Put(CommandMagic,4);o.Put(1,1);o.Put(h.count,1);o.Put(c.hostBoot,8);o.Put(c.joinBoot,8);o.Put(c.run,4);o.Put(c.encounter,4);
    o.Put(s.world,8);o.Put(s.node,8);o.Put(s.subnode,8);o.Put(s.seed,4);o.Put(s.mode,4);o.Put(h.datagram,4);
    for(const auto& r:records){if(!ValidCommand(r))return {};
        o.Put(r.spawner,8);o.Put(r.occurrence,2);o.Put(r.sequence,4);o.Put(r.capturedUs,4);o.Put(r.kind,1);o.Put(r.flags,1);
        o.Put(r.layer,8);o.Put(r.sid,8);PutBlock(o,r.params.data(),r.params.size());}
    return o.bytes;
}
inline bool DecodeCommands(std::span<const std::uint8_t> b,StateHeader& h,std::array<CommandRecord,CommandMaxRecords>& out,unsigned& n){
    n=0;pose::In in{b};if(b.size()<CommandHeaderBytes||in.Get(4)!=CommandMagic||in.Get(1)!=1)return false;
    const auto count=static_cast<unsigned>(in.Get(1));
    if(!count||count>CommandMaxRecords||b.size()!=CommandHeaderBytes+count*CommandRecordBytes)return false;
    auto& c=h.context;auto& s=c.scene;c.hostBoot=in.Get(8);c.joinBoot=in.Get(8);c.run=static_cast<std::uint32_t>(in.Get(4));c.encounter=static_cast<std::uint32_t>(in.Get(4));
    s.world=in.Get(8);s.node=in.Get(8);s.subnode=in.Get(8);s.seed=static_cast<std::uint32_t>(in.Get(4));s.mode=static_cast<std::uint32_t>(in.Get(4));
    h.datagram=static_cast<std::uint32_t>(in.Get(4));h.count=static_cast<std::uint8_t>(count);
    if(!in.ok||!c||!h.datagram)return false;
    for(unsigned i=0;i<count;++i){auto& r=out[i];r={};
        r.spawner=in.Get(8);r.occurrence=static_cast<std::uint16_t>(in.Get(2));r.sequence=static_cast<std::uint32_t>(in.Get(4));
        r.capturedUs=static_cast<std::uint32_t>(in.Get(4));r.kind=static_cast<std::uint8_t>(in.Get(1));r.flags=static_cast<std::uint8_t>(in.Get(1));
        r.layer=in.Get(8);r.sid=in.Get(8);
        if(!GetBlock(in,r.params.data(),r.params.size())||!in.ok||!ValidCommand(r))return false;
    }
    n=count;return in.ok&&in.at==b.size();
}
// Per-copy order: accept strictly increasing sequences (repeats and late arrivals are dropped).
class CommandWindow {std::uint32_t high_{};public:
    void Reset(){high_=0;}
    bool Accept(std::uint32_t s){if(!s||s<=high_)return false;high_=s;return true;}
    std::uint32_t High()const{return high_;}
};
// r13: the copy owns its hit-reaction layer (local prediction of P2's hits). A host command for that
// layer is skipped when the copy itself requested the same state shortly before (the host's echo).
inline constexpr std::uint64_t PredictLayerSid=0xafc72554d0f6393dULL;
struct PredictedEcho {
    struct Own {std::uint64_t sid{},at{};};std::array<Own,4> own{};unsigned next{};
    static constexpr std::uint64_t WindowMs=400;
    void Note(std::uint64_t sid,std::uint64_t now){own[next++%own.size()]={sid,now};}
    bool Echo(std::uint64_t sid,std::uint64_t now)const{return EchoWithin(sid,now,WindowMs);}
    bool EchoWithin(std::uint64_t sid,std::uint64_t now,std::uint64_t window)const{for(const auto& o:own)if(o.sid==sid&&o.at&&now>=o.at&&now-o.at<=window)return true;return false;}
};
// r14: the copy's own base-layer actions (P2's melee on it, its death from replicated health) play
// locally. For LocalActionMs after the last one, host base-layer commands are skipped and the stream
// does not hold the copy's root; afterwards the root blends back to the stream over LocalBlendMs.
// An own action equal to a host command applied within DuplicateMs is the same event and is refused.
inline constexpr std::uint64_t LocalActionMs=1500,LocalBlendMs=400,DuplicateMs=1000;
inline bool LocalActive(std::uint64_t until,std::uint64_t now){return until&&now<until;}
inline float LocalBlend(std::uint64_t until,std::uint64_t now){
    if(!until||now<until)return 0.0f;const auto d=now-until;return d>=LocalBlendMs?1.0f:static_cast<float>(d)/static_cast<float>(LocalBlendMs);}
// r48: a copy that starts following P1's stream again closes the gap by a decaying offset (segmented_pose.hpp Follow):
// RejoinMs for a gap of d metres (about RejoinSpeed m/s, 250-600 ms) and the share of the offset left after `elapsed` ms
// (smoothstep: no jump at either end). The r14 LocalBlend above stays for its fixture checks; the root no longer uses it.
inline constexpr std::uint64_t RejoinGapMs=100;inline constexpr float RejoinMinM=0.5f,RejoinMaxM=6.f,RejoinSpeed=8.f;
inline std::uint64_t RejoinMs(float d){return static_cast<std::uint64_t>((std::clamp)(d/RejoinSpeed*1000.f,250.f,600.f));}
inline float RejoinLeft(std::uint64_t elapsed,std::uint64_t duration){
    if(!duration||elapsed>=duration)return 0.f;const float t=static_cast<float>(elapsed)/static_cast<float>(duration);return 1.f-t*t*(3.f-2.f*t);}
// Client replay state for one copy: action commands start it; a loco command ends it.
struct ReplayPolicy {
    bool active{};std::uint64_t at{};
    static constexpr std::uint64_t LocoTimeoutMs=1000,ActionTimeoutMs=2500;
    // true: apply the command. A loco command is applied only to end an active replay.
    bool Admit(bool loco,std::uint64_t now){if(loco){if(!active)return false;active=false;return true;}active=true;at=now;return true;}
    // The copy's own request: refuse every action; refuse loco while a replay is active.
    bool RefuseOwn(bool loco)const{return !loco||active;}
    // Missed loco command: the stream has been in locomotion for a while after the action began.
    // r17: also after ActionTimeoutMs without a new action (an idle host enemy issues no loco request).
    bool Expire(bool streamLocomotion,std::uint64_t now){if(active&&now>=at&&((streamLocomotion&&now-at>LocoTimeoutMs)||now-at>ActionTimeoutMs)){active=false;return true;}return false;}
};
// ---- Method6 r16: interaction events between the PCs ("NEIA"). r16 sends P2's paired melee moves
// (client -> host): {kind, sequence, move name SID, enemy spawner/occurrence, reason}. 66-byte header
// (as NEST), up to 8 records of 31 bytes, MAC 32; each event is sent three times, applied once.
inline constexpr unsigned InteractionMagic=0x4149454e; // "NEIA"
inline constexpr unsigned InteractionHeaderBytes=66,InteractionRecordBytes=31,InteractionMaxRecords=8;
// r17: host -> client enemy melee (reason = defender: 0 none, 1 P1, 2 P2) and combat state (reason 1/0).
enum : std::uint8_t {InteractionMeleeStart=1,InteractionMeleeChange=2,InteractionEnemyMelee=3,InteractionDeath=4,InteractionCombat=5,
    InteractionEnemyGrab=6}; // r31: client -> host, a grab stage of that enemy on the client's player (the client owns it)
struct InteractionRecord {std::uint8_t kind{};std::uint32_t sequence{};std::uint64_t name{},spawner{};std::uint16_t occurrence{};std::uint64_t reason{};
    bool operator==(const InteractionRecord&)const=default;};
inline bool IsInteractionDatagram(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='E'&&w[2]=='I'&&w[3]=='A';}
inline bool ValidInteraction(const InteractionRecord& r){
    if(!r.sequence||!r.spawner)return false;
    if(r.kind==InteractionMeleeStart||r.kind==InteractionMeleeChange||r.kind==InteractionEnemyMelee||r.kind==InteractionEnemyGrab)return r.name!=0;
    if(r.kind==InteractionCombat)return r.reason<=1;
    return r.kind==InteractionDeath;
}
inline std::vector<std::uint8_t> EncodeInteractions(const StateHeader& h,std::span<const InteractionRecord> records){
    if(!h.count||h.count!=records.size()||h.count>InteractionMaxRecords||!h.context||!h.datagram)return {};
    pose::Out o;o.bytes.reserve(InteractionHeaderBytes+InteractionMaxRecords*InteractionRecordBytes);const auto& c=h.context;const auto& s=c.scene;
    o.Put(InteractionMagic,4);o.Put(1,1);o.Put(h.count,1);o.Put(c.hostBoot,8);o.Put(c.joinBoot,8);o.Put(c.run,4);o.Put(c.encounter,4);
    o.Put(s.world,8);o.Put(s.node,8);o.Put(s.subnode,8);o.Put(s.seed,4);o.Put(s.mode,4);o.Put(h.datagram,4);
    for(const auto& r:records){if(!ValidInteraction(r))return {};
        o.Put(r.kind,1);o.Put(r.sequence,4);o.Put(r.name,8);o.Put(r.spawner,8);o.Put(r.occurrence,2);o.Put(r.reason,8);}
    return o.bytes;
}
inline bool DecodeInteractions(std::span<const std::uint8_t> b,StateHeader& h,std::array<InteractionRecord,InteractionMaxRecords>& out,unsigned& n){
    n=0;pose::In in{b};if(b.size()<InteractionHeaderBytes||in.Get(4)!=InteractionMagic||in.Get(1)!=1)return false;
    const auto count=static_cast<unsigned>(in.Get(1));
    if(!count||count>InteractionMaxRecords||b.size()!=InteractionHeaderBytes+count*InteractionRecordBytes)return false;
    auto& c=h.context;auto& s=c.scene;c.hostBoot=in.Get(8);c.joinBoot=in.Get(8);c.run=static_cast<std::uint32_t>(in.Get(4));c.encounter=static_cast<std::uint32_t>(in.Get(4));
    s.world=in.Get(8);s.node=in.Get(8);s.subnode=in.Get(8);s.seed=static_cast<std::uint32_t>(in.Get(4));s.mode=static_cast<std::uint32_t>(in.Get(4));
    h.datagram=static_cast<std::uint32_t>(in.Get(4));h.count=static_cast<std::uint8_t>(count);
    if(!in.ok||!c||!h.datagram)return false;
    for(unsigned i=0;i<count;++i){auto& r=out[i];r={};
        r.kind=static_cast<std::uint8_t>(in.Get(1));r.sequence=static_cast<std::uint32_t>(in.Get(4));r.name=in.Get(8);r.spawner=in.Get(8);
        r.occurrence=static_cast<std::uint16_t>(in.Get(2));r.reason=in.Get(8);
        if(!in.ok||!ValidInteraction(r))return false;}
    n=count;return in.ok&&in.at==b.size();
}
// Client timeline for one copy: unwrapped host capture time, arrival-jitter buffer (50-150 ms).
struct StreamSample {std::int64_t time{};pose::NativePose root{};nr::fullpose::motion::State motion{};bool locomotion{};std::int16_t clearance{ground::Unknown};};
// Position shown during a render-only gap, kept apart from the authoritative network samples.
struct GapRootBlend {
    std::uint64_t binding{},stream{};std::uintptr_t actor{};Clock at{};
    pose::NativePose shown{},start{};bool recovering{};
    void Apply(std::uintptr_t body,std::uint64_t generation,std::uint64_t revision,Clock now,float progress,pose::NativePose& target){
        const bool same=at&&now>=at&&now-at<=250&&actor==body&&binding==generation&&stream==revision;
        if(progress<1.f&&same){
            if(!recovering)start=shown;
            float distance{};for(unsigned i=0;i<3;++i){const auto d=target.position[i]-start.position[i];distance+=d*d;}
            if(distance<2.25f){target=pose::BlendPose(start,target,progress);recovering=true;}
            else{start=target;recovering=false;}
        }else recovering=false;
        actor=body;binding=generation;stream=revision;at=now;shown=target;
    }
};
class Stream {
    std::array<StreamSample,16> s_{};unsigned count_{},next_{};std::uint32_t lastSeq_{},lastCapture_{};std::int64_t captured_{};
    struct Arrival {Clock at{};std::int64_t offset{};};std::array<Arrival,32> arrivals_{};unsigned arrivalNext_{};
    std::int64_t fastest_{},bufferUs_{};
    const StreamSample& At(unsigned i)const{return s_[(next_+static_cast<unsigned>(s_.size())-count_+i)%s_.size()];}
public:
    std::uint64_t resets{},repeatedCaptures{};
    static constexpr std::int64_t MinBufferUs=50000,MaxBufferUs=150000,HoldUs=RootClock::HoldUs;
    unsigned BufferMs()const{return static_cast<unsigned>(bufferUs_/1000);}
    unsigned Count()const{return count_;}
    bool FreshCapture(Clock now,Clock age)const{
        if(!count_)return false;
        const auto last=arrivals_[(arrivalNext_-1)%arrivals_.size()].at;
        return last&&now>=last&&now-last<=age;
    }
    // r44 replay: the playback time Evaluate uses is local now + PlayOffsetUs(); Unwrap puts a P1 capture time (u32 us) on
    // the same timeline, so a replayed pose and its root play at the same moment.
    std::int64_t PlayOffsetUs()const{return -(fastest_+bufferUs_);}
    RootClock PlaybackClock()const{
        return count_?RootClock{At(0).time,At(count_-1).time,PlayOffsetUs()}:RootClock{};
    }
    // diagnostics kit: where playback stands at nowUs: 0 no samples, 1 before the oldest, 2 between two samples, 3 past the
    // newest (the copy holds the last root: a late packet), 4 past it by more than HoldUs (stale: Evaluate fails).
    std::uint8_t PhaseAt(std::uint64_t nowUs)const{
        if(!count_)return 0;const std::int64_t target=static_cast<std::int64_t>(nowUs)-(fastest_+bufferUs_);
        if(target<=At(0).time)return 1;const auto& last=At(count_-1);if(target<last.time)return 2;return target-last.time>HoldUs?4:3;}
    bool Unwrap(std::uint32_t us,std::int64_t& t)const{if(!count_)return false;t=captured_+static_cast<std::int32_t>(us-lastCapture_);return true;}
    bool Push(const StateRecord& r,Clock nowMs,std::uint64_t nowUs){
        if(!r.sequence||(lastSeq_&&static_cast<std::int32_t>(r.sequence-lastSeq_)<=0))return false;
        const auto step=static_cast<std::int32_t>(r.capturedUs-lastCapture_);
        // The host can send the same captured transform in several newer packets. Keep its
        // original arrival and interpolation history; the newer packet may update its motion mode.
        if(count_&&!step){
            auto& sample=s_[(next_+static_cast<unsigned>(s_.size())-1)%s_.size()];
            sample.root=r.root;sample.motion=r.motion;sample.locomotion=(r.flags&StateLocomotion)!=0;sample.clearance=r.clearance;
            lastSeq_=r.sequence;++repeatedCaptures;return true;
        }
        if(count_&&(step<0||step>2000000)){const auto kept=resets+1,repeats=repeatedCaptures;*this=Stream{};resets=kept;repeatedCaptures=repeats;}
        captured_=count_?captured_+step:static_cast<std::int64_t>(r.capturedUs)+(1LL<<32);
        lastCapture_=r.capturedUs;lastSeq_=r.sequence;
        auto& x=s_[next_];x.time=captured_;x.root=r.root;x.motion=r.motion;x.clearance=r.clearance;x.locomotion=(r.flags&StateLocomotion)!=0;
        next_=(next_+1)%static_cast<unsigned>(s_.size());count_=(std::min)(count_+1,static_cast<unsigned>(s_.size()));
        arrivals_[arrivalNext_++%arrivals_.size()]={nowMs,static_cast<std::int64_t>(nowUs)-captured_};
        std::int64_t fastest=INT64_MAX;for(const auto& a:arrivals_)if(a.at&&nowMs>=a.at&&nowMs-a.at<=2000)fastest=(std::min)(fastest,a.offset);
        std::array<std::int64_t,32> jitter{};unsigned n{};
        for(const auto& a:arrivals_)if(a.at&&nowMs>=a.at&&nowMs-a.at<=2000&&a.offset-fastest<=200000)jitter[n++]=a.offset-fastest;
        std::sort(jitter.begin(),jitter.begin()+n);
        fastest_=fastest;const auto p90=n?jitter[(n-1)*9/10]:0;
        if(everyFrame.load(std::memory_order_relaxed)){const auto interval=MedianIntervalUs(); // r68
            bufferUs_=std::clamp<std::int64_t>(p90+(interval?(std::min)(interval+EveryFrameMarginUs,std::int64_t{40000}):40000),EveryFrameMinBufferUs,MaxBufferUs);}
        else bufferUs_=std::clamp<std::int64_t>(p90+40000,MinBufferUs,MaxBufferUs);
        return true;
    }
    // r68 EnemySendEveryFrame (both PCs): one sample per P1 frame, received as it arrives (r9-r67: 30 Hz samples read every
    // 20 ms, buffer p90 jitter + 40 ms within 50-150 ms; r67 play p50 64 ms). The margin over the measured jitter is one median
    // sample interval + 8 ms (at most the old 40 ms), at least 25 ms in all (r66 players: newest - 25 ms like Twelve Weeks).
    inline static std::atomic<bool> everyFrame{};
    static constexpr std::int64_t EveryFrameMinBufferUs=25000,EveryFrameMarginUs=8000;
    std::int64_t MedianIntervalUs()const{
        std::array<std::int64_t,16> d{};unsigned k{};
        for(unsigned i=1;i<count_&&k<d.size();++i){const auto x=At(i).time-At(i-1).time;if(x>0&&x<=200000)d[k++]=x;}
        if(!k)return 0;std::sort(d.begin(),d.begin()+k);return d[k/2];
    }
    bool Evaluate(std::uint64_t nowUs,pose::NativePose& root,nr::fullpose::motion::State& motion,bool& locomotion,std::int16_t* clearance=nullptr)const{
        return EvaluateAt(PlaybackClock().Presented(nowUs),root,motion,locomotion,clearance);
    }
    // Only the visible copy can advance beyond the last measured root. Stay on the last known floor and
    // require three stable locomotion samples. A turn, attack, vertical move or teleport keeps its host endpoint.
    bool EvaluateVisualAt(std::int64_t target,pose::NativePose& root,nr::fullpose::motion::State& motion,
                          bool& locomotion,std::int16_t* clearance=nullptr,bool allowTravel=true)const{
        if(!count_)return false;
        const auto& c=At(count_-1);
        if(target<=c.time)return EvaluateAt(target,root,motion,locomotion,clearance);
        if(target-c.time>HoldUs||!EvaluateAt(c.time,root,motion,locomotion,clearance))return false;
        if(!allowTravel||count_<3||!c.locomotion)return true;
        const auto& b=At(count_-2);const auto& a=At(count_-3);
        if(!a.locomotion||!b.locomotion)return true;
        const auto velocity=[](const StreamSample& old,const StreamSample& next,float& x,float& z){
            const auto span=next.time-old.time;if(span<8000||span>150000)return false;
            const float dt=static_cast<float>(span)*.000001f;
            const auto& l=old.root.position;const auto& h=next.root.position;
            float dot{};for(unsigned i=0;i<4;++i)dot+=old.root.rotation[i]*next.root.rotation[i];
            if(std::fabs(dot)<.97f||std::fabs(h[1]-l[1])>dt)return false;
            x=(h[0]-l[0])/dt;z=(h[2]-l[2])/dt;const float speed2=x*x+z*z;return speed2>=.0025f&&speed2<=64.f;
        };
        float ax{},az{},bx{},bz{};
        if(!velocity(a,b,ax,az)||!velocity(b,c,bx,bz))return true;
        const float first=std::hypot(ax,az),last=std::hypot(bx,bz);
        if(ax*bx+az*bz<.9f*first*last||last<first*.6f||last>first*1.6f)return true;
        const float dt=(std::min)(static_cast<float>((std::min<std::int64_t>)(target-c.time,100000))*.000001f,.30f/last);
        root.position[0]+=bx*dt;root.position[2]+=bz*dt;return true;
    }
    // A completed animation job may refer to an earlier point than the next mover tick.
    bool EvaluateAt(std::int64_t target,pose::NativePose& root,nr::fullpose::motion::State& motion,bool& locomotion,std::int16_t* clearance=nullptr)const{
        if(clearance)*clearance=ground::Unknown;
        if(!count_||target<At(0).time||target>At(count_-1).time)return false;
        const auto& first=At(0);const auto& last=At(count_-1);
        if(target<=first.time){if(clearance)*clearance=first.clearance;root=first.root;motion=first.motion;locomotion=first.locomotion;return true;}
        if(target>=last.time){if(clearance)*clearance=last.clearance;root=last.root;motion=last.motion;locomotion=last.locomotion;return true;}
        for(unsigned i=0;i+1<count_;++i){const auto& a=At(i);const auto& b=At(i+1);
            if(target>=a.time&&target<b.time){const float t=static_cast<float>(target-a.time)/static_cast<float>(b.time-a.time);
                if(clearance&&ground::Valid(a.clearance)&&(t==0||ground::Valid(b.clearance))){
                    *clearance=t==0?a.clearance:static_cast<std::int16_t>(std::lround(std::lerp(float(a.clearance),float(b.clearance),t)));}
                root=pose::BlendPose(a.root,b.root,t);motion=a.motion;locomotion=a.locomotion;return true;}}
        return false;
    }
};
#pragma warning(pop)
struct Header {nr_appearance::Key key{};std::uint32_t sequence{},total{};std::uint16_t chunk{};std::uint8_t index{},count{};bool ack{};};
inline bool IsDatagram(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='E'&&w[2]=='P'&&w[3]=='S';}
inline bool Valid(const Header& h) {
    if(h.ack)return h.key&&h.sequence&&!h.index&&!h.count&&!h.chunk;
    return h.key&&h.sequence&&h.total&&h.total<=MaxFrameBytes&&h.count==(h.total+ChunkBytes-1)/ChunkBytes&&h.count<=MaxFragments&&h.index<h.count&&
        h.chunk==(std::min)(ChunkBytes,h.total-ChunkBytes*h.index);
}
inline void PutHeader(pose::Out& o,const Header& h) {
    o.Put(Magic,4);o.Put(3,1);o.Put(h.ack?1:0,1);const auto& c=h.key.context;const auto& s=c.scene;
    o.Put(c.hostBoot,8);o.Put(c.joinBoot,8);o.Put(c.run,4);o.Put(c.encounter,4);
    o.Put(s.world,8);o.Put(s.node,8);o.Put(s.subnode,8);o.Put(s.seed,4);o.Put(s.mode,4);
    o.Put(h.key.spawner,8);o.Put(h.key.occurrence,2);o.Put(h.sequence,4);o.Put(h.index,1);o.Put(h.count,1);o.Put(h.total,4);o.Put(h.chunk,2);
}
inline bool ReadHeader(std::span<const std::uint8_t> w,Header& h) {
    if(!IsDatagram(w)||w.size()<HeaderBytes+MacBytes||w.size()>DatagramBytes)return false;
    pose::In in{w.first(HeaderBytes)};if(in.Get(4)!=Magic||in.Get(1)!=3)return false;const auto flags=in.Get(1);if(flags>1)return false;h.ack=flags==1;
    auto& c=h.key.context;auto& s=c.scene;
    c.hostBoot=in.Get(8);c.joinBoot=in.Get(8);c.run=static_cast<std::uint32_t>(in.Get(4));c.encounter=static_cast<std::uint32_t>(in.Get(4));
    s.world=in.Get(8);s.node=in.Get(8);s.subnode=in.Get(8);s.seed=static_cast<std::uint32_t>(in.Get(4));s.mode=static_cast<std::uint32_t>(in.Get(4));
    h.key.spawner=in.Get(8);h.key.occurrence=static_cast<std::uint16_t>(in.Get(2));h.sequence=static_cast<std::uint32_t>(in.Get(4));
    h.index=static_cast<std::uint8_t>(in.Get(1));h.count=static_cast<std::uint8_t>(in.Get(1));h.total=static_cast<std::uint32_t>(in.Get(4));h.chunk=static_cast<std::uint16_t>(in.Get(2));
    return in.ok&&in.at==HeaderBytes&&Valid(h)&&w.size()==HeaderBytes+h.chunk+MacBytes;
}
class Assembler {
    struct FrameSlot {std::uint32_t sequence{},total{};unsigned count{};Clock started{};bool dead{};
        std::bitset<MaxFragments> have;std::array<std::uint8_t,MaxFrameBytes> bytes{};};
    struct Slot {nr_appearance::Key key{};std::uint32_t delivered{};Clock last{};std::array<FrameSlot,3> frames{};};
    std::array<Slot,Slots> slots_{};
public:
    std::atomic<std::uint64_t> rejected{},duplicates{},expired{},complete{},evicted{},interleaved{};
    void Reset(){for(auto& s:slots_){s.key={};s.delivered=0;for(auto& f:s.frames){f.sequence=0;f.have.reset();f.dead=false;}}}
    std::string Json()const{return "{\"rejected\":"+std::to_string(rejected.load())+",\"duplicates\":"+std::to_string(duplicates.load())+
        ",\"expired\":"+std::to_string(expired.load())+",\"complete\":"+std::to_string(complete.load())+
        ",\"evicted\":"+std::to_string(evicted.load())+",\"interleaved\":"+std::to_string(interleaved.load())+"}";}
    std::span<const std::uint8_t> Add(const Header& h,std::span<const std::uint8_t> part,Clock now) {
        if(h.ack||!Valid(h)||part.size()!=h.chunk){++rejected;return {};}
        Slot* slot=nullptr;Slot* spare=nullptr;
        for(auto& s:slots_){if(s.key==h.key){slot=&s;break;}if(!spare||(!s.key&&spare->key)||(bool(s.key)==bool(spare->key)&&s.last<spare->last))spare=&s;}
        if(!slot){slot=spare;if(!slot)return {};slot->key=h.key;slot->delivered=0;for(auto& f:slot->frames)f.sequence=0;}
        slot->last=now;
        // Seeing a newer fragment is not delivery. Keep three bounded pending
        // frames per enemy, but never publish behind the last completed frame.
        if(h.sequence<=slot->delivered){++rejected;return {};}
        FrameSlot* frame=nullptr;FrameSlot* oldest=nullptr;
        for(auto& f:slot->frames){if(f.sequence==h.sequence){frame=&f;break;}if(!oldest||f.sequence<oldest->sequence)oldest=&f;}
        if(!frame){
            if(!oldest||h.sequence<oldest->sequence){++rejected;return {};}
            frame=oldest;if(frame->sequence&&!frame->dead)++evicted;
            for(const auto& f:slot->frames)if(f.sequence&&!f.dead){++interleaved;break;}
            frame->sequence=h.sequence;frame->total=h.total;frame->count=h.count;frame->started=now;frame->have.reset();frame->dead=false;
        }
        auto& s=*frame;
        if(s.dead)return {};
        if(now<s.started||now-s.started>AssemblyMs){s.dead=true;++expired;return {};}
        if(h.total!=s.total||h.count!=s.count){s.dead=true;++rejected;return {};}
        const auto at=h.index*ChunkBytes;
        if(s.have[h.index]){if(std::memcmp(s.bytes.data()+at,part.data(),part.size())){s.dead=true;++rejected;}else ++duplicates;return {};}
        std::memcpy(s.bytes.data()+at,part.data(),part.size());s.have.set(h.index);
        if(s.have.count()!=s.count)return {};
        s.dead=true;slot->delivered=h.sequence;++complete;return {s.bytes.data(),s.total};
    }
};
}
