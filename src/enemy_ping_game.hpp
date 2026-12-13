#pragma once
#include "enemy_ping_hud.hpp"
#include "enemy_ping_voice_native.hpp"
#include "enemy_ping_direction.hpp"
#include <atomic>
#include <sstream>

namespace standalone::enemy_ping_game {
inline bool available{};
struct Counts {
    std::atomic<std::uint64_t> hits{}, marks{}, draws{}, ownerSubmitted{}, partnerSubmitted{};
    using Attempts=std::array<std::atomic<std::uint64_t>,ping_voice::SubmissionNames.size()>;
    Attempts ownerAttempts{},partnerAttempts{};
    static void WriteAttempts(std::ostream& out,const Attempts& attempts){
        out << '{';
        for(size_t i=0;i<attempts.size();++i){
            if(i)out << ',';
            out << '"' << ping_voice::SubmissionNames[i] << "\":" << attempts[i].load(std::memory_order_relaxed);
        }
        out << '}';
    }
    std::string Json() const {
        std::ostringstream out;
        out << "{\"available\":" << (available ? "true" : "false")
            << ",\"aimedPresses\":" << enemy_ping_hud::cover.presses.load() << ",\"broadMarkHits\":" << enemy_ping_hud::cover.broad.load()
            << ",\"centerMarkHits\":" << enemy_ping_hud::cover.center.load() << ",\"coverEdgeMarkHits\":" << enemy_ping_hud::cover.edge.load()
            << ",\"noVisibleMarkableHostile\":" << enemy_ping_hud::cover.misses.load()
            << ",\"reticleHits\":" << hits.load() << ",\"localMarks\":" << marks.load()
            << ",\"highlightFrames\":" << draws.load() << ",\"visual\":\"stockLastEnemyMarker\",\"calloutCountBasis\":\"nativeSubmissions\",\"ownerCallouts\":" << ownerSubmitted.load()
            << ",\"partnerCallouts\":" << partnerSubmitted.load() << ",\"ownerVoiceAttempts\":";
        WriteAttempts(out,ownerAttempts);
        out << ",\"partnerVoiceAttempts\":";
        WriteAttempts(out,partnerAttempts);
        out << '}';
        return out.str();
    }
};
inline Counts counts;

inline ping_voice::Direction MarkDirection(void* vm,const enemy_ping::Room& room,const nr_enemy::Key& target,
                                          std::uint64_t look,std::uint64_t now){
    using ping_voice::Direction;
    const auto* voice=ping_voice::ForLook(look);
    if(!room.directionalMarks||!voice||!voice->directions.front().event)return Direction::Unknown;
    std::optional<native_join::Body> listener;
    {
        auto& shared=native_join::shared;
        std::unique_lock lock(shared.mutex,std::try_to_lock);
        if(!lock)return Direction::Unknown;
        listener=ping_voice::Listener(room,shared.local,shared.other,shared.otherAt,now);
    }
    if(!listener)return Direction::Unknown;
    const auto [who,body]=enemy_ping_hud::BindTarget(vm,target.id);
    nr_enemy::pose::NativePose root{};
    if(!body||!who.Matches(body)||!enemy_animation::ReadRoot(body,root)||!who.Matches(body)||
       enemies::book.Local(target.id).key!=target)return Direction::Unknown;
    return ping_voice::Classify(*listener,{root.position[0],root.position[1],root.position[2]});
}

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
            const auto direction = MarkDirection(vm,room,ownerKey,shot.localLook,now);
            const auto cue = ping_voice::Select(shot.localLook,counts.marks.load(),direction);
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
            const auto result=ping_voice::Present(vm,!localMarker,cue);
            auto& attempts=localMarker?counts.ownerAttempts:counts.partnerAttempts;
            attempts[static_cast<size_t>(result)].fetch_add(1,std::memory_order_relaxed);
            if(result!=ping_voice::Submission::Submitted)return enemy_ping::VoiceResult::Pending;
            if (localMarker) ++counts.ownerSubmitted;
            else ++counts.partnerSubmitted;
            return enemy_ping::VoiceResult::Played;
        });
    enemy_ping_hud::EndFrame(vm);
}
}
