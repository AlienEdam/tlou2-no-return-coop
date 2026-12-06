#pragma once
#include "enemy_ping_hud.hpp"
#include "enemy_ping_voice_native.hpp"
#include <atomic>
#include <sstream>

namespace standalone::enemy_ping_game {
inline bool available{};
struct Counts {
    std::atomic<std::uint64_t> hits{}, marks{}, draws{}, ownerSubmitted{}, partnerSubmitted{};
    std::string Json() const {
        std::ostringstream out;
        out << "{\"available\":" << (available ? "true" : "false")
            << ",\"aimedPresses\":" << enemy_ping_hud::cover.presses.load() << ",\"broadMarkHits\":" << enemy_ping_hud::cover.broad.load()
            << ",\"centerMarkHits\":" << enemy_ping_hud::cover.center.load() << ",\"coverEdgeMarkHits\":" << enemy_ping_hud::cover.edge.load()
            << ",\"noVisibleMarkableHostile\":" << enemy_ping_hud::cover.misses.load()
            << ",\"reticleHits\":" << hits.load() << ",\"localMarks\":" << marks.load()
            << ",\"highlightFrames\":" << draws.load() << ",\"visual\":\"stockLastEnemyMarker\",\"calloutCountBasis\":\"nativeSubmissions\",\"ownerCallouts\":" << ownerSubmitted.load()
            << ",\"partnerCallouts\":" << partnerSubmitted.load() << '}';
        return out.str();
    }
};
inline Counts counts;

// The VM callback supplies a valid script context once per frame. Network callbacks
// only carry the enemy occurrence and the chosen quote, never a VM or actor pointer.
inline void Script(void* vm, std::uint64_t now, bool held) {
    if (!available || !vm || held || !native_join::shared.actorAllowed ||
        !enemies::worldActive || actors::departing || native_join::native::Paused()) {
        enemy_ping_hud::Cancel(available&&!held&&!actors::departing?vm:nullptr);
        return;
    }
    const auto room = enemy_ping::channel.Current(now);
    if (!room.Ready(now)) {
        enemy_ping_hud::Cancel(vm);
        return;
    }
    static enemy_ping::Room previousRoom;
    if (!previousRoom.Same(room)) {
        enemy_ping_hud::Cancel(vm,true);
        previousRoom=room;
    }
    if (const auto hit = enemy_ping_hud::Acquire(vm,room,now)) {
        ++counts.hits;
        nr_enemy::Key ownerKey{};bool waitForPair{};
        const auto target = enemy_ping::FromLocal(enemies::book,room.link,hit,&ownerKey,&waitForPair);
        if (target) {
            const auto shot = player_shots::channel.Current(now);
            const auto cue = ping_voice::Select(shot.localLook,counts.marks.load());
            if (enemy_ping::channel.Publish(room,target,cue,now,ownerKey,waitForPair)) ++counts.marks;
        }
    }
    enemy_ping::channel.PresentTargets(room,now,
        [&](auto target) { return enemy_ping::Resolve(enemies::book,room.link,target); },
        [&](const enemy_ping::Visual& mark,unsigned age) {
            if (enemy_ping_hud::Show(vm,mark,now,age)) ++counts.draws;
        },
        [&](bool localMarker,std::uint64_t cue,std::uint64_t) {
            if (!ping_voice::Allowed(cue)) return enemy_ping::VoiceResult::Dropped;
            if (!ping_voice::Present(vm,!localMarker,cue)) return enemy_ping::VoiceResult::Pending;
            if (localMarker) ++counts.ownerSubmitted;
            else ++counts.partnerSubmitted;
            return enemy_ping::VoiceResult::Played;
        });
    enemy_ping_hud::EndFrame(vm);
}
}
