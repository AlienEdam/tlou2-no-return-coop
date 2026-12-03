#pragma once
// Method6 r15: observe-only melee and death log for the interaction layer. Pure part: native
// addresses/pins, party classification, transition rule, event ring and JSON.
// Evidence: research/native-animation-state-20261112/method6-enemy-research-20261117/INTERACTION-EVENTS-RESEARCH.txt
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "solo_moves.hpp"
#include "stage_moves.hpp"
#include "grab_moves.hpp"
#include "process_lock.hpp"
#include "melee_journal.hpp" // r52
#include "attack_moves.hpp"
#include "attack_phases.hpp" // r89
#include "finisher_frames.hpp"

namespace nr_enemy::interaction {
using Clock=std::uint64_t;
// Read-only script natives (out, argc, args, context); each takes one character id.
// r18: fnvTail covers bytes 5..40, so a prologue another mod relayed (E9 jmp, e.g. T2R.ModClient on npc-make-aware-of) still matches.
struct Query {std::uintptr_t rva;std::uint64_t fnv40,fnvTail;};
inline std::uint64_t Fnv(const unsigned char* p,std::size_t n){std::uint64_t h=0xcbf29ce484222325ULL;for(std::size_t i=0;i<n;++i)h=(h^p[i])*0x100000001b3ULL;return h;}
// 0 mismatch, 1 exact, 2 relayed by another hook.
inline int PinMatch(const Query& q,const std::array<unsigned char,40>& head){if(Fnv(head.data(),40)==q.fnv40)return 1;if(head[0]==0xe9&&Fnv(head.data()+5,35)==q.fnvTail)return 2;return 0;}
inline constexpr Query ActionName{0xe7c350,0xecec5d9eb0d8d3c8ULL,0xee4a28f450bc1ca7ULL},Attacker{0xe7c4a0,0x2fde138fb14035a1ULL,0xcc79d35302c94193ULL},
    Defender{0xe7c550,0xffa66980b8ebda3cULL,0x72648b2fda791e46ULL},Attack{0xe7c3f0,0x6ece0cfe94847862ULL,0xdfc8c9e20d6c14f0ULL},DeathReason{0x6440a0,0xac3307dac913c307ULL,0xac5a9dfd47d826ceULL};
// r17 awareness: npc-make-aware-of (npc, entity, value), npc-is-aware-of? (npc, entity), npc-in-combat? (npc).
// r33: cancel-melee-action (character): cancels the character's current melee action (melee controller vtable+0xe90, 0xed8680).
inline constexpr Query CancelMelee{0xe6af90,0x987bce1149092705ULL,0x626e997f7d1b0151ULL};
inline constexpr Query MakeAware{0x641130,0x94b1b5289d006c74ULL,0xcdd1998a63181cc3ULL},IsAware{0x63eb30,0xf1ef71147d9ff1b8ULL,0xb64aec1fa29f4969ULL},
    InCombat{0x63dfe0,0x951ef7eb33032bcfULL,0x534688fbdab417e0ULL};
// r18: melee features need 0..6, awareness needs 7..9; each group is enabled on its own.
inline constexpr std::array<Query,10> Queries{ActionName,Attacker,Defender,Attack,DeathReason,Query{0xe79ec0,0x716ef03ff791eac9ULL,0x6f28d2c39376f5aeULL},
    Query{0xd45510,0xb2eb342a060046aaULL,0xd1ba2be17718ee25ULL},MakeAware,IsAware,InCombat};
inline constexpr unsigned MeleeQueries=7;
// r23: ProcessMgr lock check (process_lock.hpp): singleton getter, in-job test, job id, owner-word lock, and the
// LookupProcessHandleByUserId call site that shows the lock at ProcessMgr+0x180. Any mismatch: no melee start runs.
inline constexpr std::array<Query,5> LockQueries{Query{0x1270a80,0x532f87bf621b4c7eULL,0xedb775db9adda976ULL},Query{0x1237ac0,0xaa5aad9aeaf9c843ULL,0xf8adb193ba0b1978ULL},Query{0x1235a20,0xea555b96fc5da704ULL,0x9d6d8a3660f20909ULL},Query{0x124f0e0,0x2b8eeb5213f46f0dULL,0x35d681ca9e71e0f8ULL},Query{0x1449f5f,0x77d4275583638074ULL,0x6741bc4475f8bd50ULL}};
enum Role : std::uint8_t {RoleNone=0,RoleEnemy=1,RoleLocalPlayer=2,RoleOtherPlayer=3,RoleOther=4};
struct Party {std::uint8_t role{};std::uint64_t spawner{};std::uint16_t occurrence{};bool operator==(const Party&)const=default;};
enum Kind : std::uint8_t {KindStart=1,KindChange=2,KindEnd=3,KindDeath=4,KindReplay=5,KindReplayFailed=6};
inline constexpr std::uintptr_t StartMeleeRva=0xe79ec0,LocatorRva=0xd45510; // r16 host replay (pinned with the queries)
struct Event {Clock at{};std::uint8_t kind{};Party subject{},attacker{},defender{};std::uint64_t name{},attack{},reason{};};
// 0: unchanged; otherwise how the polled melee action name moved.
inline std::uint8_t Transition(std::uint64_t before,std::uint64_t now){
    if(before==now)return 0;if(!before)return KindStart;if(!now)return KindEnd;return KindChange;}
// r20: enemy melee reason = player (0 none/1 P1/2 P2) | 0x100 change | 0x200 player taken from npc-get-target. The game
// reports the melee defender only from the -hit step on, so until then the attack's target is the enemy's AI target.
inline constexpr std::uint64_t ReasonChange=0x100,ReasonAiTarget=0x200;
inline std::uint64_t EnemyMeleeReason(std::uint64_t meleeDefender,std::uint64_t aiTarget,bool change){
    const auto who=meleeDefender?meleeDefender:aiTarget;return who|(change?ReasonChange:0)|(!meleeDefender&&aiTarget?ReasonAiTarget:0);}
// r20 client: start-melee-action is only ever called on a copy with this player as the defender. Started with no defender
// it hung P2's game twice (r18 right after a -hit start, r19 inside the start of a runner idle-enter).
// r22: and only with the attack's SWING stage (StageMoves). Every in-call hang (r19, r20, r21 probe 2) was an entry move
// ("-enter", grab entry); r18 hung right after a "-hit" start; r21 probe 3's swing-stage starts returned and played.
// Only on a copy this PC controls (its own AI is not attacking here; LandHits lands the host's hits on it).
// r24: every attack stage of AttackMoves (approach, opening and swing; never -hit or grabs), aimed at P2 (defender: this
// player) or at P1 (defender: P1's character on this PC). Without it the copy is moved by the stream with no animation (slides).
enum class CopyStart : std::uint8_t {Start,NotMine,Busy,NotStage,NotControlled};
inline CopyStart DecideCopyStart(std::uint64_t reason,bool haveLocal,bool haveOther,std::uint64_t name,bool copyBusy,bool controlled){
    const auto who=reason&0xff;
    if(!who&&SporeStage(name)&&haveOther&&controlled)return copyBusy?CopyStart::Busy:CopyStart::Start;
    if(!((who==2&&haveLocal)||(who==1&&haveOther)))return CopyStart::NotMine;
    // r30: grab stages too; a connecting grab starts even while the copy is busy with its lunge.
    const bool grab=GrabMove(name);
    if(!AttackMove(name)&&!grab)return CopyStart::NotStage;if(!controlled)return CopyStart::NotControlled;
    if(grab&&GrabConnect(name))return CopyStart::Start;
    return copyBusy?CopyStart::Busy:CopyStart::Start;}
// r89 (r88 play: 16 of P1's 56 runner records were refused as Busy, every combo windup and the next windup after a strike,
// so the copy ran every other attack and P2's game saw no incoming attack: 12 normal dodges against 6 contextual ones): r34's
// chain rule at both checks. A copy only playing P1's previous attack (or idle inside its swing window) takes the next attack at
// once. It stays busy for this player's own fight with it or a grab this player owns (PlayerOwns), for a move that is not P1's
// attack such as a hit pair (Other), and for the same attack moving on by itself (SamePhase: the record is what the copy plays,
// or the stage its -idle-enter leads to). chain=false is r88's drain: any local action or swing window is busy.
enum class CopyBusyWhy:std::uint8_t{Free,Chained,SamePhase,Other,PlayerOwns};
inline CopyBusyWhy CopyBusyFor(std::uint64_t current,bool inSwingWindow,bool playerOwns,std::uint64_t name,bool chain){
    if(!current&&!inSwingWindow)return CopyBusyWhy::Free;
    if(playerOwns)return CopyBusyWhy::PlayerOwns;
    if(current&&!AttackMove(current)&&!GrabMove(current))return CopyBusyWhy::Other;
    if(current&&(current==name||NativeNextPhase(current)==name))return CopyBusyWhy::SamePhase;
    return chain?CopyBusyWhy::Chained:CopyBusyWhy::Other;}
inline bool CopyBusy(CopyBusyWhy why){return why!=CopyBusyWhy::Free&&why!=CopyBusyWhy::Chained;}
class Log {
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Event,160> ring_{};unsigned next_{};
public:
    std::atomic<std::uint64_t> copyAlignTarget{},copyAlignRefused{},copyAlignPlain{}; // r27
    std::atomic<std::uint64_t> fightRefreshes{}; // r30
    std::atomic<std::uint64_t> grabsSent{},grabsReplayed{},grabReplayFailed{},grabReplayNoEnemy{}; // r31
    // r33 host: own action cancelled before a grab start, starts the native refused (answer 0), stages left to a grab already
    // running here, starts checked later (verified = the zombie's action became a grab stage), retries, give-ups.
    std::atomic<std::uint64_t> grabCancels{},grabStartRefused{},grabAlready{},grabVerified{},grabUnverified{},grabRetries{},grabCheckOverflow{},grabLastOwn{};
    std::atomic<bool> pinnedCancel{};
    std::atomic<std::uint64_t> alignWall{}; // r33 client: wall-move frames accepted beyond MaxFromDefender
    // r34: P2 attacks chained on a copy still in P1's previous attack; copies held off the stream for a replayed attack;
    // host: grab records no longer started (they crashed P1 in r32/r33; P2's struggle comes as animation beats).
    std::atomic<std::uint64_t> enemyMeleeSamePhase{}; // r89: P1 record for the stage the copy plays or moves on to by itself
    std::atomic<std::uint64_t> enemyMeleeChained{},copyAttackHolds{},grabRecordsIgnored{},enemyMeleeFar{},enemyMeleeInReach{},copyBusyHolds{},replaySkippedStruggle{},replaySkippedParry{}; // r36 copyBusyHolds, r37 replaySkippedStruggle, r38 replaySkippedParry
    std::atomic<std::uint64_t> polls{},queryFailed{},starts{},ends{},deaths{},pinsChecked{},pinsFailed{},sentMelee{},replayed{},replayFailed{},replayNoEnemy{},replayNoPeer{},alignSent{},alignNoSelf{},alignNoController{},alignTooFar{},alignStale{},replayRelative{},replayDefender{},replayRefused{},replayPlain{},
        enemyMeleeSent{},enemyMeleeReplayed{},enemyMeleeFailed{},enemyMeleeNoCopy{},enemyMeleeSkipped{},enemyMeleeOnPlayer{},enemyMeleeNotMine{},enemyMeleeBusy{},enemyMeleeAiTarget{},enemyMeleeHeld{},enemyMeleeUncontrolled{},enemyMeleeOnOther{},startsQueued{},startsExpired{},startsOverflow{},startsAfterWait{},startWaitMaxMs{},lockFree{},lockMine{},lockOther{},lockUnknown{},combatSent{},combatReceived{},awareCalls{},awareAlready{},awareFailed{},awareAfter{};
    std::atomic<bool> pinned{},pinnedMelee{},pinnedAware{},pinnedLock{};std::atomic<std::uint64_t> pinsRelayed{};std::atomic<std::uint32_t> failedRva{};std::atomic<std::uint64_t> failedHead{};
    void Add(const Event& e){AcquireSRWLockExclusive(&lock_);ring_[next_++%ring_.size()]=e;ReleaseSRWLockExclusive(&lock_);
        if(nr_journal::file!=INVALID_HANDLE_VALUE)nr_journal::Line("interaction","\"event\":%s",EventJson(e).c_str()); // r52
        if(e.kind==KindStart)++starts;else if(e.kind==KindEnd)++ends;else if(e.kind==KindDeath)++deaths;}
    static std::string Hex(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
    static std::string PartyJson(const Party& p){
        static constexpr const char* names[]{"none","enemy","localPlayer","otherPlayer","other"};
        std::string o="{\"role\":\"";o+=p.role<5?names[p.role]:"?";o+="\"";
        if(p.role==RoleEnemy)o+=",\"spawner\":\""+Hex(p.spawner)+"\",\"occurrence\":"+std::to_string(p.occurrence);
        return o+"}";
    }
    static std::string EventJson(const Event& e){
        static constexpr const char* kinds[]{"?","start","change","end","death","replay","replayFailed"};
        std::string o="{\"atMs\":"+std::to_string(e.at)+",\"kind\":\"";o+=e.kind<7?kinds[e.kind]:"?";
        o+="\",\"subject\":"+PartyJson(e.subject);
        if(e.kind==KindDeath)o+=",\"reason\":\""+Hex(e.reason)+"\"";
        else o+=",\"name\":\""+Hex(e.name)+"\",\"attack\":\""+Hex(e.attack)+"\",\"attacker\":"+PartyJson(e.attacker)+",\"defender\":"+PartyJson(e.defender);
        if(e.kind==KindReplay||e.kind==KindReplayFailed)o+=",\"answer\":\""+Hex(e.reason)+"\""; // r33
        return o+"}";
    }
    std::string Json(){
        std::array<Event,160> r{};unsigned next{};AcquireSRWLockShared(&lock_);r=ring_;next=next_;ReleaseSRWLockShared(&lock_);
        auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        char fb[80]{};std::snprintf(fb,sizeof fb,"\"0x%x\",\"failedHead\":\"%016llx\"",static_cast<unsigned>(failedRva.load()),static_cast<unsigned long long>(failedHead.load()));
        std::string o="{\"pinned\":"+std::string(pinned.load()?"true":"false")+",\"pinnedMelee\":"+std::string(pinnedMelee.load()?"true":"false")
            +",\"pinnedAware\":"+std::string(pinnedAware.load()?"true":"false")+",\"pinnedLock\":"+std::string(pinnedLock.load()?"true":"false")+",\"pinsRelayed\":"+n(pinsRelayed)+",\"failedRva\":"+fb+",\"pinsChecked\":"+n(pinsChecked)+",\"pinsFailed\":"+n(pinsFailed)+",\"polls\":"+n(polls)
            +",\"queryFailed\":"+n(queryFailed)+",\"starts\":"+n(starts)+",\"ends\":"+n(ends)+",\"deaths\":"+n(deaths)+",\"sentMelee\":"+n(sentMelee)
            +",\"replayed\":"+n(replayed)+",\"replayFailed\":"+n(replayFailed)+",\"replayNoEnemy\":"+n(replayNoEnemy)+",\"replayNoPeer\":"+n(replayNoPeer)
            +",\"alignSent\":"+n(alignSent)+",\"alignNoSelf\":"+n(alignNoSelf)+",\"alignNoController\":"+n(alignNoController)+",\"alignTooFar\":"+n(alignTooFar)+",\"alignStale\":"+n(alignStale)
            +",\"replayRelative\":"+n(replayRelative)+",\"replayDefender\":"+n(replayDefender)+",\"replayRefused\":"+n(replayRefused)+",\"replayPlain\":"+n(replayPlain)
            +",\"enemyMeleeSent\":"+n(enemyMeleeSent)+",\"enemyMeleeReplayed\":"+n(enemyMeleeReplayed)+",\"enemyMeleeFailed\":"+n(enemyMeleeFailed)+",\"enemyMeleeNoCopy\":"+n(enemyMeleeNoCopy)+",\"enemyMeleeSkipped\":"+n(enemyMeleeSkipped)+",\"enemyMeleeOnPlayer\":"+n(enemyMeleeOnPlayer)+",\"enemyMeleeNotMine\":"+n(enemyMeleeNotMine)+",\"enemyMeleeBusy\":"+n(enemyMeleeBusy)+",\"enemyMeleeAiTarget\":"+n(enemyMeleeAiTarget)+",\"enemyMeleeHeld\":"+n(enemyMeleeHeld)+",\"enemyMeleeUncontrolled\":"+n(enemyMeleeUncontrolled)+",\"enemyMeleeOnOther\":"+n(enemyMeleeOnOther)+",\"finisherFrames\":"+frames::recorder.Json()+",\"strikes\":"+frames::strikes.Json()+",\"slides\":"+frames::slides.Json()+",\"replayContext\":"+frames::replayContext.Json()
            +",\"fightRefreshes\":"+n(fightRefreshes)+",\"grabsSent\":"+n(grabsSent)+",\"grabsReplayed\":"+n(grabsReplayed)+",\"grabReplayFailed\":"+n(grabReplayFailed)+",\"grabReplayNoEnemy\":"+n(grabReplayNoEnemy)+",\"grabCancels\":"+n(grabCancels)+",\"grabStartRefused\":"+n(grabStartRefused)+",\"grabAlready\":"+n(grabAlready)
            +",\"grabVerified\":"+n(grabVerified)+",\"grabUnverified\":"+n(grabUnverified)+",\"grabRetries\":"+n(grabRetries)+",\"grabCheckOverflow\":"+n(grabCheckOverflow)
            +",\"grabLastOwn\":\""+Hex(grabLastOwn.load())+"\",\"pinnedCancel\":"+std::string(pinnedCancel.load()?"true":"false")+",\"alignWall\":"+n(alignWall)+",\"enemyMeleeChained\":"+n(enemyMeleeChained)+",\"enemyMeleeSamePhase\":"+n(enemyMeleeSamePhase)+",\"copyAttackHolds\":"+n(copyAttackHolds)+",\"grabRecordsIgnored\":"+n(grabRecordsIgnored)+",\"enemyMeleeFar\":"+n(enemyMeleeFar)+",\"enemyMeleeInReach\":"+n(enemyMeleeInReach)+",\"copyBusyHolds\":"+n(copyBusyHolds)+",\"replaySkippedStruggle\":"+n(replaySkippedStruggle)+",\"replaySkippedParry\":"+n(replaySkippedParry)+",\"copyAlignTarget\":"+n(copyAlignTarget)+",\"copyAlignRefused\":"+n(copyAlignRefused)+",\"copyAlignPlain\":"+n(copyAlignPlain)
            +",\"startsQueued\":"+n(startsQueued)+",\"startsExpired\":"+n(startsExpired)+",\"startsOverflow\":"+n(startsOverflow)+",\"startsAfterWait\":"+n(startsAfterWait)+",\"startWaitMaxMs\":"+n(startWaitMaxMs)
            +",\"lockFree\":"+n(lockFree)+",\"lockMine\":"+n(lockMine)+",\"lockOther\":"+n(lockOther)+",\"lockUnknown\":"+n(lockUnknown)
            +",\"combatSent\":"+n(combatSent)+",\"combatReceived\":"+n(combatReceived)+",\"awareCalls\":"+n(awareCalls)+",\"awareAlready\":"+n(awareAlready)
            +",\"awareFailed\":"+n(awareFailed)+",\"awareAfter\":"+n(awareAfter)+",\"events\":[";
        const unsigned count=(std::min<unsigned>)(next,static_cast<unsigned>(r.size()));
        for(unsigned i=0;i<count;++i){if(i)o+=',';o+=EventJson(r[(next-count+i)%r.size()]);}
        return o+"]}";
    }
};
inline Log log;
}
