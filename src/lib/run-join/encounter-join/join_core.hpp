#pragma once
// P1 picks a photo on the board; P2's game starts the same encounter. A diagnostic
// beside exact online 0.3.39, with its own UDP channel on the next port, so movement
// wire 9 and the bridge stay as they are. Not the finished join: it presses keys where
// the bridge should be called, and is a separate ASI.
//
// - P1 observes its own broadcast-event player-next-task and sends the index with a
//   hash of its board.
// - P2 recomputes its board, refuses if it differs, and otherwise arms the same send
//   native-encounter-start proved on process 103020. A hook in the script update sends
//   it; the network thread never calls the game.
// - Hello every second tells each side who is there and whether the boards match.
// - Both PCs make the spawn pick the same (see SpawnGroups), hold whichever loads first
//   with the game's clock almost stopped, and then press the bridge's arm chord, once both are in.
// - P1 sends the settings its run was generated with; P2 applies them when it creates its
//   own run (see HostRules), so P2 doesn't have to choose them by hand.
// Everything in a message is signed. Start and Reply must name the receiver's current
// boot, so one recorded from an earlier session does nothing.
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include "../encounter-start/start_core.hpp"
#include "pins.hpp"
#include "status_json.hpp"

namespace encounter_join {
using encounter_start::Box;
using encounter_start::EventArgs;
using encounter_start::Gate;
using encounter_start::GateName;
using encounter_start::Hex;
using encounter_start::Phase;
using encounter_start::PhaseName;
using encounter_start::PlayerNextTask;
using encounter_start::Run;
using encounter_start::RunGate;
using encounter_start::Sid;
using encounter_start::VmCallSite;
using Digest=std::array<std::uint8_t,32>;

inline constexpr std::uint32_t Magic=0x314a524eU; // "NRJ1"
inline constexpr std::uint16_t Version=7;
inline constexpr std::size_t PayloadBytes=84,MacBytes=32,WireBytes=PayloadBytes+MacBytes;
inline constexpr std::uint32_t MaxRoute=160; // the native reader's bound
inline constexpr std::uint64_t HelloMs=1000,RetryMs=200,GiveUpMs=120000;
inline constexpr std::uint64_t ArmWindowMs=30000; // P2 may need a moment to leave a menu
inline constexpr std::uint64_t MinGapMs=10000;    // between two starts on P2
inline constexpr std::uint64_t PeerLostMs=5000;
inline constexpr std::uint64_t BoardRefreshMs=10000;
inline constexpr std::uint64_t RulesRetryMs=500;

enum class Type : std::uint8_t {Hello=1,Start=2,Reply=3};
enum class Role : std::uint8_t {Host=1,Join=2};
enum class Verdict : std::uint8_t {None,Armed,Started,BoardDiffers,BadIndex,NoBoard,Expired,TooSoon,Busy};
// Hello has no start verdict. Older readers accept this byte and ignore it on Hello.
inline constexpr std::uint8_t HelloDirectionalMarks=1;
inline constexpr std::uint8_t HelloSharedResources=0x02;
inline constexpr std::uint8_t HelloEncounterSpawn=0x04;
// The Hello verdict byte is full for older readers. They only test the
// advertised board count for nonzero. Never set this bit on an unknown board.
// Start has no progress sample. Its signed spawn field carries the frozen choice.
// A peer that understands only the audio pair still needs untagged trails.
inline constexpr std::uint32_t TheaterDecision=0x02000000u;
inline constexpr std::uint32_t BossStartSettings=0x04000000u;
inline constexpr std::uint32_t HuntedPreparation=0x08000000u;
inline constexpr std::uint32_t ShotTrails=0x10000000u;
inline constexpr std::uint32_t ShotPairing=0x20000000u;
inline constexpr std::uint32_t PairReady=0x40000000u;
inline constexpr std::uint32_t CloudReady=0x80000000u;
inline constexpr std::uint64_t CloudStart=0x3144554f4c434e52ULL;
constexpr bool Final(Verdict v) {return v!=Verdict::None && v!=Verdict::Armed;}
inline const char* VerdictName(Verdict v) {
    switch(v) {
    case Verdict::None:return "none";
    case Verdict::Armed:return "armed";
    case Verdict::Started:return "started";
    case Verdict::BoardDiffers:return "board_differs";
    case Verdict::BadIndex:return "bad_index";
    case Verdict::NoBoard:return "no_board";
    case Verdict::Expired:return "expired";
    case Verdict::TooSoon:return "too_soon";
    default:return "busy";
    }
}
struct Message {
    Type type{Type::Hello};
    Role role{Role::Host};
    std::uint64_t sender{},receiver{};
    std::uint32_t seq{},index{};
    bool active{},reroute{},loaded{};
    Verdict verdict{Verdict::None};
    std::uint64_t spawn{},rulesId{};
    Digest board{};
    bool directionalMarks{};
    bool encounterSpawn{};
    bool sharedResources{};
    bool operator==(const Message&) const=default;
};
using Payload=std::array<std::uint8_t,PayloadBytes>;
inline Payload Encode(const Message& m) {
    Payload out{};std::size_t at=0;
    auto put=[&](std::uint64_t value,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(value>>(i*8));};
    put(Magic,4);put(Version,2);put(static_cast<std::uint8_t>(m.type),1);put(static_cast<std::uint8_t>(m.role),1);
    put(m.sender,8);put(m.receiver,8);put(m.seq,4);put(m.index,4);
    const unsigned capabilities=(m.directionalMarks?HelloDirectionalMarks:0u)|
        (m.sharedResources?HelloSharedResources:0u)|(m.encounterSpawn?HelloEncounterSpawn:0u);
    const auto detail=m.type==Type::Hello?capabilities:static_cast<unsigned>(m.verdict);
    put(m.active?1:0,1);put(m.reroute?1:0,1);put(detail,1);put(m.loaded?1:0,1);put(m.spawn,8);put(m.rulesId,8);
    for(auto b:m.board)out[at++]=b;
    return out;
}
inline bool Decode(std::span<const std::uint8_t> in,Message& m) {
    if(in.size()!=PayloadBytes)return false;
    std::size_t at=0;
    auto get=[&](std::size_t bytes){std::uint64_t value=0;for(std::size_t i=0;i<bytes;++i)value|=static_cast<std::uint64_t>(in[at++])<<(i*8);return value;};
    if(get(4)!=Magic || get(2)!=Version)return false;
    const auto type=get(1),role=get(1);
    if(type<1 || type>3 || role<1 || role>2)return false;
    Message d;
    d.type=static_cast<Type>(type);d.role=static_cast<Role>(role);
    d.sender=get(8);d.receiver=get(8);
    d.seq=static_cast<std::uint32_t>(get(4));d.index=static_cast<std::uint32_t>(get(4));
    const auto active=get(1),reroute=get(1),verdict=get(1),loaded=get(1);
    d.spawn=get(8);d.rulesId=get(8);
    if(!d.sender || active>1 || reroute>1 || verdict>static_cast<std::uint8_t>(Verdict::Busy) || loaded>1)return false;
    if(d.type==Type::Start && d.index>=MaxRoute)return false;
    d.active=active==1;d.reroute=reroute==1;d.loaded=loaded==1;
    if(d.type==Type::Hello){
        d.directionalMarks=(verdict&HelloDirectionalMarks)!=0;
        d.sharedResources=(verdict&HelloSharedResources)!=0;
        d.encounterSpawn=(verdict&HelloEncounterSpawn)!=0;
    }
    else d.verdict=static_cast<Verdict>(verdict);
    for(auto& b:d.board)b=in[at++];
    m=d;
    return true;
}

// What a run is generated from, on P1, as the run-info callback saw it. run-gen--generate-run
// and its helpers read the custom-run natives, and those read these globals, so writing them
// on P2 before generation is the same as P2 having chosen them in the Custom menu. Characters
// and buddies aren't included: the character is P2's own, and buddies get removed anyway.
inline constexpr std::uint64_t CustomRegionRva=0x416e490,ScalarsRva=0x416e498,FiltersRva=0x416e970;
inline constexpr std::size_t CustomRegionBytes=0x570,ScalarBytes=40,FilterBytes=60,ChoiceStride=24,MaxRuleChoices=40;
inline constexpr std::uint32_t MaxLocalChoices=160;
struct RuleChoice {
    std::uint64_t id{};
    std::uint32_t enabled{};
    bool operator==(const RuleChoice&) const=default;
};
struct HostRules {
    std::uint32_t seed{},mode{};
    std::uint64_t runTemplate{};
    std::int32_t preset{};
    std::array<std::int32_t,5> axes{};
    std::array<std::uint8_t,ScalarBytes> scalars{};  // dead drops .. maximum modifiers
    std::array<std::uint8_t,FilterBytes> filters{};  // modes, factions, bosses
    std::uint32_t choiceCount{};
    std::array<RuleChoice,MaxRuleChoices> choices{}; // modifiers
    bool operator==(const HostRules&) const=default;
};
inline std::uint32_t RuleWord(const std::uint8_t* bytes) {
    return static_cast<std::uint32_t>(bytes[0])|static_cast<std::uint32_t>(bytes[1])<<8|static_cast<std::uint32_t>(bytes[2])<<16|static_cast<std::uint32_t>(bytes[3])<<24;
}
inline bool ValidRules(const HostRules& r) {
    if(r.mode>1 || r.seed>=1000000000 || r.preset<0 || r.preset>6 || r.choiceCount>MaxRuleChoices)return false;
    if(r.preset==6)for(auto axis:r.axes)if(axis<0 || axis>5)return false;
    for(std::size_t i=0;i<ScalarBytes;i+=4) {
        const auto word=RuleWord(r.scalars.data()+i);
        if(i==0x24) {
            const auto maximum=std::bit_cast<float>(word);
            if(!(maximum>=0.0f && maximum<=160.0f) || maximum!=static_cast<float>(static_cast<int>(maximum)))return false;
        }
        else if(i==0xc){if(word>6)return false;}
        else if(word>1)return false;
    }
    for(std::size_t i=0;i<FilterBytes;i+=4)if(RuleWord(r.filters.data()+i)>1)return false;
    for(std::uint32_t i=0;i<r.choiceCount;++i) {
        if(!r.choices[i].id || r.choices[i].enabled>1)return false;
        for(std::uint32_t j=0;j<i;++j)if(r.choices[j].id==r.choices[i].id)return false;
    }
    for(auto i=r.choiceCount;i<MaxRuleChoices;++i)if(r.choices[i].id || r.choices[i].enabled)return false;
    return true;
}
// region starts at CustomRegionRva; choices are the native list's 24-byte entries.
inline bool BuildRules(std::uint32_t seed,std::uint32_t mode,std::uint64_t runTemplate,std::int32_t preset,const std::array<std::int32_t,5>& axes,
    std::span<const std::uint8_t> region,std::span<const std::uint8_t> choices,std::uint32_t choiceCount,HostRules& out) {
    if(region.size()<CustomRegionBytes || choiceCount>MaxRuleChoices || choices.size()<choiceCount*ChoiceStride)return false;
    HostRules r;
    r.seed=seed;r.mode=mode;r.runTemplate=runTemplate;r.preset=preset;r.axes=axes;r.choiceCount=choiceCount;
    std::copy_n(region.data()+(ScalarsRva-CustomRegionRva),ScalarBytes,r.scalars.begin());
    std::copy_n(region.data()+(FiltersRva-CustomRegionRva),FilterBytes,r.filters.begin());
    for(std::uint32_t i=0;i<choiceCount;++i) {
        const auto* entry=choices.data()+i*ChoiceStride;
        r.choices[i].id=static_cast<std::uint64_t>(RuleWord(entry))|static_cast<std::uint64_t>(RuleWord(entry+4))<<32;
        r.choices[i].enabled=RuleWord(entry+8);
    }
    if(!ValidRules(r))return false;
    out=r;
    return true;
}
inline constexpr std::size_t RulesBodyBytes=8+8+4+20+ScalarBytes+FilterBytes+4+MaxRuleChoices*12;
inline constexpr std::size_t RulesHeaderBytes=32,RulesPayloadBytes=RulesHeaderBytes+RulesBodyBytes,RulesWireBytes=RulesPayloadBytes+MacBytes;
using RulesBody=std::array<std::uint8_t,RulesBodyBytes>;
inline RulesBody EncodeRulesBody(const HostRules& r) {
    RulesBody out{};std::size_t at=0;
    auto put=[&](std::uint64_t value,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(value>>(i*8));};
    put(r.seed,4);put(r.mode,4);put(r.runTemplate,8);put(static_cast<std::uint32_t>(r.preset),4);
    for(auto axis:r.axes)put(static_cast<std::uint32_t>(axis),4);
    for(auto b:r.scalars)out[at++]=b;
    for(auto b:r.filters)out[at++]=b;
    put(r.choiceCount,4);
    for(const auto& c:r.choices){put(c.id,8);put(c.enabled,4);}
    return out;
}
// 0 means no rules, so a real id is never 0.
inline std::uint64_t RulesId(const HostRules& r) {
    std::uint64_t hash=0xcbf29ce484222325ULL;
    for(auto b:EncodeRulesBody(r)){hash^=b;hash*=0x100000001b3ULL;}
    return hash?hash:1;
}
inline std::array<std::uint8_t,RulesPayloadBytes> EncodeRules(Role role,std::uint64_t sender,std::uint64_t receiver,const HostRules& r) {
    std::array<std::uint8_t,RulesPayloadBytes> out{};std::size_t at=0;
    auto put=[&](std::uint64_t value,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(value>>(i*8));};
    put(Magic,4);put(Version,2);put(4,1);put(static_cast<std::uint8_t>(role),1);put(sender,8);put(receiver,8);put(RulesId(r),8);
    const auto body=EncodeRulesBody(r);
    std::copy(body.begin(),body.end(),out.begin()+RulesHeaderBytes);
    return out;
}
inline bool DecodeRules(std::span<const std::uint8_t> in,std::uint64_t& sender,std::uint64_t& receiver,std::uint64_t& id,HostRules& out) {
    if(in.size()!=RulesPayloadBytes)return false;
    std::size_t at=0;
    auto get=[&](std::size_t bytes){std::uint64_t value=0;for(std::size_t i=0;i<bytes;++i)value|=static_cast<std::uint64_t>(in[at++])<<(i*8);return value;};
    if(get(4)!=Magic || get(2)!=Version || get(1)!=4 || get(1)!=static_cast<std::uint8_t>(Role::Host))return false;
    const auto from=get(8),to=get(8),claimed=get(8);
    HostRules r;
    r.seed=static_cast<std::uint32_t>(get(4));r.mode=static_cast<std::uint32_t>(get(4));r.runTemplate=get(8);r.preset=static_cast<std::int32_t>(get(4));
    for(auto& axis:r.axes)axis=static_cast<std::int32_t>(get(4));
    for(auto& b:r.scalars)b=in[at++];
    for(auto& b:r.filters)b=in[at++];
    r.choiceCount=static_cast<std::uint32_t>(get(4));
    for(auto& c:r.choices){c.id=get(8);c.enabled=static_cast<std::uint32_t>(get(4));}
    if(!from || !ValidRules(r) || RulesId(r)!=claimed)return false;
    sender=from;receiver=to;id=claimed;out=r;
    return true;
}
enum class ApplyReason : unsigned {None,Invalid,ModeDiffers,Unreadable,WriteFailed,Readback};
inline const char* ApplyReasonName(ApplyReason reason) {
    switch(reason) {
    case ApplyReason::None:return "none";
    case ApplyReason::Invalid:return "invalid";
    case ApplyReason::ModeDiffers:return "mode_differs";
    case ApplyReason::Unreadable:return "unreadable";
    case ApplyReason::WriteFailed:return "write_failed";
    default:return "readback";
    }
}
struct RulesOutcome {
    ApplyReason reason{};
    bool scalars{},filters{},preset{},axes{};
    unsigned choices{},missing{},extra{};
    bool Applied() const {return reason==ApplyReason::None;}
};
// On P2, from the seed hook, while the run is being created. Memory reads and writes the
// globals; SetPreset is the game's own set-difficulty native. Each write is read back.
// A choice P2 has and P1 doesn't is turned off. One P1 has enabled and P2 doesn't can't be
// added, so it's counted: unlocks can still make the boards differ, and they'll say so.
template<class Memory> RulesOutcome ApplyRules(const HostRules& r,std::uint32_t liveMode,Memory& memory) {
    RulesOutcome out;
    auto fail=[&](ApplyReason reason){out.reason=reason;return out;};
    if(!ValidRules(r))return fail(ApplyReason::Invalid);
    if(liveMode!=r.mode)return fail(ApplyReason::ModeDiffers);
    auto block=[&](std::uint64_t rva,const auto& wanted,bool& changed) {
        auto now=wanted;
        if(!memory.Read(rva,now.data(),now.size()))return ApplyReason::Unreadable;
        if(now==wanted)return ApplyReason::None;
        if(!memory.Write(rva,wanted.data(),wanted.size()))return ApplyReason::WriteFailed;
        if(!memory.Read(rva,now.data(),now.size()) || now!=wanted)return ApplyReason::Readback;
        changed=true;
        return ApplyReason::None;
    };
    if(r.mode==1) {
        if(const auto reason=block(ScalarsRva,r.scalars,out.scalars);reason!=ApplyReason::None)return fail(reason);
        if(const auto reason=block(FiltersRva,r.filters,out.filters);reason!=ApplyReason::None)return fail(reason);
        std::uint32_t count{};
        if(!memory.ChoiceCount(count) || count>MaxLocalChoices)return fail(ApplyReason::Unreadable);
        std::array<bool,MaxRuleChoices> seen{};
        for(std::uint32_t i=0;i<count;++i) {
            std::uint64_t id{};std::uint32_t enabled{};
            if(!memory.ChoiceRead(i,id,enabled))return fail(ApplyReason::Unreadable);
            std::uint32_t wanted=0;bool found=false;
            for(std::uint32_t j=0;j<r.choiceCount && !found;++j)if(r.choices[j].id==id){found=true;seen[j]=true;wanted=r.choices[j].enabled;}
            if(!found)++out.extra;
            if(enabled==wanted)continue;
            if(!memory.ChoiceWrite(i,wanted))return fail(ApplyReason::WriteFailed);
            if(!memory.ChoiceRead(i,id,enabled) || enabled!=wanted)return fail(ApplyReason::Readback);
            ++out.choices;
        }
        for(std::uint32_t j=0;j<r.choiceCount;++j)if(!seen[j] && r.choices[j].enabled)++out.missing;
    }
    std::int32_t preset{};
    if(!memory.Preset(preset))return fail(ApplyReason::Unreadable);
    if(preset!=r.preset) {
        if(!memory.SetPreset(r.preset))return fail(ApplyReason::WriteFailed);
        if(!memory.Preset(preset) || preset!=r.preset)return fail(ApplyReason::Readback);
        out.preset=true;
    }
    if(r.preset==6) {
        std::array<std::int32_t,5> axes{};
        if(!memory.Axes(axes))return fail(ApplyReason::Unreadable);
        if(axes!=r.axes) {
            if(!memory.SetAxes(r.axes))return fail(ApplyReason::WriteFailed);
            if(!memory.Axes(axes) || axes!=r.axes)return fail(ApplyReason::Readback);
            out.axes=true;
        }
    }
    return out;
}

// The board this PC has now. A hash over the same fields on both PCs, so differing
// characters and rewards don't count.
struct BoardState {
    bool known{};
    Digest digest{};
    std::uint32_t encounters{};
    bool operator==(const BoardState&) const=default;
};
inline constexpr std::size_t KeyWords=8;
using BoardKey=std::array<std::uint64_t,KeyWords>;
// Runs on the network thread, reading memory only. A failed read keeps the last good
// board if the run is the same one, because the game is writing as it goes.
class BoardCache {
    BoardState state;
    BoardKey key{};
    bool have{};
    std::uint64_t checkedAt{};
public:
    const BoardState& Now() const {return state;}
    template<class Inspect> const BoardState& Update(std::uint64_t now,bool live,const BoardKey& current,bool force,Inspect&& inspect) {
        if(!live){state={};have=false;return state;}
        const bool changed=!have || current!=key;
        if(changed || force || now-checkedAt>=BoardRefreshMs) {
            checkedAt=now;
            const BoardState fresh=inspect();
            if(fresh.known || changed)state=fresh;
            key=current;have=true;
        }
        return state;
    }
};

// P2's request. Arm and Expire run on the network thread; Begin and Finish on whichever
// script thread reached the hook, and Begin's exchange lets exactly one of them send.
class JoinLatch {
    std::atomic<Phase> phase{Phase::Idle};
    std::atomic<std::uint32_t> index{};
    std::atomic<bool> reroute{};
    std::atomic<unsigned> sends{};
    std::atomic<std::uint64_t> sentAt{};
    std::uint64_t armedAt{};
    std::atomic<bool> signedSession{};
public:
#ifdef NR_NATIVE_JOIN_RUN
    void SignedSession(bool enabled){signedSession=enabled;}
    void Cancel(){phase.store(Phase::Idle);sentAt.store(0);signedSession=false;}
#endif
    Phase Now() const {return phase.load(std::memory_order_relaxed);}
    unsigned Sends() const {return sends.load();}
    std::uint64_t SentAt() const {return sentAt.load();}
    std::uint32_t Index() const {return index.load();}
    bool Reroute() const {return reroute.load();}
    void Arm(std::uint32_t routeIndex,bool isReroute,std::uint64_t now) {
        index.store(routeIndex);reroute.store(isReroute);armedAt=now;
        phase.store(Phase::Armed);
    }
    bool Expire(std::uint64_t now) {
        if(phase.load()!=Phase::Armed || now-armedAt<(signedSession?90000u:ArmWindowMs))return false;
        auto expected=Phase::Armed;
        return phase.compare_exchange_strong(expected,Phase::Idle);
    }
    bool Begin() {
        auto expected=Phase::Armed;
        return phase.compare_exchange_strong(expected,Phase::Sending);
    }
    void Finish(std::uint64_t now) {
        sentAt.store(now);
        sends.fetch_add(1);
        phase.store(Phase::Sent);
    }
};

// How far this PC has got with the current start, sent in every Hello.
struct Progress {
    std::uint32_t seq{};
    bool loaded{};
    std::uint64_t spawn{};
    bool operator==(const Progress&) const=default;
};
// One start as this PC saw it, for the status file.
struct StartRecord {
    std::uint32_t seq{},index{};
    bool reroute{},timedOut{};
    Verdict verdict{Verdict::None};
    std::uint64_t firstTick{},replyTick{};
    unsigned sent{};
    std::uint64_t settingsPeer{},bossSettings{};
};
class Session {
    Role role_;
    std::uint64_t boot_;
    std::uint64_t peerBoot_{},peerSeen_{};
    bool localPairReady_{},peerPairReady_{},peerActive_{},sameRole_{},peerEncounterScaling_{},localEncounterScaling_{true},extendedWaveClaims_{},peerDirectionalMarks_{},peerShotPairing_{},peerShotTrails_{};
    // Only Hello uses loaded for progress. Start offers reliable stages in
    // that bit and an accepting Reply echoes it. Older peers leave it clear.
    std::uint64_t stagePeer_{};
    bool localSharedResources_{},peerSharedResources_{};
    bool peerBossStart_{},peerTheater_{};
    bool cloudsReady_{},peerCloudsReady_{};
    std::uint64_t cloudPeer_{};
    using CloudBoundary=void(*)(std::uint64_t,std::uint64_t,std::uint32_t,bool,bool);
    CloudBoundary cloudBoundary_{};
    void ChooseClouds(bool enabled){
        cloudPeer_=enabled?peerBoot_:0;
        const bool host=role_==Role::Host;
        if(cloudBoundary_)cloudBoundary_(host?boot_:peerBoot_,host?peerBoot_:boot_,CurrentSeq(),host,enabled);
    }
    BoardState peerBoard_{};
    Progress peerProgress_{},sentProgress_{};
    bool localEncounterSpawn_{},peerEncounterSpawn_{},localPrep_{},peerPrep_{};
    std::uint64_t rulesId_{},peerRulesId_{},sentRulesId_{},lastRulesSend_{};
    std::uint64_t helloAt_{};
    bool helloSent_{};
    std::uint32_t nextSeq_{1};
    // Host: the start being delivered. Join: the start being answered.
    bool open_{};
    std::uint64_t lastSend_{};
    std::uint64_t currentSender_{};
    std::uint32_t currentSeq_{};
    bool haveCurrent_{};
    Message outgoing_{};
    StartRecord records_[8]{};
    unsigned total_{};
    StartRecord& Current() {return records_[(total_-1)%8];}
    StartRecord& Add(std::uint32_t seq,std::uint32_t index,bool reroute,std::uint64_t now) {
        ++total_;
        auto& r=Current();
        r={};r.seq=seq;r.index=index;r.reroute=reroute;r.firstTick=now;
        return r;
    }
public:
    unsigned ignored{},stale{},replays{};
    Session(Role role,std::uint64_t boot):role_(role),boot_(boot) {}
    Role GetRole() const {return role_;}
    std::uint64_t Boot() const {return boot_;}
    std::uint64_t PeerBoot() const {return peerBoot_;}
    std::uint64_t PeerSeen() const {return peerSeen_;}
    bool PeerActive() const {return peerActive_;}
    bool SameRole() const {return sameRole_;}
    bool PeerPresent(std::uint64_t now) const {return peerBoot_ && now-peerSeen_<PeerLostMs;}
    void AdvertiseEncounterScaling(bool capable){
        if(capable!=localEncounterScaling_){localEncounterScaling_=capable;helloSent_=false;}
    }
    bool SupportsEncounterScaling()const{return peerEncounterScaling_;}
    bool SupportsTheaterDecision()const{return peerTheater_;}
    bool SupportsBossStart()const{return peerBossStart_;}
    std::uint64_t BossSettings()const{
        if(!total_||!peerBoot_)return 0;
        const auto& r=records_[(total_-1)%8];
        return r.settingsPeer==peerBoot_&&!r.timedOut&&
            (r.verdict==Verdict::None||r.verdict==Verdict::Armed||r.verdict==Verdict::Started)?r.bossSettings:0;
    }
    bool SupportsWaveStages()const{return stagePeer_&&stagePeer_==peerBoot_&&!sameRole_&&Following();}
    bool SupportsExtendedWaveClaims()const{return extendedWaveClaims_;}
    void CloudReadiness(bool ready,CloudBoundary boundary=nullptr){
        if(cloudsReady_!=ready)helloSent_=false;
        cloudsReady_=ready;cloudBoundary_=boundary;
    }
    bool HostClouds()const{return cloudPeer_&&cloudPeer_==peerBoot_;}
    void AdvertisePairOwner(bool capable){localPairReady_=capable;}
    bool SupportsPairOwner()const{return peerPairReady_;}
    bool SupportsShotPairing()const{return peerShotPairing_;}
    bool SupportsShotTrails()const{return peerShotTrails_;}
    bool SupportsDirectionalMarks()const{return peerDirectionalMarks_;}
    void AdvertisePreparation(bool value){
        if(localPrep_!=value){localPrep_=value;helloSent_=false;}
    }
    bool SupportsPreparation()const{return localPrep_&&peerPrep_&&!sameRole_&&Following();}
    void AdvertiseEncounterSpawn(bool enabled){
        if(localEncounterSpawn_!=enabled){localEncounterSpawn_=enabled;helloSent_=false;}
    }
    bool SupportsEncounterSpawn()const{return localEncounterSpawn_&&peerEncounterSpawn_;}
    bool SupportsSharedResources()const{return peerSharedResources_;}
    void AdvertiseSharedResources(bool ready){
        if(localSharedResources_!=ready){localSharedResources_=ready;helloSent_=false;}
    }
    const BoardState& PeerBoard() const {return peerBoard_;}
    const Progress& PeerProgress() const {return peerProgress_;}
    std::uint64_t RulesId() const {return rulesId_;}
    std::uint64_t PeerRulesId() const {return peerRulesId_;}
    // P1: the rules on offer. P2's Hello echoes what it holds, so P1 knows when to stop.
    void OfferRules(std::uint64_t id) {rulesId_=id;lastRulesSend_=0;}
    bool RulesDue(std::uint64_t now) {
        if(role_!=Role::Host || !rulesId_ || !peerBoot_ || sameRole_ || peerRulesId_==rulesId_)return false;
        if(lastRulesSend_ && now-lastRulesSend_<RulesRetryMs)return false;
        lastRulesSend_=now;
        return true;
    }
    // P2: rules are only taken from the P1 it knows, addressed to this boot.
    bool AcceptRules(std::uint64_t sender,std::uint64_t receiver,std::uint64_t id) {
        if(role_!=Role::Join){++ignored;return false;}
        if(receiver!=boot_ || sender!=peerBoot_){++stale;return false;}
        rulesId_=id;
        return true;
    }
    // P2: whether what it holds is what P1 is offering now. A restarted P1 offers nothing.
    bool RulesCurrent() const {return role_==Role::Join && rulesId_ && rulesId_==peerRulesId_;}
    // The start both PCs would be following, 0 if none.
    std::uint32_t CurrentSeq() const {return total_?records_[(total_-1)%8].seq:0;}
    // Whether that start is still one both PCs are in.
    bool Following() const {
        if(!total_)return false;
        const auto& r=records_[(total_-1)%8];
        return role_==Role::Host?(r.verdict==Verdict::None || r.verdict==Verdict::Armed || r.verdict==Verdict::Started) && !r.timedOut
            :r.verdict==Verdict::Started;
    }
    unsigned Total() const {return total_;}
    const StartRecord& Record(unsigned i) const {return records_[i%8];}
    bool Delivering() const {return open_;}

    // Host: this PC's player picked a photo.
    void BeginStart(std::uint32_t index,bool reroute,const BoardState& board,std::uint64_t now,
                    std::uint64_t bossSettings=0) {
        stagePeer_=0;
        const auto seq=nextSeq_++;
        auto& r=Add(seq,index,reroute,now);
        if(!board.known) {
            // Nothing to compare against, so P2 could only refuse.
            open_=false;r.verdict=Verdict::NoBoard;
            return;
        }
        outgoing_={};
        // Start has no Hello rules ID. Freeze the negotiated boss choice on
        // the same signed message as the board, index, boots and sequence.
        if(peerBossStart_&&peerBoot_){
            r.settingsPeer=peerBoot_;
            r.bossSettings=bossSettings;
        }
        outgoing_.loaded=true;
        outgoing_.type=Type::Start;outgoing_.role=role_;outgoing_.sender=boot_;
        outgoing_.seq=seq;outgoing_.index=index;outgoing_.reroute=reroute;outgoing_.board=board.digest;
        ChooseClouds(cloudsReady_&&peerCloudsReady_&&PeerPresent(now)&&!sameRole_&&peerBoard_.digest==board.digest);
        if(HostClouds())outgoing_.spawn=CloudStart;
        open_=true;lastSend_=0;
    }
    template<class Send> void Tick(std::uint64_t now,bool active,const BoardState& board,JoinLatch* latch,Send&& send,const Progress& progress={}) {
        if(!helloSent_ || now-helloAt_>=HelloMs || progress!=sentProgress_ || rulesId_!=sentRulesId_) {
            helloSent_=true;helloAt_=now;sentProgress_=progress;sentRulesId_=rulesId_;
            Message hello;
            hello.type=Type::Hello;hello.role=role_;hello.sender=boot_;hello.receiver=peerBoot_;hello.active=active;
            // Legacy peers ignore the reroute bit on Hello. Start keeps its original semantics.
            hello.reroute=localEncounterScaling_;
            hello.directionalMarks=true;
            hello.encounterSpawn=localEncounterSpawn_;
            hello.sharedResources=localSharedResources_;
            if(board.known)hello.board=board.digest;
            hello.index=board.known?board.encounters:0;
            if(hello.index&&peerBoot_)hello.index|=ShotPairing|ShotTrails|BossStartSettings|TheaterDecision|(localPrep_?HuntedPreparation:0u);
            if(localPairReady_&&role_==Role::Join&&hello.index&&peerBoot_)hello.index|=PairReady;
            if(role_==Role::Join&&cloudsReady_&&hello.index&&peerBoot_)hello.index|=CloudReady;
            hello.seq=progress.seq;hello.loaded=progress.loaded;hello.spawn=progress.spawn;hello.rulesId=rulesId_;
            send(hello);
        }
        if(role_==Role::Host && open_) {
            auto& r=Current();
            if(now-r.firstTick>=GiveUpMs){open_=false;r.timedOut=true;}
            else if(peerBoot_ && !sameRole_ && (!lastSend_ || now-lastSend_>=RetryMs)) {
                lastSend_=now;++r.sent;
                outgoing_.receiver=peerBoot_;
                auto delivery=outgoing_;
                delivery.rulesId=BossSettings();
                if(!HostClouds())delivery.spawn=0;
                send(delivery);
            }
        }
        if(role_==Role::Join && latch && haveCurrent_ && total_) {
            auto& r=Current();
            if(r.verdict==Verdict::Armed) {
                if(latch->Expire(now))r.verdict=Verdict::Expired;
                else if(latch->Now()==Phase::Sent){r.verdict=Verdict::Started;r.replyTick=latch->SentAt();}
            }
        }
    }
    template<class Send,class Fresh> void Receive(const Message& m,std::uint64_t now,JoinLatch* latch,Fresh&& fresh,Send&& send) {
        if(m.role==role_){sameRole_=true;++ignored;return;}
        sameRole_=false;
        switch(m.type) {
        case Type::Hello:
            if(peerBoot_!=m.sender){extendedWaveClaims_=false;stagePeer_=0;peerPrep_=peerBossStart_=peerTheater_=false;}
            extendedWaveClaims_|=m.reroute;
            peerDirectionalMarks_=m.directionalMarks;
            peerEncounterSpawn_=m.encounterSpawn&&m.receiver==boot_;
            peerSharedResources_=m.sharedResources;
            peerBoot_=m.sender;peerSeen_=now;peerActive_=m.active;peerEncounterScaling_=m.reroute;
            peerBoard_={};
            peerPairReady_=m.receiver==boot_&&(m.index&PairReady)!=0;
            peerBoard_.encounters=m.index&~(CloudReady|PairReady|ShotPairing|ShotTrails|HuntedPreparation|BossStartSettings|TheaterDecision);
            // A board-less heartbeat carries no capabilities. Keep the last
            // explicit choice for this boot until the next addressed board.
            if(m.receiver==boot_&&peerBoard_.encounters){
                peerPrep_=(m.index&HuntedPreparation)!=0;
                peerTheater_=(m.index&TheaterDecision)!=0;
                peerBossStart_=(m.index&BossStartSettings)!=0;
            }
            peerShotPairing_=m.receiver==boot_&&peerBoard_.encounters&&(m.index&ShotPairing)!=0;
            peerShotTrails_=peerShotPairing_&&(m.index&ShotTrails)!=0;
            peerBoard_.digest=m.board;peerBoard_.known=peerBoard_.encounters!=0;
            peerCloudsReady_=m.receiver==boot_&&peerBoard_.known&&(m.index&CloudReady)!=0;
            peerProgress_={m.seq,m.loaded,m.spawn};
            peerRulesId_=m.rulesId;
            return;
        case Type::Start:
            if(role_!=Role::Join || !latch){++ignored;return;}
            if(m.receiver!=boot_ || m.sender!=peerBoot_){++stale;return;}
            if(!haveCurrent_ || currentSender_!=m.sender || m.seq>currentSeq_)Evaluate(m,now,*latch,fresh);
            else if(m.seq<currentSeq_){++replays;return;}
            Reply(m,send);
            return;
        case Type::Reply:
            if(role_!=Role::Host || !open_){++ignored;return;}
            if(m.receiver!=boot_ || m.sender!=peerBoot_ || m.seq!=outgoing_.seq){++stale;return;}
            {
                auto& r=Current();
                if(m.loaded&&(m.verdict==Verdict::Armed||m.verdict==Verdict::Started))stagePeer_=m.sender;
                if(r.verdict!=m.verdict)r.replyTick=now;
                r.verdict=m.verdict;
                if(Final(m.verdict))open_=false;
            }
            return;
        }
    }
private:
    template<class Fresh> void Evaluate(const Message& m,std::uint64_t now,JoinLatch& latch,Fresh& fresh) {
        stagePeer_=0;
        haveCurrent_=true;currentSender_=m.sender;currentSeq_=m.seq;
        auto& r=Add(m.seq,m.index,m.reroute,now);
        const BoardState board=fresh();
        const auto phase=latch.Now();
        if(!board.known)r.verdict=Verdict::NoBoard;
        else if(board.digest!=m.board)r.verdict=Verdict::BoardDiffers;
        else if(m.index>=board.encounters)r.verdict=Verdict::BadIndex;
        else if(phase==Phase::Armed || phase==Phase::Sending)r.verdict=Verdict::Busy;
        else if(latch.Sends() && now-latch.SentAt()<MinGapMs)r.verdict=Verdict::TooSoon;
        else {
            // Only a newly accepted board start enters this branch. Retries, lost
            // replies and later Hellos cannot change a running encounter.
            if(m.loaded)stagePeer_=m.sender;
            r.settingsPeer=m.sender;r.bossSettings=m.rulesId;
            ChooseClouds(m.spawn==CloudStart);
            latch.Arm(m.index,m.reroute,now);
            r.verdict=Verdict::Armed;
        }
    }
    template<class Send> void Reply(const Message& m,Send& send) {
        Message reply;
        reply.type=Type::Reply;reply.role=role_;reply.sender=boot_;reply.receiver=m.sender;
        reply.seq=m.seq;reply.index=m.index;reply.reroute=m.reroute;
        reply.loaded=stagePeer_==m.sender;
        reply.verdict=Current().verdict;
        send(reply);
    }
};

// What the hooks share with the network thread.
struct Posted {
    std::atomic<std::uint32_t> count{},index{};
    std::atomic<bool> reroute{};
    std::atomic<std::uint64_t> tick{};
};
struct FirstSend {
    std::atomic<std::uint64_t> startTick{},endTick{},caller{},symbol{},hubNode{},hubSubnode{},structure{};
    std::atomic<std::uint32_t> index{};
    std::atomic<unsigned> thread{};
};
// Each mode's setup script builds a list of the level's rogue-player-spawner points and
// runs group-random: random-integer, then darray-at. Nothing else reads these lists. So
// for a co-op start, that darray-at gets the index of the spawner both PCs would choose:
// the one with the lowest score for the run's seed, whatever order the list is in.
inline constexpr std::array<std::uint64_t,6> SpawnGroups={Sid("player-assault-spawn-points"),Sid("player-hard-assault-spawn-points"),
    Sid("player-spawn-points-capture"),Sid("player-siege-spawn-points"),Sid("player-spawn-points-survival"),Sid("player-spawn-points-defense")};
constexpr bool IsSpawnGroup(std::uint64_t group) {
    for(auto g:SpawnGroups)if(g==group)return true;
    return false;
}
constexpr std::uint64_t SpawnScore(std::uint32_t seed,std::uint64_t spawner) {
    std::uint64_t hash=0xcbf29ce484222325ULL;
    for(int i=0;i<4;++i){hash^=(seed>>(i*8))&0xff;hash*=0x100000001b3ULL;}
    for(int i=0;i<8;++i){hash^=(spawner>>(i*8))&0xff;hash*=0x100000001b3ULL;}
    return hash;
}
inline constexpr std::uint32_t MaxSpawners=64;
inline constexpr std::uint64_t SpawnArmMs=180000; // load times are long; a mode with no list leaves it armed
template<class ValueAt> bool ChooseSpawn(std::uint32_t seed,std::uint32_t count,ValueAt&& valueAt,std::uint32_t& index,std::uint64_t& value) {
    if(!count || count>MaxSpawners)return false;
    bool have=false;std::uint64_t best{},bestValue{};std::uint32_t bestIndex{};
    for(std::uint32_t i=0;i<count;++i) {
        std::uint64_t v{};
        if(!valueAt(i,v) || !v)return false;
        const auto score=SpawnScore(seed,v);
        if(!have || score<best || (score==best && v<bestValue)){have=true;best=score;bestValue=v;bestIndex=i;}
    }
    index=bestIndex;value=bestValue;
    return true;
}
struct SpawnRecord {
    std::atomic<bool> armed{};
    std::atomic<std::uint64_t> group{},value{},tick{};
    std::atomic<std::uint32_t> count{},requested{},chosen{},failed{};
};
// Whether this load has finished: the task goes from the hub, to nothing, to the encounter.
struct LoadWatch {
    std::atomic<bool> watching{},sawGap{};
    std::atomic<std::uint64_t> loadedTick{};
    void Start() {loadedTick.store(0);sawGap.store(false);watching.store(true);}
};
// What the seed hook did with P1's rules.
struct RulesRecord {
    std::atomic<const HostRules*> current{}; // set by the network thread; never freed
    std::atomic<std::uint32_t> seedForced{},applied{},notApplied{},lastSeedAsked{},lastSeedUsed{};
    std::atomic<ApplyReason> reason{};
    std::atomic<bool> scalars{},filters{},preset{},axes{};
    std::atomic<std::uint32_t> choices{},missing{},extra{};
    void Note(const RulesOutcome& o) {
        reason.store(o.reason);
        if(o.Applied())applied.fetch_add(1);else notApplied.fetch_add(1);
        // Later calls in the same creation find nothing left to change, so keep what changed.
        if(o.scalars)scalars.store(true);
        if(o.filters)filters.store(true);
        if(o.preset)preset.store(true);
        if(o.axes)axes.store(true);
        if(o.choices)choices.store(o.choices);
        missing.store(o.missing);extra.store(o.extra);
    }
};
// What the run-info callback found: the same report the board check gives.
struct CreationView {
    unsigned boardImport{},boardImportReason{},boardImportWrites{},boardImportArrays{},boardImportRestores{};
    std::uint32_t boardImportRoute{0xffffffffu};
    unsigned count{},removal{},removalReason{},planned{},removeCalls{},restoreCalls{},buddyKeys{},encounters{};
    bool readback{},portable{},matchesRules{};
    std::int32_t character{};
    std::uint32_t seed{},mode{};
    std::int32_t preset{};
    std::uint64_t elapsedMicros{};
    std::string boardSha256;
};
// The hold: the network thread renews it, and it runs out if that thread ever stops.
struct EntryHold {
    std::atomic<std::uint64_t> until{},frames{};
    std::atomic<std::uint32_t> rate{}; // a float's bits
};
// The game clock's latest reading, from the script thread.
inline constexpr std::uint64_t ClockReadMs=16;
struct GameClock {
    std::atomic<std::uint64_t> at{};
    std::atomic<std::uint32_t> seconds{}; // a float's bits; nothing read yet is 0
};
struct HookState {
    std::atomic<std::uint64_t> nullDrawControls{};
    EntryHold hold;
    GameClock clock;
    RulesRecord rules;
    JoinLatch latch;
    encounter_start::Trace<> trace;
    Posted posted;
    FirstSend first;
    SpawnRecord spawn;
    LoadWatch load;
    std::atomic<Gate> lastGate{Gate::None};
    std::atomic<std::uint64_t> hookCalls{},otherCallerCalls{},lastOtherCaller{},broadcastSeen{},broadcastRefused{};
};

// P1: is this broadcast the board starting an encounter? read(pointer,box) copies a box.
struct StartArgs {bool valid{};std::uint32_t index{};bool reroute{};};
template<class ReadBox> StartArgs DecodeStart(std::uint32_t argc,const std::array<std::uint64_t,3>& argv,ReadBox&& read) {
    StartArgs out;
    if(argc!=3 || argv[0]!=PlayerNextTask)return out;
    Box index{},reroute{};
    if(!read(argv[1],index) || !read(argv[2],reroute))return out;
    if(index.tag!=encounter_start::IntTag || reroute.tag!=encounter_start::BoolTag)return out;
    if(index.payload>=MaxRoute || reroute.payload>1)return out;
    out.valid=true;out.index=static_cast<std::uint32_t>(index.payload);out.reroute=reroute.payload==1;
    return out;
}
// Runs before the event goes on, so P2 hears as soon as possible. Never changes the call.
inline void ObserveStart(HookState& s,const StartArgs& args,std::uint64_t caller,const Run& run,std::uint64_t tick,std::uint64_t symbol) {
    if(!args.valid)return;
    s.broadcastSeen.fetch_add(1);
    if(RunGate(caller,run)!=Gate::Eligible){s.broadcastRefused.fetch_add(1);return;}
    s.trace.Observe(symbol,tick);
    s.trace.on.store(true);
    s.load.Start();
    s.posted.index.store(args.index);s.posted.reroute.store(args.reroute);s.posted.tick.store(tick);
    s.posted.count.fetch_add(1);
}

// P2: the same send native-encounter-start proved, for the index P1 sent. Called after the
// original native has returned. The handler runs inside Send and can reach the hook again;
// Begin has already moved the latch on, so AfterNative stops that call before it gets here.
template<class Natives> bool Attempt(HookState& s,Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
    const Run run=natives.Capture();
    auto gate=RunGate(caller,run);
    if(gate==Gate::Eligible) {
        if(natives.Paused())gate=Gate::Paused;
        else if(!natives.InHub())gate=Gate::NotInHub;
    }
    s.lastGate.store(gate);
    if(gate!=Gate::Eligible || !s.latch.Begin())return false;
    const bool firstSend=s.latch.Sends()==0;
    const auto start=natives.Tick();
    s.trace.Observe(symbol,start);
    s.trace.on.store(true);
    s.load.Start();
    const auto index=s.latch.Index();
    if(firstSend) {
        s.first.startTick.store(start);s.first.caller.store(caller);s.first.symbol.store(symbol);s.first.index.store(index);
        s.first.hubNode.store(run.hubNode);s.first.hubSubnode.store(run.hubSubnode);s.first.structure.store(run.structure);
        s.first.thread.store(natives.Thread());
    }
    EventArgs args(index);
    args.reroute.payload=s.latch.Reroute()?1:0;
    natives.Send(args.argv);
    const auto end=natives.Tick();
    if(firstSend)s.first.endTick.store(end);
    s.latch.Finish(end);
    return true;
}
template<class Natives> void AfterNative(HookState& s,Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
    s.hookCalls.fetch_add(1,std::memory_order_relaxed);
    if(s.trace.on.load(std::memory_order_relaxed))s.trace.Observe(symbol,natives.Tick());
    if(s.load.watching.load(std::memory_order_relaxed)) {
        if(!symbol)s.load.sawGap.store(true);
        else if(s.load.sawGap.load()){s.load.loadedTick.store(natives.Tick());s.load.watching.store(false);}
    }
    if(s.latch.Now()!=Phase::Armed)return;
    if(caller!=VmCallSite){s.otherCallerCalls.fetch_add(1);s.lastOtherCaller.store(caller);}
    Attempt(s,natives,caller,symbol);
}

// After the once-a-frame native: reads the game clock, and keeps it down while the network
// thread says so.
template<class Natives> void ApplyHold(HookState& s,Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
    if(caller!=VmCallSite || !symbol)return;
    const auto now=natives.Tick();
    if(now-s.clock.at.load(std::memory_order_relaxed)>=ClockReadMs) {
        s.clock.at.store(now,std::memory_order_relaxed);
        s.clock.seconds.store(std::bit_cast<std::uint32_t>(natives.GameClockNow()),std::memory_order_relaxed);
    }
    if(now>=s.hold.until.load(std::memory_order_relaxed))return; // until is 0 when nothing is asked for
    natives.SlowClock(std::bit_cast<float>(s.hold.rate.load(std::memory_order_relaxed)));
    s.hold.frames.fetch_add(1,std::memory_order_relaxed);
}
// The magazine a weapon ejects asks its art for a draw control, which is null when the art never
// loaded, and the game reads through it (the dev7 crash). The art is loaded first now, so this is
// only the second line of defence. There's nothing to mark on nothing, so nothing is lost.
template<class Original> void GuardDrawFlags(HookState& s,Original original,void* control,std::uint32_t flags) {
    if(!control){s.nullDrawControls.fetch_add(1,std::memory_order_relaxed);return;}
    original(control,flags);
}
// The darray-at hook, after its armed check. Returns true if the script should get
// `chosen` instead of the index it asked for. Exactly one call takes the pick.
template<class Natives> bool TakeSpawnPick(HookState& s,Natives& natives,std::uint64_t caller,std::uint32_t argc,std::uint64_t group,std::uint64_t requested,
    std::uint32_t seed,std::uint64_t tick,std::uint32_t& chosen) {
    if(caller!=VmCallSite || argc!=2 || !IsSpawnGroup(group))return false;
    bool expected=true;
    if(!s.spawn.armed.compare_exchange_strong(expected,false))return false;
    const auto count=natives.Count(group);
    std::uint64_t value{};
    auto valueAt=[&](std::uint32_t i,std::uint64_t& v){return natives.At(group,i,v);};
    s.spawn.group.store(group);s.spawn.count.store(count);s.spawn.requested.store(static_cast<std::uint32_t>(requested));s.spawn.tick.store(tick);
    if(requested>=count || !ChooseSpawn(seed,count,valueAt,chosen,value)){s.spawn.failed.fetch_add(1);return false;}
    s.spawn.chosen.store(chosen);s.spawn.value.store(value);
    return true;
}

// What the bridge says about itself, from its status file. Reading it leaves the bridge
// exactly as it was.
struct BridgeView {
    bool known{},ready{},armed{},encounter{},characterSettled{};
    std::uint64_t armRequests{},initialPlacements{},applied{},rangeRejections{};
    std::string state,phase,lastDisarm,character;
};
inline std::string_view JsonText(std::string_view json,std::string_view key) {
    return status_json::Text(json,key);
}
inline std::uint64_t JsonNumber(std::string_view json,std::string_view key) {
    return status_json::Number(json,key);
}
// At startup: is the last session's status worth keeping? One that saw no start has nothing a
// crash could have taken away, so it doesn't push out one that did.
inline bool StatusWorthKeeping(std::string_view json) {return JsonNumber(json,"startsTotal")>0;}
inline BridgeView ReadBridgeStatus(std::string_view json) {
    BridgeView b;
    b.state=JsonText(json,"state");
    if(b.state.empty())return b;
    b.known=true;
    b.phase=JsonText(json,"phase");b.lastDisarm=JsonText(json,"lastDisarmReason");
    b.ready=b.state=="ready_press_ctrl_shift_m";
    b.armed=b.state=="replicating_pose" || b.state=="armed_waiting_for_friend_to_arm" || b.state=="suspended_waiting_for_fresh_peer";
    b.encounter=b.phase=="encounter";
    b.character=JsonText(json,"appearanceState");
    // The friend's character is showing, or it's never going to.
    b.characterSettled=b.character=="remote_look_id_matches_p2" || b.character=="character_request_timed_out"
        || b.character=="look_resource_unavailable" || b.character=="appearance_fault" || b.character=="disabled";
    b.armRequests=JsonNumber(json,"armRequests");b.initialPlacements=JsonNumber(json,"initialPlacements");
    b.applied=JsonNumber(json,"applied");b.rangeRejections=JsonNumber(json,"rangeRejections");
    return b;
}

// After a start: whichever PC loads first waits for the other with its game clock almost stopped.
// Once both are in, the game clocks are compared: time since each PC's load, on the clock the wave
// timers count. dev6 showed time since load in real time isn't fair. A PC on a slower disk or a
// lower frame rate falls behind even after both started level. So the PC that was waiting stays
// held until they're level, the once. dev7 let either PC hold whenever it read ahead, and the two
// took turns, each reading the other through the network. After that, whichever gets ahead slows a
// little. Worker thread only. It takes no key press and no focus. The bridge arms itself once both
// are in.
// While that's going on, each PC is getting the friend's character and weapons ready on its P2, and
// that takes a while: the character can't change until 8 s after P2 spawned. So both PCs wait for it,
// the one that's behind once it has caught up, until each has heard the other is ready or the limit
// runs out. They then start together.
inline constexpr std::uint64_t SettleMs=1000,PickedSettleMs=200; // past the setup script's spawn pick and teleport
inline constexpr std::uint64_t MaxHoldMs=180000;  // never wait for a PC that isn't coming
inline constexpr std::uint64_t EntryWaitMs=660000; // an arrived PC's steps outlast the friend's load and the entry limit after it
inline constexpr std::uint64_t EvenUpMaxMs=5000;  // the most a PC stays held after both are in
inline constexpr std::uint64_t EvenGraceMs=1500;  // and the most it waits for the other's first clock reading
inline constexpr std::uint64_t ReadyMaxMs=20000;  // the most both wait for the characters and weapons
inline constexpr std::uint64_t MinLoadMs=2000;
inline constexpr std::uint64_t HoldRenewMs=500;
inline constexpr std::uint64_t ClockCheckMs=500;
inline constexpr std::uint64_t TrimBudgetMs=60000; // the most a PC slows in one encounter
inline constexpr float HoldClock=0.01f;           // ss-modifier-slow-time-headshot calls the same native
inline constexpr float TrimClock=0.75f;
// A level pair still reads about 50 ms apart: a page's age and its time on the wire.
inline constexpr std::int64_t EvenLeadMs=120,TrimStartMs=300,TrimStopMs=120;
struct BarrierInputs {
    std::uint64_t now{};
    std::uint32_t seq{};
    bool following{},loaded{},peerPresent{},peerLoaded{},paused{},characterReady{},weaponsReady{},peerReady{};
    std::uint64_t spawnPickedAt{};
    bool clockKnown{},peerClockKnown{};
    float clock{};
    std::int64_t peerElapsedMs{};
    const BridgeView* bridge{};
};
class Barrier {
    std::uint32_t seq_{};
    std::uint64_t loadedAt_{},bothAt_{},heldAt_{},holdSince_{},releasedAt_{},armedAt_{},lastStep_{},trimMs_{},trims_{},
        characterAt_{},weaponsAt_{},peerReadyAt_{},readyEndedAt_{};
    std::int64_t elapsedMs_{},leadMs_{},largestLeadMs_{};
    float clockAtLoad_{},clockAtHold_{};
    bool baseKnown_{},holding_{},trimming_{},armDone_{},clockDeaf_{},clockChecked_{},leadKnown_{},holdClockKnown_{},evened_{},sawEncounter_{},left_{},
        readyHere_{},caughtUp_{},readyEnded_{},readyTimedOut_{};
public:
    std::uint32_t Seq() const {return seq_;}
    std::uint64_t LoadedAt() const {return loadedAt_;}
    std::uint64_t BothAt() const {return bothAt_;}
    std::uint64_t HeldAt() const {return heldAt_;}
    std::uint64_t ReleasedAt() const {return releasedAt_;}
    std::uint64_t ArmedAt() const {return armedAt_;}
    std::uint64_t TrimMs() const {return trimMs_;}
    std::uint64_t Trims() const {return trims_;}
    std::int64_t LeadMs() const {return leadKnown_?leadMs_:0;}
    std::int64_t LargestLeadMs() const {return largestLeadMs_;}
    std::int64_t ElapsedMs() const {return elapsedMs_;}
    bool ElapsedKnown() const {return baseKnown_ && !clockDeaf_;}
    // Whether this PC's clock says anything about the fight: not once it has left the encounter.
    bool Comparable() const {return loadedAt_ && ElapsedKnown() && !left_;}
    bool Holding() const {return holding_;}
    bool Trimming() const {return trimming_;}
    bool ArmDone() const {return armDone_;}
    bool ClockDeaf() const {return clockDeaf_;}
    // Once this PC has shown the friend's character and weapons together. It stays said.
    bool ReadyHere() const {return readyHere_;}
    bool ReadyTimedOut() const {return readyTimedOut_;}
    std::uint64_t CharacterAt() const {return characterAt_;}
    std::uint64_t WeaponsAt() const {return weaponsAt_;}
    std::uint64_t PeerReadyAt() const {return peerReadyAt_;}
    std::uint64_t ReadyEndedAt() const {return readyEndedAt_;}
    // What the game clock should run at; nothing asked for is 0.
    float Rate() const {return holding_?HoldClock:trimming_?TrimClock:0.0f;}
    void Step(const BarrierInputs& in) {
        if(in.seq!=seq_){*this={};seq_=in.seq;}
        if(!seq_ || !in.bridge)return;
        const auto now=in.now;
        if(in.loaded && !loadedAt_)loadedAt_=now;
        if(loadedAt_ && !baseKnown_ && in.clockKnown){baseKnown_=true;clockAtLoad_=in.clock;}
        if(baseKnown_ && in.clockKnown)elapsedMs_=static_cast<std::int64_t>((in.clock-clockAtLoad_)*1000.0f);
        if(in.following && loadedAt_ && in.peerLoaded && !bothAt_)bothAt_=now;
        if(in.bridge->encounter)sawEncounter_=true;
        left_=sawEncounter_ && in.bridge->known && !in.bridge->encounter;
        leadKnown_=bothAt_ && Comparable() && in.peerClockKnown;
        if(leadKnown_) {
            leadMs_=elapsedMs_-in.peerElapsedMs;
            largestLeadMs_=(std::max)(largestLeadMs_,leadMs_);
        }
        const bool settled=loadedAt_ && (in.spawnPickedAt>=loadedAt_?now-in.spawnPickedAt>=PickedSettleMs:now-loadedAt_>=SettleMs);
        const bool waiting=!bothAt_ && in.peerPresent;
        if(bothAt_) {
            // Stale from the hub until the bridge says encounter.
            const bool character=in.characterReady && in.bridge->encounter;
            if(character && !characterAt_)characterAt_=now;
            if(in.weaponsReady && !weaponsAt_)weaponsAt_=now;
            if(in.peerReady && !peerReadyAt_)peerReadyAt_=now;
            if(character && in.weaponsReady)readyHere_=true;
            const bool ready=readyHere_ && peerReadyAt_;
            const bool expired=now-bothAt_>=ReadyMaxMs;
            if(!readyEnded_ && (ready || expired || clockDeaf_ || !in.peerPresent)) {
                readyEnded_=true;readyEndedAt_=now;readyTimedOut_=!ready && expired;
            }
            // A PC that's behind runs till it has caught up, and that's latched: while both are held
            // their readings of each other sit inside the network's lag.
            if(!caughtUp_)caughtUp_=leadKnown_?leadMs_>=-EvenLeadMs:now-bothAt_>=EvenGraceMs;
        }
        const bool readying=bothAt_ && !readyEnded_ && (caughtUp_ || (holding_ && !leadKnown_));
        // Only a PC still held when the wait ends evens up. Once it lets go, that's it.
        if(readyEnded_ && !holding_)evened_=true;
        const bool evening=readyEnded_ && !evened_ && !clockDeaf_ && now-readyEndedAt_<EvenUpMaxMs && (leadKnown_?leadMs_>EvenLeadMs:now-bothAt_<EvenGraceMs);
        // The entry wait ends the session when the friend isn't coming. A limit here let go of
        // a long wait first, and the clocks were never lined up. The other two have their own.
        const bool want=in.following && settled && (waiting || readying || evening);
        if(want && !holding_) {
            holding_=true;holdClockKnown_=false;
            if(!heldAt_)heldAt_=now;
        } else if(!want && holding_){holding_=false;releasedAt_=now;}
        // A clock the hold doesn't slow can't be compared: both PCs just start together.
        if(holding_ && in.clockKnown && !holdClockKnown_){holdClockKnown_=true;holdSince_=now;clockAtHold_=in.clock;}
        if(holding_ && !clockChecked_ && in.clockKnown && now-holdSince_>=ClockCheckMs) {
            clockChecked_=true;
            clockDeaf_=(in.clock-clockAtHold_)*1000.0f>static_cast<float>(now-holdSince_)/2.0f;
        }
        const bool mayTrim=bothAt_ && !holding_ && leadKnown_ && !in.paused && trimMs_<TrimBudgetMs;
        if(trimming_) {
            if(lastStep_ && now>lastStep_)trimMs_+=now-lastStep_;
            if(!mayTrim || leadMs_<TrimStopMs)trimming_=false;
        } else if(mayTrim && leadMs_>=TrimStartMs){trimming_=true;++trims_;}
        lastStep_=now;
        if(in.bridge->armed) {
            if(!armDone_)armedAt_=now;
            armDone_=true;
        }
    }
};

struct NetCounters {
    std::atomic<std::uint64_t> sent{},sendFailed{},received{},badSize{},badMac{},badForm{},wrongPeer{};
};
inline std::string DigestHex(const Digest& d) {
    static constexpr char digits[]="0123456789abcdef";
    std::string out;out.reserve(64);
    for(auto b:d){out+=digits[b>>4];out+=digits[b&0xf];}
    return out;
}
inline bool DigestFromHex(std::string_view text,Digest& out) {
    if(text.size()!=64)return false;
    auto digit=[](char c)->int {
        if(c>='0' && c<='9')return c-'0';
        if(c>='a' && c<='f')return c-'a'+10;
        return -1;
    };
    Digest d{};
    for(std::size_t i=0;i<d.size();++i) {
        const int high=digit(text[i*2]),low=digit(text[i*2+1]);
        if(high<0 || low<0)return false;
        d[i]=static_cast<std::uint8_t>(high*16+low);
    }
    out=d;
    return true;
}
// No address, port or key is ever written here: this file gets sent between players.
inline std::string StatusJson(const Session& s,const HookState& h,const NetCounters& n,const BoardState& board,std::string_view state,unsigned long pid,std::uint64_t now,
    const Barrier& barrier={},const BridgeView& bridge={},const CreationView& creation={},std::string_view enemies="{}",std::string_view friendly="{}") {
    const auto num=[](std::uint64_t v){return std::to_string(v);};
    const bool peer=s.PeerPresent(now);
    const bool boardsMatch=board.known && s.PeerBoard().known && board.digest==s.PeerBoard().digest;
    std::string out="{\"kind\":\"encounter-join-diagnostic-v1\",\"state\":\"";out+=state;
    out+="\",\"pid\":"+num(pid)+",\"joinReady\":false,\"role\":\"";out+=s.GetRole()==Role::Host?"host":"join";
    out+="\",\"boot\":"+Hex(s.Boot())+",\"peerPresent\":";out+=peer?"true":"false";
    out+=",\"peerSeenAgoMs\":"+(s.PeerBoot()?num(now-s.PeerSeen()):std::string("null"))+",\"peerActive\":";out+=s.PeerActive()?"true":"false";
    out+=",\"sameRole\":";out+=s.SameRole()?"true":"false";
    out+=",\"boardKnown\":";out+=board.known?"true":"false";
    out+=",\"board\":\""+(board.known?DigestHex(board.digest):std::string())+"\",\"encounters\":"+num(board.encounters);
    out+=",\"peerBoard\":\""+(s.PeerBoard().known?DigestHex(s.PeerBoard().digest):std::string())+"\",\"boardsMatch\":";out+=boardsMatch?"true":"false";
    out+=",\"phase\":\"";out+=PhaseName(h.latch.Now());
    out+="\",\"sends\":"+num(h.latch.Sends())+",\"lastGate\":\""+GateName(h.lastGate.load())+"\",\"hookCalls\":"+num(h.hookCalls.load())
        +",\"otherCallerCalls\":"+num(h.otherCallerCalls.load())+",\"broadcastSeen\":"+num(h.broadcastSeen.load())+",\"broadcastRefused\":"+num(h.broadcastRefused.load());
    out+=",\"net\":{\"sent\":"+num(n.sent.load())+",\"sendFailed\":"+num(n.sendFailed.load())+",\"received\":"+num(n.received.load())
        +",\"badSize\":"+num(n.badSize.load())+",\"badMac\":"+num(n.badMac.load())+",\"badForm\":"+num(n.badForm.load())+",\"wrongPeer\":"+num(n.wrongPeer.load())
        +",\"ignored\":"+num(s.ignored)+",\"stale\":"+num(s.stale)+",\"replays\":"+num(s.replays)+'}';
    out+=",\"startsTotal\":"+num(s.Total())+",\"starts\":[";
    const unsigned first=s.Total()>8?s.Total()-8:0;
    for(unsigned i=first;i<s.Total();++i) {
        const auto& r=s.Record(i);
        out+=(i==first?"":",");
        out+="{\"seq\":"+num(r.seq)+",\"index\":"+num(r.index)+",\"reroute\":";out+=r.reroute?"true":"false";
        out+=",\"verdict\":\"";out+=VerdictName(r.verdict);
        out+="\",\"timedOut\":";out+=r.timedOut?"true":"false";
        out+=",\"firstTick\":"+num(r.firstTick)+",\"replyTick\":"+num(r.replyTick)+",\"sent\":"+num(r.sent)+'}';
    }
    out+=']';
    if(h.first.startTick.load()) {
        out+=",\"firstSend\":{\"startTick\":"+num(h.first.startTick.load())+",\"endTick\":"+num(h.first.endTick.load())+",\"index\":"+num(h.first.index.load())
            +",\"thread\":"+num(h.first.thread.load())+",\"caller\":"+Hex(h.first.caller.load())+",\"taskSymbol\":"+Hex(h.first.symbol.load())
            +",\"hubNode\":"+Hex(h.first.hubNode.load())+",\"hubSubnode\":"+Hex(h.first.hubSubnode.load())+",\"structure\":"+Hex(h.first.structure.load())+'}';
    }
    const auto spawnValue=h.spawn.value.load(),peerSpawn=s.PeerProgress().spawn;
    out+=",\"spawn\":{\"armed\":";out+=h.spawn.armed.load()?"true":"false";
    out+=",\"group\":"+Hex(h.spawn.group.load())+",\"count\":"+num(h.spawn.count.load())+",\"requested\":"+num(h.spawn.requested.load())
        +",\"chosen\":"+num(h.spawn.chosen.load())+",\"failed\":"+num(h.spawn.failed.load())+",\"tick\":"+num(h.spawn.tick.load())
        +",\"spawner\":"+Hex(spawnValue)+",\"peerSpawner\":"+Hex(peerSpawn)+",\"match\":";
    out+=spawnValue && spawnValue==peerSpawn?"true":"false";
    out+="},\"barrier\":{\"seq\":"+num(barrier.Seq())+",\"loadedTick\":"+num(barrier.LoadedAt())+",\"bothLoadedTick\":"+num(barrier.BothAt())
        +",\"heldTick\":"+num(barrier.HeldAt())+",\"releasedTick\":"+num(barrier.ReleasedAt())+",\"holdFrames\":"+num(h.hold.frames.load())
        +",\"holding\":";out+=barrier.Holding()?"true":"false";
    out+=",\"elapsedMs\":"+std::to_string(barrier.ElapsedMs())+",\"leadMs\":"+std::to_string(barrier.LeadMs())+",\"largestLeadMs\":"+std::to_string(barrier.LargestLeadMs())
        +",\"trims\":"+num(barrier.Trims())+",\"trimMs\":"+num(barrier.TrimMs())+",\"clockDeaf\":";out+=barrier.ClockDeaf()?"true":"false";
    out+=",\"characterReadyTick\":"+num(barrier.CharacterAt())+",\"weaponsReadyTick\":"+num(barrier.WeaponsAt())+",\"peerReadyTick\":"+num(barrier.PeerReadyAt())
        +",\"readyEndedTick\":"+num(barrier.ReadyEndedAt())+",\"readyTimedOut\":";out+=barrier.ReadyTimedOut()?"true":"false";
    out+=",\"armDone\":";out+=barrier.ArmDone()?"true":"false";
    out+=",\"armedTick\":"+num(barrier.ArmedAt())+",\"peerLoaded\":";out+=s.PeerProgress().loaded?"true":"false";
    out+="},\"bridge\":{\"known\":";out+=bridge.known?"true":"false";
    out+=",\"state\":\""+bridge.state+"\",\"phase\":\""+bridge.phase+"\",\"character\":\""+bridge.character+"\",\"lastDisarm\":\""+bridge.lastDisarm+"\",\"armRequests\":"+num(bridge.armRequests)
        +",\"initialPlacements\":"+num(bridge.initialPlacements)+",\"applied\":"+num(bridge.applied)+",\"rangeRejections\":"+num(bridge.rangeRejections)+'}';
    out+=",\"rules\":{\"held\":"+Hex(s.RulesId())+",\"peer\":"+Hex(s.PeerRulesId())+",\"current\":";out+=s.RulesCurrent()?"true":"false";
    out+=",\"seedForced\":"+num(h.rules.seedForced.load())+",\"lastSeedAsked\":"+num(h.rules.lastSeedAsked.load())+",\"lastSeedUsed\":"+num(h.rules.lastSeedUsed.load())
        +",\"applied\":"+num(h.rules.applied.load())+",\"notApplied\":"+num(h.rules.notApplied.load())+",\"reason\":\""+ApplyReasonName(h.rules.reason.load())
        +"\",\"scalarsChanged\":";out+=h.rules.scalars.load()?"true":"false";
    out+=",\"filtersChanged\":";out+=h.rules.filters.load()?"true":"false";
    out+=",\"presetChanged\":";out+=h.rules.preset.load()?"true":"false";
    out+=",\"axesChanged\":";out+=h.rules.axes.load()?"true":"false";
    out+=",\"choicesChanged\":"+num(h.rules.choices.load())+",\"choicesMissing\":"+num(h.rules.missing.load())+",\"choicesExtra\":"+num(h.rules.extra.load())+'}';
    out+=",\"creation\":{\"count\":"+num(creation.count)+",\"removal\":"+num(creation.removal)+",\"removalReason\":"+num(creation.removalReason)+",\"planned\":"+num(creation.planned)
        +",\"removeCalls\":"+num(creation.removeCalls)+",\"restoreCalls\":"+num(creation.restoreCalls)+",\"buddyKeys\":"+num(creation.buddyKeys)+",\"encounters\":"+num(creation.encounters)
        +",\"readback\":";out+=creation.readback?"true":"false";
    out+=",\"portable\":";out+=creation.portable?"true":"false";
    out+=",\"matchesRules\":";out+=creation.matchesRules?"true":"false";
    out+=",\"character\":"+std::to_string(creation.character)+",\"seed\":"+num(creation.seed)+",\"mode\":"+num(creation.mode)+",\"preset\":"+std::to_string(creation.preset)
        +",\"elapsedMicros\":"+num(creation.elapsedMicros)+",\"boardImport\":"+num(creation.boardImport)
        +",\"boardImportReason\":"+num(creation.boardImportReason)+",\"boardImportRoute\":"+num(creation.boardImportRoute)
        +",\"boardImportWrites\":"+num(creation.boardImportWrites)+",\"boardImportArrays\":"+num(creation.boardImportArrays)
        +",\"boardImportRestores\":"+num(creation.boardImportRestores)+",\"boardSha256\":\""+creation.boardSha256+"\"}";
    out+=",\"enemies\":";out+=enemies;
    out+=",\"friend\":";out+=friendly;
    out+=",\"nullDrawControls\":"+num(h.nullDrawControls.load());
    out+=",\"taskChangesTotal\":"+num(h.trace.Total())+",\"taskChanges\":[";
    bool firstChange=true;
    for(std::size_t i=0;i<h.trace.Total() && i<h.trace.Size();++i) {
        const auto& e=h.trace.At(i);
        if(!e.ready.load())continue;
        out+=(firstChange?"":",");firstChange=false;
        out+="{\"tick\":"+num(e.tick.load())+",\"symbol\":"+Hex(e.symbol.load())+'}';
    }
    out+="]}";
    return out;
}
inline bool OtherDiagnosticFinishedHooking(std::string_view status,unsigned long pid) {
    return encounter_start::OtherDiagnosticFinishedHooking(status,pid);
}
}
