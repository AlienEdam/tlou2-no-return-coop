#pragma once
#include "../../../pin_match.hpp"
#include "appearance_core.hpp"
#include "appearance_pins.hpp"
#include "../../../wave_constructor.hpp"
#include <Windows.h>
#include "../../../third_party/minhook/include/MinHook.h"
#include <atomic>
#include <cstring>
#include <cstdio>
#include <intrin.h>
#include <string>

namespace nr_appearance::native {
inline constexpr std::uint64_t LookType = 0xbf24e1b6bade9dccULL;
inline constexpr std::uintptr_t RunnerVtable = 0x2b9e658, PreviewCaller = 0x1ce83d5, FinalCaller = 0x1b0642b;
// r77: human and Seraphite classes; slot +0x278 of both is 0x509190, the resolver RunnerResolve hooks (checked on disk).
inline constexpr std::uintptr_t HumanVtable = 0x2b9c020, PirateVtable = 0x2badd30;
inline std::atomic<bool> humans{true}; // HumanAppearance in NoReturnEncounterJoin.ini (both PCs)
inline std::atomic<std::uint64_t> humanOffers{}, humanApplied{}, humanRefused{}, humanSkipped{}, infectedTypeSkipped{};
struct Recipe { std::uint64_t leaf{}, seed{}; std::uint32_t collection{}, tint{}; };
static_assert(sizeof(Recipe) == 24);
struct Snapshot {
    std::uintptr_t actor{}, handle{}, vtable{}; std::uint64_t id{}, spawner{}, archetype{}, requested{}, at{};
    std::uint32_t generation{}; LookHeader look{}; Geometry geometry{}; Scene scene{}; std::uint32_t ordinal{};
};
struct ActorState { std::uintptr_t actor{}, vtable{}, handle{}; std::uint64_t id{}, look{}; std::uint32_t generation{}, readMask{}; unsigned char flags{}; };
struct SourceCheck {
    const char* reason{}; std::uintptr_t handle{}, resolved{}, resolvedAgain{};
    std::uint64_t expectedId{}, expectedLook{}; std::uint32_t expectedGeneration{}; ActorState saved{}, current{};
};
using Spawn = std::uintptr_t(__fastcall*)(void*, const void*, const void*, bool, std::uint64_t, std::uint64_t, std::uint64_t, void*);
using Runner = void(__fastcall*)(void*, void*, void*, std::uint64_t);
using Resolve = void*(__fastcall*)(void*, std::uint64_t);
using SelectTask = void*(__fastcall*)(void*, bool, bool);
using AssetsReady = bool(__fastcall*)(void*, void*, bool, void*, void*, void*, bool);
using Definition = void*(__fastcall*)(void*, std::uint64_t, std::uint64_t, std::uint32_t);
inline std::uintptr_t game{};
inline Spawn originalSpawn{}; inline Runner originalRunner{}; inline Resolve resolveLook{};
inline SelectTask selectTask{}; inline AssetsReady assetsReady{}; inline Definition characterDefinition{};
#include "appearance_decoders.inl"

inline SRWLOCK mutex = SRWLOCK_INIT;
inline Matches matches;
inline Context link{};
inline bool linkHost{};
inline std::atomic<bool> ready{};
inline std::atomic<std::uint64_t> busy{}, nativeCalls{}, nativeRefused{}, unsupported{}, identityMismatch{},
    sent{}, received{}, badWire{}, sendFailed{}, noBook{}, conflicts{}, badPeer{}, badMac{}, staleWire{}, stateRejected{}, duplicateWire{};
// The outer script hook supplies a reservation from the existing EnemyBook.
// It commits only after the real native ID has been recorded by that book.
struct ScriptSpawn {
    Key key{}; std::uint32_t generation{}; std::uint64_t epoch{};
    bool host{}, completed{}, valid{};
    std::uint64_t signedHost{}; Snapshot constructed{};
    Appearance actual{}; Matches::Ticket ticket{}; Outcome outcome{Outcome::NativeRefused};
    standalone::wave_spawns::Placement* wave{};
};
enum VariantResult : unsigned { Reserved, Matched, BirthTimeout, RecipeTimeout, Early, WrongHost, Duplicate,
    MissingAsset, Invalidated, Unmatched, ChangedGeneration, WrongLook, WrongSkeleton, NativeUnavailable, VariantCount };
inline constexpr const char* VariantNames[]{"reserved","matched","birthTimeout","recipeTimeout","unmatchedEarlyConstructor",
    "hostActorMismatch","duplicateOrConflict","missingAsset","invalidated","unmatchedPair","generationChanged",
    "visibleLookMismatch","bodySkeletonMismatch","nativeUnavailable"};
inline std::array<std::atomic<std::uint64_t>,VariantCount> variants{};
struct PendingBody { Matches::Ticket ticket{}; Snapshot constructed{}; Appearance actual{}; Clock deadline{}; };
inline std::array<PendingBody,Capacity> pendingBodies{};
inline std::atomic<unsigned> pendingCount{};
inline void ReserveBody(ScriptSpawn& s,std::uint64_t hostId,Clock now) {
    s.signedHost=hostId;
    const auto* row=matches.Lookup(s.key);
    if(row && (row->skip || (row->hasOffer && row->source.body==BodyHuman)))return;
    s.ticket=matches.ReserveBody(s.key,hostId,now);
    if(s.ticket){++variants[Reserved];return;}
    if(row && row->hasOffer && row->source.actorId!=hostId)++variants[WrongHost];
    else if(row && (row->attempted || row->outcome==Outcome::Conflict))++variants[Duplicate];
    else ++variants[RecipeTimeout];
}
// A later roster pass can be the first place the two actor IDs are known.
// Native reads and the roster probe run outside the appearance lock.
template<class ReadPair> void VerifyPairs(void* context,ReadPair readPair) {
    if(!pendingCount.load(std::memory_order_acquire))return;
    const auto now=GetTickCount64();
    for(unsigned i=0;i<pendingBodies.size();++i){
        AcquireSRWLockShared(&mutex);
        const auto pending=pendingBodies[i];
        ReleaseSRWLockShared(&mutex);
        if(!pending.ticket)continue;
        const auto& t=pending.ticket;const auto& k=t.key;const auto& c=k.context;
        const auto pair=readPair(context,c.hostBoot,c.joinBoot,c.run,c.encounter,k.spawner,k.occurrence);
        VariantResult result=Unmatched;
        if(pair.host!=t.source.actorId && pair.guest)result=WrongHost;
        else if(pair.guest==pending.constructed.id && pair.generation && pair.actor){
            Snapshot current{};std::uint64_t look{};std::uintptr_t rig{},asset{},again{};unsigned skeleton{};
            if(!Actor(pair.actor,current)||current.id!=pair.guest||current.handle!=pending.constructed.handle||
               current.generation!=pair.generation||current.generation!=pending.constructed.generation)result=ChangedGeneration;
            else if(!Read(pair.actor+0x180,look)||look!=t.source.look.look)result=WrongLook;
            else if(!Read(pair.actor+0x1c0,rig)||!rig||(!Read(rig+0x1b0,asset)||!asset) && (!Read(rig+0x28,asset)||!asset) || !Read(asset+0x34,skeleton)||
                    skeleton!=t.source.geometry.skeleton||!Read(pair.actor+0x1c0,again)||again!=rig)result=WrongSkeleton;
            else {
                current.look.look=look;SourceCheck check{};
                result=SourceLive(current,check)?Matched:ChangedGeneration;
            }
        }
        AcquireSRWLockExclusive(&mutex);
        auto& slot=pendingBodies[i];
        if(slot.ticket.token==t.token){
            if(!matches.CurrentTicket(t))result=Invalidated;
            else if(now>=pending.deadline)result=Unmatched;
            else if(!pair.guest){ReleaseSRWLockExclusive(&mutex);continue;}
            matches.PairObserved(t,now,pair.generation);
            auto outcome=result==Matched?Outcome::Applied:result==WrongSkeleton?Outcome::RigMismatch:Outcome::NativeRefused;
            if(result!=Invalidated&&!matches.Finish(t,pending.actual,outcome,now)&&result==Matched)
                result=pending.actual.geometry!=t.source.geometry?WrongSkeleton:WrongLook;
            ++variants[result];slot={};--pendingCount;
        }
        ReleaseSRWLockExclusive(&mutex);
    }
}
inline thread_local ScriptSpawn* script{};
inline thread_local unsigned scriptDepth{};
struct Scope {
    ScriptSpawn* script{}; Snapshot target{}, result{};
    std::uint64_t archetype{RunnerArchetype};
    std::uint8_t body{BodyInfected}; // r77: from the actor's class at the first preview
    unsigned previews{}, finals{}; bool capture{}, preliminary{}, final{}, failed{};
    Outcome outcome{Outcome::NativeRefused}; Matches::Ticket ticket{};
};
inline thread_local Scope* active{};
using ScriptNative = std::uint64_t*(__fastcall*)(std::uint64_t*, std::uint64_t, const std::uint64_t*, void*);
inline std::uint64_t* ScriptCall(ScriptNative original, std::uint64_t* out, std::uint64_t argc,
    const std::uint64_t* argv, void* context, ScriptSpawn* current) {
    auto* previous = script;
    // Nested spawns never inherit the outer enemy's identity.
    script = scriptDepth++ ? nullptr : current;
    std::uint64_t* result{};
    __try { result = original(out, argc, argv, context); }
    __finally { script = previous; --scriptDepth; }
    return result;
}
inline bool TicketCurrent(const Matches::Ticket& ticket) {
    AcquireSRWLockShared(&mutex);
    const bool valid = matches.CurrentTicket(ticket);
    ReleaseSRWLockShared(&mutex); return valid;
}
inline void Link(std::uint64_t hostBoot, std::uint64_t joinBoot, std::uint32_t run, std::uint32_t encounter, bool enabled, bool host) {
    Context next; if (enabled) { next.hostBoot = hostBoot; next.joinBoot = joinBoot; next.run = run; next.encounter = encounter; }
    AcquireSRWLockExclusive(&mutex);
    if (next != link || host != linkHost) {
        link = next; linkHost = host; matches.SetContext({}, host);
        for(auto& p:pendingBodies)if(p.ticket){p={};--pendingCount;++variants[Invalidated];}
    }
    ReleaseSRWLockExclusive(&mutex);
}
inline void Observe() {
    if (!ready) return;
    Context current; bool host;
    if (!TryAcquireSRWLockExclusive(&mutex)) { ++busy; return; }
    current = link; host = linkHost; ReleaseSRWLockExclusive(&mutex);
    const auto observedLink = current;
    const bool valid = current.hostBoot && current.joinBoot && current.run && current.encounter && ReadScene(current.scene);
    if (!valid) current = {};
    if (!TryAcquireSRWLockExclusive(&mutex)) { ++busy; return; }
    if (observedLink == link && host == linkHost) matches.SetContext(current, host);
    ReleaseSRWLockExclusive(&mutex);
}
inline ScriptSpawn Prepare(std::uint32_t run, std::uint32_t encounter, std::uint32_t generation, std::uint64_t spawner, std::uint16_t occurrence) {
    ScriptSpawn s;
    if (!ready || !run || !encounter || !generation || !spawner) { ++noBook; return s; }
    if (!TryAcquireSRWLockExclusive(&mutex)) { ++busy; return s; }
    const auto context = matches.Current();
    if (context && context.run == run && context.encounter == encounter) {
        s.key = {context, spawner, occurrence}; s.generation = generation; s.epoch = matches.Epoch(); s.host = matches.Host(); s.valid = true;
    } else ++noBook;
    ReleaseSRWLockExclusive(&mutex); return s;
}
struct Completion { ScriptSpawn spawn{}; std::uint64_t actorId{}; bool recorded{}, nativeSucceeded{}; Clock at{}; };
inline void ApplyCompletion(const Completion& completion) {
    const auto& s = completion.spawn;
    const auto recorded = completion.recorded;
    const auto actorId = completion.actorId;
    const auto now = completion.at;
    // Caller holds mutex. A completion from an old lifetime is discarded.
    if (!s.valid || s.epoch != matches.Epoch() || s.key.context != matches.Current()) {
        if(s.signedHost && s.ticket)++variants[Invalidated];
        return;
    }
    const bool nativeSucceeded = completion.nativeSucceeded;
    if (!nativeSucceeded) {
        if(s.signedHost && s.ticket)++variants[NativeUnavailable];
        matches.SpawnFailed(s.key, s.epoch); return;
    }
    if (s.signedHost && s.ticket && s.ticket.source.body==BodyInfected) {
        if(!matches.CurrentTicket(s.ticket)){++variants[Invalidated];matches.Finish(s.ticket,{},Outcome::NativeRefused,now);return;}
        if(s.completed && s.constructed.actor && s.outcome==Outcome::Applied && (!recorded || actorId==s.actual.actorId)){
            for(auto& p:pendingBodies)if(!p.ticket){
                p={s.ticket,s.constructed,s.actual,now+OfferLife};++pendingCount;return;
            }
        }
        ++variants[s.outcome==Outcome::AssetsUnavailable?MissingAsset:s.outcome==Outcome::RigMismatch?WrongSkeleton:
            s.outcome==Outcome::HeaderMismatch?WrongLook:NativeUnavailable];
        matches.Finish(s.ticket,s.actual,s.outcome==Outcome::Applied?Outcome::NativeRefused:s.outcome,now);
        return;
    }
    if (!s.completed) {
        if (s.host && recorded) matches.CaptureSkip(s.key, now);
        if (!s.host && recorded) matches.CommitPassThrough(s.key, s.epoch, now,s.actual.actorId==actorId?&s.actual:nullptr);
        return;
    }
    if (s.host) {
        const bool offered = recorded && s.actual.actorId == actorId && s.outcome == Outcome::Applied && matches.Capture(s.key, s.actual, now);
        if (!offered && recorded) { matches.CaptureSkip(s.key, now); if (s.actual.body == BodyHuman) ++humanSkipped; } // r77: never leave P2 waiting
    } else if (s.ticket) {
        const auto outcome = recorded && s.actual.actorId == actorId ? s.outcome : Outcome::NativeRefused;
        matches.Finish(s.ticket, s.actual, outcome, now);
    }
}
inline void Commit(ScriptSpawn& s, bool recorded, std::uint64_t actorId, bool nativeSucceeded) {
    if (!s.valid) return;
    // The original spawn and book recording are finished. Serialize this tiny
    // value-only commit before the script may retry the same occurrence.
    // Deferring it to a worker could reset a later retry with an older failure.
    // No native calls, allocation, network IO or asset work under this lock.
    const Completion completion{s, actorId, recorded, nativeSucceeded, GetTickCount64()};
    AcquireSRWLockExclusive(&mutex);
    ApplyCompletion(completion);
    ReleaseSRWLockExclusive(&mutex);
}
inline void RunnerCall(void* actor, void* output, void* info, std::uint64_t requested, std::uintptr_t caller) {
    auto* scope = active;
    if (!scope) { originalRunner(actor, output, info, requested); return; }
    const bool preliminary = caller == PreviewCaller, final = caller == FinalCaller;
    if (preliminary) ++scope->previews; if (final) ++scope->finals;
    Snapshot before{}; const auto p = reinterpret_cast<std::uintptr_t>(info);
    std::uintptr_t remap{}, recipePointer{}, resolvedPointer{};
    bool identity = Actor(reinterpret_cast<std::uintptr_t>(actor), before);
    // r77: an infected class needs a supported archetype; a human class any archetype that is not an infected one.
    const std::uint8_t body = before.vtable == game + RunnerVtable ? BodyInfected : BodyHuman;
    if (identity && (body == BodyInfected ? !Supported(scope->archetype) : KnownInfected(scope->archetype))) {
        identity = false; if (preliminary && scope->previews == 1) ++infectedTypeSkipped;
    }
    const bool clean = identity && Read(p + 0xb8, remap) && !remap && Read(p + 0xc0, recipePointer) && !recipePointer &&
        Read(p + 0xc8, resolvedPointer) && !resolvedPointer;
    if (preliminary && scope->previews == 1 && clean) {
        scope->target = before; scope->body = body;
        if (scope->script->host) scope->capture = true;
        else {
            AcquireSRWLockExclusive(&mutex);
            if (scope->script->epoch == matches.Epoch()) {
                if(body==BodyInfected && scope->script->signedHost)scope->ticket=scope->script->ticket;
                else scope->ticket=matches.Begin(scope->script->key, GetTickCount64());
            }
            ReleaseSRWLockExclusive(&mutex);
        }
    }
    Recipe recipe{}; alignas(16) std::array<unsigned char, 0xf8> shadow{};
    bool replace = false;
    if (scope->ticket && (preliminary || final)) {
        const bool sequence = preliminary ? scope->previews == 1 && scope->finals == 0 : scope->preliminary && scope->finals == 1;
        unsigned loaded{}, total{};
        const auto& source = scope->ticket.source.look;
        // After preliminary mutation the immutable recipe finishes in this call,
        // even if another thread revokes/rekeys the session in the meantime.
        if (final && !scope->preliminary) { /* A refused preliminary call leaves final ordinary too. */ }
        else if (!sequence || !clean || scope->ticket.source.archetype != scope->archetype || scope->ticket.source.body != scope->body || !SameIdentity(before, scope->target) || (preliminary && !TicketCurrent(scope->ticket))) scope->outcome = Outcome::NativeRefused;
        else if (!Leaf(source.look) || (preliminary && !RemoteAssets(source, loaded, total))) scope->outcome = Outcome::AssetsUnavailable;
        else if (!Read(p, shadow.data(), shadow.size())) scope->outcome = Outcome::NativeRefused;
        else {
            recipe = {source.look, source.seed, source.collection, source.tint};
            const auto address = reinterpret_cast<std::uintptr_t>(&recipe);
            std::memcpy(shadow.data() + 0xc0, &address, sizeof(address));
            originalRunner(actor, output, shadow.data(), recipe.leaf); replace = true;
            if (preliminary) scope->preliminary = true; else scope->final = true;
        }
    }
    if (!replace) originalRunner(actor, output, info, requested);
    Snapshot after{};
    const bool identityAfter = identity && Actor(reinterpret_cast<std::uintptr_t>(actor), after) && SameIdentity(before, after);
    const bool readable = Read(reinterpret_cast<std::uintptr_t>(output), after.look);
    if (replace && (!identityAfter || !readable || HeaderMismatch(after.look, scope->ticket.source.look))) {
        scope->outcome = Outcome::HeaderMismatch; scope->failed = true; ++identityMismatch;
    }
    if (final) {
        scope->result = after;
        if (scope->capture && identityAfter && readable && !after.look.base && Leaf(after.look.look)) scope->outcome = Outcome::Applied;
        else if (replace && !scope->failed && identityAfter && readable && !HeaderMismatch(after.look, scope->ticket.source.look)) scope->outcome = Outcome::Applied;
    }
}
inline void __fastcall RunnerHook(void* actor, void* output, void* info, std::uint64_t requested) {
    RunnerCall(actor, output, info, requested, reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - game);
}
inline void Finish(Scope& scope, std::uintptr_t result) {
    auto& s = *scope.script;
    const bool stockGuest=!scope.capture&&!scope.ticket;
    if(stockGuest&&(s.host||!scope.target.actor))return;
    Snapshot current{}; std::uint64_t look{}; SourceCheck lifetime{};
    const bool currentBody=result&&scope.finals==1&&result==scope.result.actor&&Actor(result,current)&&
        SameIdentity(current,scope.result)&&Read(result+0x180,look)&&look==scope.result.look.look&&SourceLive(scope.result,lifetime);
    if(stockGuest){
        if(currentBody){
            const Appearance measured{scope.archetype,scope.result.id,scope.result.look,Rig(result),scope.body};
            if((Valid(measured,true)||Valid(measured,false))&&SourceLive(scope.result,lifetime))s.actual=measured;
        }
        return;
    }
    if(!currentBody)scope.outcome=Outcome::NativeRefused;
    // Preserve a concrete refusal (for example missing assets) when the native
    // actor was left unchanged. Incomplete mutation can never be called Applied.
    if (scope.ticket && (!scope.preliminary || !scope.final) && scope.outcome == Outcome::Applied) scope.outcome = Outcome::NativeRefused;
    if (scope.outcome == Outcome::Applied) {
        scope.result.geometry = Rig(result);
        // r77: a human body's rig is informational (the replay compares its own body rig); one outside the infected
        // layout limits travels as none.
        if (!Valid(scope.result.geometry)) { if (scope.body == BodyHuman) scope.result.geometry = {}; else scope.outcome = Outcome::RigMismatch; }
        if (scope.outcome == Outcome::Applied && !SourceLive(scope.result, lifetime)) scope.outcome = Outcome::NativeRefused;
    }
    s.completed = true; if(scope.ticket)s.ticket = scope.ticket; s.outcome = scope.outcome;
    if(currentBody)s.constructed=current;
    s.actual = {scope.archetype, scope.result.id, scope.result.look, scope.result.geometry, scope.body};
    if (scope.outcome != Outcome::Applied) ++nativeRefused;
    if (scope.body == BodyHuman) { if (scope.outcome != Outcome::Applied) ++humanRefused; else if (scope.capture) ++humanOffers; else ++humanApplied; }
}
inline std::uintptr_t SpawnCall(void* spawner, const void* options, const void* frame, bool delayed,
    std::uint64_t a5, std::uint64_t a6, std::uint64_t a7, void* adjuster, std::uintptr_t caller) {
    Scope current{}; unsigned char flags{}; std::uint64_t id{}, archetype{};
    Scene scene{};
    const bool eligible = ready && script && script->valid && !active && (caller == 0x6297c9 || caller == 0x6297fe) && !adjuster &&
        InRun() && Read(reinterpret_cast<std::uintptr_t>(spawner) + 0x83, flags) && !(flags & 4) &&
        Read(reinterpret_cast<std::uintptr_t>(spawner) + 0x38, id) && id == script->key.spawner &&
        Read(reinterpret_cast<std::uintptr_t>(options) + 0x18, archetype) && archetype && (Supported(archetype) || !KnownInfected(archetype)) &&
        ReadScene(scene) && scene == script->key.context.scene;
    current.script = eligible ? script : nullptr;
    current.archetype = archetype;
    if (eligible) ++nativeCalls; else ++unsupported;
    auto* previous = active; active = eligible ? &current : nullptr;
    std::uintptr_t result{};
    // c-spawn-npc passes a resolved 32-byte world transform to this constructor.
    // Scope the optional position change to this exact synchronous wave allocation.
    auto* wave=script&&scriptDepth==1&&!previous?script->wave:nullptr;
    alignas(16) standalone::wave_spawns::Transform local{},adjusted{};
    const void* actualFrame=frame;
    std::uint64_t templateId{};std::array<std::uintptr_t,2> parents{};
    const auto address=reinterpret_cast<std::uintptr_t>(spawner);
    const bool scoped=wave&&!delayed&&!adjuster&&(caller==0x6297c9||caller==0x6297fe)&&
        Read(address+0x38,templateId)&&templateId==wave->spawner&&templateId;
    if(scoped){
        const bool unparented=!frame&&Read(address+0x88,parents)&&!parents[0]&&!parents[1];
        if((frame||unparented)&&Read(frame?reinterpret_cast<std::uintptr_t>(frame):address,local))
            actualFrame=wave->Select(frame,local,adjusted);
    }
    __try { result = originalSpawn(spawner, options, actualFrame, delayed, a5, a6, a7, adjuster); }
    __finally { active = previous; }
    if(scoped)wave->result=result;
    if (eligible) Finish(current, result);
    return result;
}
inline std::uintptr_t __fastcall SpawnHook(void* spawner, const void* options, const void* frame, bool delayed,
    std::uint64_t a5, std::uint64_t a6, std::uint64_t a7, void* adjuster) {
    return SpawnCall(spawner, options, frame, delayed, a5, a6, a7, adjuster, reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - game);
}
inline bool Install(std::uintptr_t base) {
    game = base;
    if (GetModuleHandleW(L"NoReturnEnemyLookProbe.asi")) { ++conflicts; return false; }
    for (const auto& pin : {pins::SpawnProcess, pins::RunnerResolve, pins::ResolveLook, pins::PreviewCall, pins::FinalCall,
                           pins::SecondaryLook, pins::LookReady, pins::CharacterDefinition, pins::SelectTask}) if (!Pin(pin)) return false;
    resolveLook = reinterpret_cast<Resolve>(game + pins::ResolveLook.rva);
    selectTask = reinterpret_cast<SelectTask>(game + pins::SelectTask.rva);
    assetsReady = reinterpret_cast<AssetsReady>(game + pins::LookReady.rva);
    characterDefinition = reinterpret_cast<Definition>(game + pins::CharacterDefinition.rva);
    if (MH_CreateHook(reinterpret_cast<void*>(game + pins::SpawnProcess.rva), reinterpret_cast<void*>(&SpawnHook), reinterpret_cast<void**>(&originalSpawn)) != MH_OK) return false;
    if (MH_CreateHook(reinterpret_cast<void*>(game + pins::RunnerResolve.rva), reinterpret_cast<void*>(&RunnerHook), reinterpret_cast<void**>(&originalRunner)) != MH_OK) return false;
    ready = true; return true; // The owner's existing hook-enablement step activates both.
}
inline std::string Hex(std::uint64_t value) {
    char out[19]{}; std::snprintf(out, sizeof(out), "0x%016llx", static_cast<unsigned long long>(value)); return out;
}
inline std::string AppearanceJson(const Appearance& a) {
    if (!a.actorId) return "null";
    const auto& h = a.look; const auto& g = a.geometry;
    std::string layout;
    for (unsigned i = 0; i < g.segments && i < g.layout.size(); ++i) {
        if (i) layout += ',';
        layout += '[' + std::to_string(g.layout[i][0]) + ',' + std::to_string(g.layout[i][1]) + ',' + std::to_string(g.layout[i][2]) + ']';
    }
    return "{\"body\":\"" + std::string(a.body == BodyHuman ? "human" : "infected") + "\",\"archetype\":\"" + Hex(a.archetype) + "\",\"actorId\":\"" + Hex(a.actorId) + "\",\"look\":\"" + Hex(h.look) + "\",\"base\":\"" + Hex(h.base) +
        "\",\"seed\":\"" + Hex(h.seed) + "\",\"collection\":" + std::to_string(h.collection) + ",\"tint\":" + std::to_string(h.tint) +
        ",\"definition\":" + std::to_string(h.definition) + ",\"definition2\":" + std::to_string(h.definition2) +
        ",\"topology\":\"" + Hex(g.topology) + "\",\"segmentsHash\":\"" + Hex(g.segmentsHash) + "\",\"skeleton\":" + std::to_string(g.skeleton) +
        ",\"count\":" + std::to_string(g.count) + ",\"core\":" + std::to_string(g.core) + ",\"layout\":[" + layout + "]}";
}
inline std::string Json() {
    struct Row { Key key{}; bool hasOffer{}; Outcome outcome{}; Appearance expected{}, actual{};
        Clock offered{},constructed{},paired{};unsigned generation{};bool timedOut{}; };
    std::array<Row, Capacity> snapshot{};
    AcquireSRWLockShared(&mutex);
    const auto counters = matches.counts;
    const auto count = matches.Size(); const auto context = matches.Current(); const bool host = matches.Host();
    bool lastHost{};Matches::Slot last{};
    if(const auto* s=matches.LastResolved(lastHost))last=*s;
    for (unsigned i = 0; i < count; ++i) {
        const auto& s = *matches.At(i);
        snapshot[i] = {s.key, s.hasOffer, s.outcome, s.source, s.actual,s.offerReceived,s.constructorAt,s.pairAt,s.guestGeneration,s.gateTimedOut};
    }
    ReleaseSRWLockShared(&mutex);
    std::string lastJson="null";
    if(last.key){
        const auto waited=last.gateFinished>=last.waitingSince?last.gateFinished-last.waitingSince:0;
        lastJson="{\"role\":\""+std::string(lastHost?"host":"client")+"\",\"hostBoot\":\""+Hex(last.key.context.hostBoot)+
            "\",\"joinBoot\":\""+Hex(last.key.context.joinBoot)+"\",\"run\":"+std::to_string(last.key.context.run)+
            ",\"encounter\":"+std::to_string(last.key.context.encounter)+",\"spawner\":\""+Hex(last.key.spawner)+
            "\",\"occurrence\":"+std::to_string(last.key.occurrence)+",\"outcome\":\""+Name(last.outcome)+
            "\",\"extended\":"+(last.gateExtended?"true":"false")+",\"timedOut\":"+(last.gateTimedOut?"true":"false")+
            ",\"waitedMs\":"+std::to_string(waited)+",\"offerAfterWaitStartMs\":"+
            (last.offerReceived&&last.gateFinished&&last.offerReceived>=last.waitingSince?std::to_string(last.offerReceived-last.waitingSince):"null")+
            ",\"expected\":"+(last.source.actorId?AppearanceJson(last.source):"null")+
            ",\"actual\":"+(last.actual.actorId?AppearanceJson(last.actual):"null")+"}";
    }
    std::string rows; unsigned matchedHere = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto& s = snapshot[i];
        if (i) rows += ',';
        if (s.outcome == Outcome::Applied) ++matchedHere;
        rows += "{\"spawner\":\"" + Hex(s.key.spawner) + "\",\"occurrence\":" + std::to_string(s.key.occurrence) +
            ",\"run\":" + std::to_string(s.key.context.run) + ",\"encounter\":" + std::to_string(s.key.context.encounter) +
            ",\"offer\":" + (s.hasOffer ? "true" : "false") + ",\"outcome\":\"" + Name(s.outcome) + "\",\"expected\":" +
            AppearanceJson(s.expected) + ",\"actual\":" + AppearanceJson(s.actual) + ",\"recipeReceivedTick\":"+std::to_string(s.offered)+
            ",\"reservationTick\":"+std::to_string(s.constructed)+",\"pairReadbackTick\":"+std::to_string(s.paired)+
            ",\"guestGeneration\":"+std::to_string(s.generation)+",\"timedOut\":"+(s.timedOut?"true":"false")+"}";
    }
    std::string variant="{";
    for(unsigned i=0;i<VariantCount;++i){if(i)variant+=',';variant+='"'+std::string(VariantNames[i])+"\":"+std::to_string(variants[i].load());}
    variant+="}";
    return "{\"bodyVariantReservations\":"+variant+",\"kind\":\"dev27-enemy-appearance\",\"ready\":" + std::string(ready ? "true" : "false") +
        ",\"role\":\"" + (host ? "host" : "client") + "\",\"hostBoot\":\"" + Hex(context.hostBoot) +
        "\",\"joinBoot\":\"" + Hex(context.joinBoot) + "\",\"activeContext\":" + (context ? "true" : "false") +
        ",\"scene\":{\"world\":\"" + Hex(context.scene.world) + "\",\"node\":\"" + Hex(context.scene.node) +
        "\",\"subnode\":\"" + Hex(context.scene.subnode) + "\",\"seed\":" + std::to_string(context.scene.seed) + ",\"mode\":" + std::to_string(context.scene.mode) + "}" +
        ",\"offersTotal\":" + std::to_string(counters.offers) + ",\"matched\":" + std::to_string(matchedHere) + ",\"matchedTotal\":" + std::to_string(counters.applied) +
        ",\"clientEarly\":" + std::to_string(counters.early) + ",\"conflicts\":" + std::to_string(counters.conflicts) +
        ",\"expired\":" + std::to_string(counters.expired) + ",\"overflow\":" + std::to_string(counters.overflow) +
        ",\"busy\":" + std::to_string(busy.load()) + ",\"noBook\":" + std::to_string(noBook.load()) +
        ",\"nativeCalls\":" + std::to_string(nativeCalls.load()) + ",\"nativeRefused\":" + std::to_string(nativeRefused.load()) +
        ",\"sent\":" + std::to_string(sent.load()) + ",\"received\":" + std::to_string(received.load()) +
        ",\"badWire\":" + std::to_string(badWire.load()) + ",\"sendFailed\":" + std::to_string(sendFailed.load()) +
        ",\"badPeer\":" + std::to_string(badPeer.load()) + ",\"badMac\":" + std::to_string(badMac.load()) +
        ",\"staleWire\":" + std::to_string(staleWire.load()) + ",\"stateRejected\":" + std::to_string(stateRejected.load()) +
        ",\"duplicateWire\":" + std::to_string(duplicateWire.load()) + ",\"acknowledgements\":" + std::to_string(counters.acknowledgements) +
        ",\"skipped\":" + std::to_string(counters.skipped) + ",\"gateWaits\":" + std::to_string(counters.gateWaits) +
        ",\"gateReleases\":" + std::to_string(counters.gateReleases) + ",\"gateTimeouts\":" + std::to_string(counters.gateTimeouts) +
        ",\"confirmedGateExtensions\":"+std::to_string(counters.gateExtensions)+",\"offersAfterLocalSpawn\":"+std::to_string(counters.lateOffers)+",\"lastSpawn\":"+lastJson+
        ",\"humans\":" + std::string(humans.load() ? "true" : "false") + ",\"humanOffers\":" + std::to_string(humanOffers.load()) +
        ",\"humanApplied\":" + std::to_string(humanApplied.load()) + ",\"humanRefused\":" + std::to_string(humanRefused.load()) +
        ",\"humanSkipped\":" + std::to_string(humanSkipped.load()) + ",\"infectedTypeSkipped\":" + std::to_string(infectedTypeSkipped.load()) +
        ",\"revision\":3,\"rows\":[" + rows + "]}";
}
}
