#pragma once
#include <cstdint>

namespace nr {
// These options are independent of pose arming. Observe mode rejects mutations;
// prepare mode permits these explicit trials while keeping pose writes disabled.
struct PreparationOptions {
    bool probe{}, allowChanges{}, fixedSeed{}, singleView{};
    std::uint32_t seed{};
};
enum class SeedCaller : std::uint32_t { Unknown, Script, Restore };
enum class PreparationReason : std::uint32_t {
    Observe, Allowed, Fault, Unreadable, WrongManager, UnknownCaller,
    OutsideNoReturn, ActiveRun, UnsupportedMode, SeedOverride, InvalidSeed,
    UnknownLayout, AlternateView, Concurrent
};
inline const char* PreparationReasonName(PreparationReason reason) {
    switch(reason) {
    case PreparationReason::Observe: return "observe";
    case PreparationReason::Allowed: return "allowed";
    case PreparationReason::Fault: return "bridge_fault";
    case PreparationReason::Unreadable: return "context_unreadable";
    case PreparationReason::WrongManager: return "wrong_manager";
    case PreparationReason::UnknownCaller: return "unapproved_caller";
    case PreparationReason::OutsideNoReturn: return "outside_no_return";
    case PreparationReason::ActiveRun: return "run_already_active";
    case PreparationReason::UnsupportedMode: return "unsupported_run_mode";
    case PreparationReason::SeedOverride: return "native_seed_override";
    case PreparationReason::InvalidSeed: return "invalid_seed";
    case PreparationReason::UnknownLayout: return "unknown_layout";
    case PreparationReason::AlternateView: return "original_alternate_view";
    case PreparationReason::Concurrent: return "concurrent_seed_setter";
    }
    return "unknown";
}
struct PreparationContext {
    bool valid{}, noReturn{}, active{}, overrideActive{}, alternateView{};
    std::uint32_t mode{}, primarySeed{}, effectiveSeed{};
    bool operator==(const PreparationContext&) const = default;
};
inline PreparationReason SeedDecision(const PreparationOptions& options,
    const PreparationContext& context, SeedCaller caller, bool managerMatches, bool fault) {
    if(!options.probe || !options.allowChanges || !options.fixedSeed) return PreparationReason::Observe;
    if(fault) return PreparationReason::Fault;
    if(!managerMatches) return PreparationReason::WrongManager;
    // Deserialization calls the same setter. Never replace a saved run's seed.
    if(caller!=SeedCaller::Script) return PreparationReason::UnknownCaller;
    if(!context.valid) return PreparationReason::Unreadable;
    if(!context.noReturn) return PreparationReason::OutsideNoReturn;
    if(context.active) return PreparationReason::ActiveRun;
    // Only the numeric mode observed in the two-PC recording is admitted.
    if(context.mode!=0) return PreparationReason::UnsupportedMode;
    if(context.overrideActive) return PreparationReason::SeedOverride;
    if(options.seed>=1000000000u) return PreparationReason::InvalidSeed;
    return PreparationReason::Allowed;
}
inline PreparationReason ViewDecision(const PreparationOptions& options,
    const PreparationContext& context, int requested, bool fault) {
    if(!options.probe || !options.allowChanges || !options.singleView) return PreparationReason::Observe;
    if(fault) return PreparationReason::Fault;
    if(!context.valid) return PreparationReason::Unreadable;
    if(!context.noReturn) return PreparationReason::OutsideNoReturn;
    if(requested<0 || requested>2) return PreparationReason::UnknownLayout;
    // The original F11 and P2 death-view paths have additional camera state.
    // Preserve those paths until their lifecycle has separate live evidence.
    if(context.alternateView) return PreparationReason::AlternateView;
    return PreparationReason::Allowed;
}
}
