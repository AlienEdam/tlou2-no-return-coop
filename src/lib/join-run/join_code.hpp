#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace native_join::join_code {
inline constexpr std::string_view Alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
inline constexpr std::uint64_t Mask = 0xA7936C5BD2E1ULL;

// MSB first, initial remainder zero. The low 12 bits of the codeword carry
// the remainder of the masked 48-bit payload times x^12, modulo 0x180F.
inline constexpr std::uint16_t Checksum(std::uint64_t payload) {
    auto remainder = payload << 12;
    for (int shift = 47; shift >= 0; --shift) {
        if (remainder & (1ULL << (shift + 12)))
            remainder ^= 0x180FULL << shift;
    }
    return static_cast<std::uint16_t>(remainder);
}

inline std::string Encode(std::uint32_t ip, std::uint16_t port) {
    if (!ip || !port) return {};
    const auto payload = ((static_cast<std::uint64_t>(ip) << 16) | port) ^ Mask;
    const auto word = (payload << 12) | Checksum(payload);
    std::string text;
    text.reserve(14);
    for (int i = 0; i < 12; ++i) {
        if (i == 4 || i == 8) text.push_back('-');
        text.push_back(Alphabet[(word >> (55 - 5 * i)) & 31]);
    }
    return text;
}

inline bool Decode(std::wstring_view text, std::uint32_t& ip, std::uint16_t& port) {
    std::uint64_t word = 0;
    unsigned count = 0;
    for (auto ch : text) {
        if (ch == L'-' || ch == L' ') continue;
        if (count == 12 || ch > 127) return false;
        if (ch >= L'a' && ch <= L'z') ch = static_cast<wchar_t>(ch - L'a' + L'A');
        if (ch == L'O') ch = L'0';
        if (ch == L'I' || ch == L'L') ch = L'1';
        const auto symbol = Alphabet.find(static_cast<char>(ch));
        if (symbol == Alphabet.npos) return false;
        word = (word << 5) | symbol;
        ++count;
    }
    const auto payload = word >> 12;
    if (count != 12 || Checksum(payload) != (word & 0xfff)) return false;
    const auto address = payload ^ Mask;
    const auto decodedIp = static_cast<std::uint32_t>(address >> 16);
    const auto decodedPort = static_cast<std::uint16_t>(address);
    if (!decodedIp || !decodedPort) return false;
    ip = decodedIp;
    port = decodedPort;
    return true;
}
}
