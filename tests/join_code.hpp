#pragma once
#include "join_editor.hpp"
#include "../src/lib/join-run/network.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace join_code_tests {
namespace code = native_join::join_code;
namespace entry = native_join::address_entry;
namespace editor = native_join::address_editor;
namespace keys = native_join::address_keyboard;
using join_flow::Endpoint;
using r258_join_editor_tests::Require;

inline std::wstring Wide(const std::string& text) { return {text.begin(), text.end()}; }

// Independent serializer used only to present invalid zero endpoints to the decoder.
inline std::wstring Symbols(std::uint64_t word) {
    std::wstring result(12, L'0');
    for (auto it = result.rbegin(); it != result.rend(); ++it) {
        *it = code::Alphabet[word & 31];
        word >>= 5;
    }
    return result;
}

inline void FormatAndErrors() {
    static_assert(code::Checksum(0x123456789ABCULL) == 0xE52);
    static_assert(code::Alphabet == "0123456789ABCDEFGHJKMNPQRSTVWXYZ");
    constexpr Endpoint reserved{0xcb007163, 28773};
    for (const Endpoint original : {reserved, Endpoint{0xffffffffu, 1}, Endpoint{0xffffffffu, 65535},
                                     Endpoint{1, 1}, Endpoint{reserved.ip, 65535}}) {
        const auto formatted = code::Encode(original.ip, original.port);
        Require(formatted.size() == 14 && formatted[4] == '-' && formatted[9] == '-' &&
                std::count(formatted.begin(), formatted.end(), '-') == 2, "three groups of four");
        Endpoint decoded{};
        Require(code::Decode(Wide(formatted), decoded.ip, decoded.port) && decoded == original, "48-bit endpoint round trip");
    }
    for (const Endpoint invalid : {Endpoint{0, 1}, Endpoint{reserved.ip, 0}}) {
        const auto payload = ((static_cast<std::uint64_t>(invalid.ip) << 16) | invalid.port) ^ code::Mask;
        Endpoint unchanged = reserved;
        Require(code::Encode(invalid.ip, invalid.port).empty() &&
                !code::Decode(Symbols((payload << 12) | code::Checksum(payload)), unchanged.ip, unchanged.port) &&
                unchanged == reserved, "zero endpoint rejected in both directions");
    }

    const auto good = Wide(code::Encode(reserved.ip, reserved.port));
    auto compact = good;
    std::erase(compact, L'-');
    Endpoint target = reserved;
    for (size_t i = 0; i < compact.size(); ++i) {
        for (const char replacement : code::Alphabet) {
            if (compact[i] == replacement) continue;
            auto typo = compact;
            typo[i] = replacement;
            Require(!code::Decode(typo, target.ip, target.port) && target == reserved, "decoder accepted a substitution");
        }
        if (i && compact[i - 1] != compact[i]) {
            auto typo = compact;
            std::swap(typo[i - 1], typo[i]);
            Require(!code::Decode(typo, target.ip, target.port), "decoder accepted an adjacent swap");
        }
    }

    // A CRC is linear over XOR. For every valid word the syndrome after an edit
    // equals the syndrome of its error mask. Enumerate all ordered unequal symbol
    // pairs at all positions, including the boundary between payload and CRC.
    unsigned substitutions = 0, swaps = 0;
    const auto detected = [](std::uint64_t error) { return code::Checksum(error >> 12) != (error & 0xfff); };
    for (int position = 0; position < 12; ++position) {
        for (unsigned before = 0; before < 32; ++before) {
            for (unsigned after = 0; after < 32; ++after) {
                if (before == after) continue;
                const std::uint64_t delta = before ^ after;
                const auto single = delta << (5 * position);
                Require(detected(single), "undetectable single-symbol error mask");
                ++substitutions;
                if (position < 11) {
                    Require(detected(single | (single << 5)), "undetectable adjacent-swap error mask");
                    ++swaps;
                }
            }
        }
    }
    Require(substitutions == 11904 && swaps == 10912, "complete CRC error matrix");
    std::cout << "PASS r274 join code round trips and rejects all 11904 substitutions and 10912 adjacent transpositions\n";
}

inline void EntryAndPrivacy() {
    constexpr Endpoint host{0xcb007163, 28773};
    const auto formatted = code::Encode(host.ip, host.port);
    auto lower = Wide(formatted);
    for (auto& ch : lower) if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch - L'A' + L'a');
    lower[4] = L' ';
    Endpoint target{};
    bool checkedAliases = false;
    for (std::uint16_t port = 1; port <= 512 && !checkedAliases; ++port) {
        auto alias = Wide(code::Encode(host.ip, port));
        const auto zero = alias.find(L'0'), one = alias.find(L'1');
        if (zero == alias.npos || one == alias.npos) continue;
        alias[zero] = L'o';
        for (const auto letter : {L'I', L'i', L'L', L'l'}) {
            alias[one] = letter;
            Require(code::Decode(alias, target.ip, target.port) && target == Endpoint{host.ip,port}, "Crockford aliases");
        }
        checkedAliases = true;
    }
    Require(checkedAliases, "exercised zero and one aliases");
    r258_join_editor_tests::Field field;
    r258_join_editor_tests::Clipboard clipboard;
    clipboard.value = L" \t" + lower + L"\r\n ";
    editor::Shortcuts shortcuts;
    const auto paste = r258_join_editor_tests::Keys({'a', 'v'});
    Require(shortcuts.Dispatch(1, paste, true, true, field, clipboard) && Wide(field.Text()) == lower &&
            entry::Parse(Wide(field.Text()), 28771, target) && target == host, "pasted lowercase and spaced code");
    const auto pasted = field.Text();
    field.Replace("", {});
    for (const char ch : formatted) {
        const auto key = static_cast<unsigned>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
        const auto pressed = r258_join_editor_tests::Keys({key});
        Require(keys::Has(keys::FilterKeys(pressed, false), key), "native filter rejected a typed code symbol");
        field.Type(static_cast<wchar_t>(key));
    }
    Require(entry::Parse(Wide(field.Text()), 28771, target) && target == host, "manually typed grouped code");
    for (unsigned key = 32; key < 127; ++key) {
        const auto pressed = r258_join_editor_tests::Keys({key});
        const bool expected = (key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z') ||
            (key >= '0' && key <= '9') || key == '-' || key == '.' || key == ':' || key == ' ';
        const std::wstring sample = L"2" + std::wstring(1, static_cast<wchar_t>(key)) + L"3";
        Require(keys::Has(keys::FilterKeys(pressed, false), key) == expected &&
                keys::EditingKey(pressed, false) == expected && editor::ClipboardText(sample).has_value() == expected,
                "typed and pasted ASCII agree");
    }
    keys::State keyboard{};
    keys::Write(keyboard, 8, paste); keys::Write(keyboard, 0x28, paste);
    keys::Filter(keyboard, true, false, true);
    Require(keys::Read(keyboard, 8) == keys::Keys{} && keys::Read(keyboard, 0x28) == keys::Keys{},
            "handled Ctrl+A/V never also types a letter");
    Require(entry::Parse(L"203.0.113.99", 1234, target) && target == Endpoint{host.ip,1234} &&
            entry::Parse(L"203.0.113.99:28773", 1234, target) && target == host, "legacy IPv4 with optional port");
    for (const Endpoint unusable : {Endpoint{0xffffffffu,1}, Endpoint{host.ip,65534}, Endpoint{host.ip,65535}}) {
        Require(!entry::Parse(Wide(code::Encode(unusable.ip, unusable.port)), 28771, target) && target == host,
                "decoded address uses the same unicast and two-listener port guards");
    }

    auto menu = std::make_unique<native_join::Shared>();
    menu->Apply(menu->flow.EnterAddress(true));
    entry::Attempt attempt;
    attempt.ticket = menu->flow.Attempt();
    attempt.port = 28771;
    auto damaged = lower;
    damaged.back() = damaged.back() == L'0' ? L'2' : L'0';
    auto forbidden = lower;
    forbidden.front() = L'U';
    for (const auto& invalid : {damaged, forbidden, lower.substr(1), lower + L'3', std::wstring(22, L'-')}) {
        Require(!attempt.Accept(attempt.ticket, invalid) && attempt.outcome == entry::Outcome::Editing &&
                attempt.destination == Endpoint{} && menu->flow.State() == native_join::Stage::EnteringAddress &&
                !menu->probePending && !menu->connectPending, "invalid input stays in the editor without a probe");
    }
    Require(attempt.Accept(attempt.ticket, lower) &&
            menu->ConfirmAddress(attempt.ticket, attempt.destination, attempt.text, 1000) &&
            menu->destination == host && menu->probePending, "corrected code starts the existing directed probe");

    // Exercise production JSON with a populated copy field and the guest's actual prefill.
    namespace internet = native_join::internet;
    for (const auto state : {internet::State::Ready, internet::State::Unavailable, internet::State::Refused}) {
        const bool lan = state != internet::State::Ready;
        const Endpoint endpoint = lan ? Endpoint{0xc0a80107,28771} : host;
        const auto fieldText = code::Encode(endpoint.ip, endpoint.port);
        internet::Snapshot snapshot{state, endpoint.port, 0, 0, fieldText};
        auto previous = internet::published.exchange(std::make_shared<const internet::Snapshot>(snapshot));
        auto savedText = std::exchange(native_join::shared.lastJoinAddress, lan ? Wide(fieldText) : lower);
        const auto savedTarget = std::exchange(native_join::shared.destination, endpoint);
        const auto status = native_join::network.Status();
        native_join::shared.lastJoinAddress = std::move(savedText);
        native_join::shared.destination = savedTarget;
        internet::published.store(previous);
        for (const auto& sensitive : {fieldText, pasted, std::to_string(endpoint.ip),
                                      std::string(lan ? "192.168.1.7" : "203.0.113.99")}) {
            Require(status.find(sensitive) == status.npos, "join status exposed an address or code");
        }
        Require(status.find("\"internetJoin\":" + snapshot.Status()) != status.npos, "checked populated join status");
    }
    std::cout << "PASS r274 typed and pasted codes use existing endpoint checks and stay out of join status\n";
}

inline void CopyDialog() {
    const auto text = code::Encode(0xcb007163, 28773);
    const int end = static_cast<int>(text.size());
    for (bool available : {true, false}) {
        r258_join_editor_tests::Field field;
        r258_join_editor_tests::Clipboard clipboard;
        Require(SetWindowTextW(field.window, Wide(text).c_str()) != FALSE, "display the code");
        clipboard.writable = available;
        const bool copied = clipboard.Copy(text);
        editor::CopyCodeField dialog{text, copied};
        unsigned focusCalls = 0, selections = 0;
        bool canFocus = false;
        auto frame = [&] {
            dialog.FocusForManualCopy([&] { ++focusCalls; return canFocus; }, [&](editor::Cursor range) {
                ++selections;
                return field.Select(range);
            });
        };
        frame();
        Require(selections == 0, "select only after the field takes focus");
        canFocus = true;
        frame();
        frame();
        Require(dialog.DisplayOnly() == copied && field.Text() == text, "display the code on both clipboard outcomes");
        Require(focusCalls == (copied ? 0u : 2u) && selections == (copied ? 0u : 1u),
                "keep OK focused after success and select only once after manual focus succeeds");
        const auto range = field.Cursor();
        Require(copied ? (range.first == range.last && clipboard.value == Wide(text)) : range == editor::Cursor::To(0, end),
                "automatic copy leaves the field unhighlighted and manual copy selects every character");
        if (!copied) {
            clipboard.writable = true;
            clipboard.value.clear();
            editor::Shortcuts shortcuts;
            Require(shortcuts.Dispatch(1, r258_join_editor_tests::Keys({'c'}), true, true, field, clipboard) &&
                    clipboard.value == Wide(text), "Ctrl+C copies the selected fallback code");
        }
    }
    {
        r258_join_editor_tests::Field field;
        const std::string first(34, 'A'), longer(44, 'B');
        const auto select = [&](editor::Cursor range) { return field.Select(range); };
        Require(SetWindowTextW(field.window, Wide(first).c_str()) != FALSE, "show the first code");
        editor::CopyCodeField manual{first, false};
        manual.Shown(select);
        manual.FocusForManualCopy([] { return true; }, select);
        Require(field.Cursor() == editor::Cursor::To(0, 34), "the first code is selected for manual copying");
        Require(SetWindowTextW(field.window, Wide(longer).c_str()) != FALSE && field.Select(editor::Cursor::To(0, 34)),
                "the longer code keeps the old range, as the game does");
        editor::CopyCodeField{longer, true}.Shown(select);
        const auto after = field.Cursor();
        Require(after.first == after.last, "a copied longer code drops the old highlight");
    }
    editor::CopyCodeField empty{{}, false};
    Require(empty.DisplayOnly(), "an empty copy dialog keeps OK focused");
    bool triedFocus = false;
    empty.FocusForManualCopy([&] { triedFocus = true; return true; }, [](editor::Cursor) { return true; });
    Require(!triedFocus, "skip focus when the router has no code to show");
    std::cout << "PASS r277 copy dialog leaves copied codes unhighlighted and selects them for manual copy\n";
    std::cout << "PASS r278 successful copies keep OK focus and only failed copies focus and select the code\n";
}

inline void Run() { FormatAndErrors(); EntryAndPrivacy(); CopyDialog(); }
}
