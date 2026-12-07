#pragma once
#include <array>
#include <cstdint>

namespace native_join::ingress {
// Fixed storage per socket. The paired source has a separate budget so a full table of
// unpaired senders cannot evict it. Source ports share an IPv4 budget across NAT rebinding.
class SourceRate {
    struct Bucket {
        std::uint32_t ip{};
        std::uint64_t last{};
        unsigned credits{};
        bool Take(std::uint32_t source, std::uint64_t now, unsigned burst, unsigned rate) {
            if (ip != source) { ip = source; credits = burst * 1000; last = now; }
            if (now > last) {
                const auto cap = burst * 1000;
                const auto added = (now - last > 10000 ? 10000 : now - last) * rate;
                credits = static_cast<unsigned>(added >= cap - credits ? cap : credits + added);
                last = now;
            }
            if (credits < 1000) return false;
            credits -= 1000;
            return true;
        }
    };
    std::array<Bucket,128> sources_{};
    Bucket paired_{};
public:
    bool Allow(std::uint32_t ip, std::uint64_t now, bool paired) {
        if (!ip) return false;
        if (paired) return paired_.Take(ip, now, 4096, 8192);
        Bucket* vacant = nullptr;
        for (auto& entry : sources_) {
            if (entry.ip == ip) return entry.Take(ip, now, 16, 12);
            if (!vacant && (!entry.ip || (now >= entry.last && now - entry.last >= 60000))) vacant = &entry;
        }
        return vacant && vacant->Take(ip, now, 16, 12);
    }
};
}

