#pragma once
#include "appearance_native.hpp"
// Uses the production enemy channel's live negotiated authentication and UDP
// route. No second socket, fixed INI key or diagnostic pairing path.
namespace nr_enemy {
template<class Transmit> void SendAppearances(Clock now, Transmit&& transmit) {
    // Spawn recipes must not wait for the later enemy-control offer/capability
    // exchange. Raw is already the worker's authenticated Join Run session.
    const auto link = channel.Raw();
    nr_appearance::native::Link(link.hostBoot, link.joinBoot, link.run, link.encounter, link.Fresh(now), link.host);
    if (!authentication || !link.Fresh(now)) return;
    for (unsigned i = 0; i < 4; ++i) {
        nr_appearance::Message message;
        AcquireSRWLockExclusive(&nr_appearance::native::mutex);
        const bool available = nr_appearance::native::matches.Next(now, message);
        ReleaseSRWLockExclusive(&nr_appearance::native::mutex);
        if (!available) break;
        const auto payload = nr_appearance::Encode(message);
        const auto mac = authentication->Mac(payload);
        std::array<std::uint8_t, nr_appearance::WireBytes> wire{};
        std::copy(payload.begin(), payload.end(), wire.begin());
        std::copy(mac.begin(), mac.end(), wire.begin() + payload.size());
        if (transmit(std::span<const std::uint8_t>(wire))) ++nr_appearance::native::sent;
        else ++nr_appearance::native::sendFailed;
    }
}
}
namespace encounter_join {
inline bool ReceiveEnemyAppearance(std::span<const std::uint8_t> wire, const sockaddr_in& from, const Address& peer,
                                  const Session& session, std::uint64_t now) {
    if (!nr_appearance::IsDatagram(wire)) return false;
    if (!peer.Same(from) || !nr_enemy::authentication || !session.Following() || !session.PeerPresent(now) || session.SameRole()) {
        ++nr_appearance::native::badPeer; return true;
    }
    const auto payload = wire.first(nr_appearance::PayloadBytes);
    const auto expected = nr_enemy::authentication->Mac(payload);
    unsigned diff = 0;
    for (unsigned i = 0; i < 32; ++i) diff |= expected[i] ^ wire[nr_appearance::PayloadBytes + i];
    nr_appearance::Message message;
    if (diff) { ++nr_appearance::native::badMac; return true; }
    if (!nr_appearance::Decode(payload, message)) { ++nr_appearance::native::badWire; return true; }
    const bool host = session.GetRole() == Role::Host;
    const auto& context = message.key.context;
    if (context.hostBoot != (host ? session.Boot() : session.PeerBoot()) ||
        context.joinBoot != (host ? session.PeerBoot() : session.Boot()) || context.run != session.CurrentSeq()) {
        ++nr_appearance::native::staleWire; return true;
    }
    AcquireSRWLockExclusive(&nr_appearance::native::mutex);
    const auto before = nr_appearance::native::matches.counts.duplicate;
    const bool accepted = nr_appearance::native::matches.Host() == host && nr_appearance::native::matches.Receive(message, now);
    const bool duplicate = nr_appearance::native::matches.counts.duplicate != before;
    ReleaseSRWLockExclusive(&nr_appearance::native::mutex);
    if (accepted) ++nr_appearance::native::received;
    else if (duplicate) ++nr_appearance::native::duplicateWire;
    else ++nr_appearance::native::stateRejected;
    return true;
}
}
