#pragma once
#include "runner_swing_names.hpp"
#include "lib/enemy/types.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <optional>
#include <sstream>
#include <vector>

namespace standalone::runner_approach {
using Id = std::uint64_t;
inline std::atomic<bool> enabled{};

struct Subject {
    Id hostBoot{}, guestBoot{}, hostId{}, guestId{};
    std::uint32_t run{}, encounter{}, book{};
    std::uint16_t occurrence{};
    bool host{};Id spawner{};
    bool operator==(const Subject&) const = default;
};

inline std::optional<Subject> Identify(const nr_enemy::Link& link, const nr_enemy::View& v, Id at) {
    if (!link.Fresh(at) || !v.key || v.key.run != link.run || v.key.encounter != link.encounter ||
        !infected_archetype::Runner(v.key.spawner) || !v.paired || !v.alive || !v.peerAlive || v.killed || v.peerKilled || v.friendly || !v.peerId)
        return {};
    return Subject{link.hostBoot, link.joinBoot, link.host ? v.key.id : v.peerId, link.host ? v.peerId : v.key.id,
                   v.key.run, v.key.encounter, v.key.book, v.key.occurrence, link.host,v.key.spawner};
}

struct Row {
    Subject subject{};
    Id begin{}, end{}, move{};
    long p1mm{}, p2mm{};
    int target{}, seen{};
    bool modPreference{}, distanceOnly{}, accepted{},hostPreference{};
};
// Store only numbers on game threads. The status worker groups scopes and formats its own copy.
template<std::size_t N> struct Ring {
    std::array<Row,N> data{};
    Id count{};
    void Put(const Row& row) { data[count++ % N] = row; }
    void Copy(std::vector<Row>& out) const {
        const Id first = count > N ? count - N : 0;
        for (auto i = first; i < count; ++i) out.push_back(data[i % N]);
    }
};

class Journal {
    std::mutex mutex_;
    Ring<384> samples_;
    Ring<128> attempts_;
    std::atomic<Id> missedSamples_{}, missedAttempts_{};
public:
    bool Sample(const Subject& subject, Id begin, Id end, float p1, float p2, int target, int seen, Id move,
                bool preference, bool distanceOnly,bool hostPreference=false) {
        if (!subject.host || !begin || end < begin || !std::isfinite(p1) || !std::isfinite(p2) ||
            p1 < 0 || p2 < 0 || p1 > 1000000.f || p2 > 1000000.f || target < -1 || target > 3 || seen < -1 || seen > 3)
            return false;
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock) { ++missedSamples_; return false; }
        samples_.Put({subject, begin, end, move, std::lround(p1*1000.), std::lround(p2*1000.), target, seen, preference, distanceOnly,false,hostPreference});
        return true;
    }
    void PhysicalRequest(const Subject& subject, Id begin, Id end, Id move, bool accepted) {
        if (!begin || end < begin || !runner_swing::RunnerStrikeFor(move)) return;
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock) { ++missedAttempts_; return; }
        Row row{}; row.subject=subject; row.begin=begin; row.end=end; row.move=move; row.accepted=accepted;
        attempts_.Put(row);
    }
    std::string Json(bool includeHostPreference=false) {
        std::vector<Row> samples, attempts;
        samples.reserve(samples_.data.size()); attempts.reserve(attempts_.data.size());
        Id sampleCount{}, attemptCount{}, sampleLoss{}, attemptLoss{};
        {
            std::lock_guard lock(mutex_);
            samples_.Copy(samples); attempts_.Copy(attempts);
            sampleCount=samples_.count; attemptCount=attempts_.count;
            sampleLoss=missedSamples_.load(); attemptLoss=missedAttempts_.load();
        }
        std::vector<Subject> subjects;
        std::ostringstream out;
        const auto prefix = [&](const Row& r) {
            auto it=std::find(subjects.begin(),subjects.end(),r.subject);
            const auto index=it-subjects.begin();
            if (it==subjects.end()) subjects.push_back(r.subject);
            out << '[' << index << ',' << r.begin << ',' << r.end;
        };
        out << "{\"schema\":1,\"sampleCount\":" << sampleCount << ",\"attemptCount\":" << attemptCount
            << ",\"missedSamples\":" << sampleLoss << ",\"missedAttempts\":" << attemptLoss << ",\"samples\":[";
        for (std::size_t i=0; i<samples.size(); ++i) {
            if(i) out << ',';
            const auto& r=samples[i]; prefix(r);
            out << ',' << r.p1mm << ',' << r.p2mm << ',' << r.target << ',' << r.seen << ",\"" << r.move << "\","
                << (r.modPreference?1:0) << ',' << (r.distanceOnly?1:0);
            if(includeHostPreference)out << ',' << (r.hostPreference?1:0);
            out << ']';
        }
        out << "],\"attempts\":[";
        for (std::size_t i=0; i<attempts.size(); ++i) {
            if(i) out << ',';
            const auto& r=attempts[i]; prefix(r);
            out << ",\"" << r.move << "\"," << (r.accepted?1:0) << ']';
        }
        out << "],\"subjects\":[";
        for (std::size_t i=0; i<subjects.size(); ++i) {
            if(i) out << ',';
            const auto& s=subjects[i];
            out << "{\"hostBoot\":" << s.hostBoot << ",\"guestBoot\":" << s.guestBoot << ",\"run\":" << s.run
                << ",\"encounter\":" << s.encounter << ",\"book\":" << s.book << ",\"spawner\":" << s.spawner
                << ",\"occurrence\":" << s.occurrence << ",\"hostId\":" << s.hostId << ",\"guestId\":" << s.guestId
                << ",\"host\":" << (s.host?"true":"false") << '}';
        }
        return out.str()+"]}";
    }
};
inline Journal journal,humanTargets;
}
