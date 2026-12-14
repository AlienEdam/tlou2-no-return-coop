"""Compose Ellie's English mark bank from a Part I installation and Part II retail data."""
import argparse
from collections import defaultdict
import re
import hashlib
import json
from pathlib import Path
import struct
import sys

RIGHT = ("right", "On your right!", "ell-gen-040213-235-53")
def catalogue():
    source = Path(__file__).resolve().parents[1] / "src/ellie_mark_lines.inc"
    lines = []
    for row in source.read_text().splitlines():
        match = re.fullmatch(r'ELLIE_MARK\(\w+, (\w+), \d+, "([\w-]+)", "([^"]+)"\)', row)
        if not match:
            raise ValueError("Unrecognized shared Ellie mark entry")
        event, name, phrase = match.groups()
        lines.append((event.lower(), phrase, name))
    return lines


EVENT = "vox-event-friendly-warn-player-{}-pr"
BANKS = ("dc1/vox/characters/ellie.bin", "dc1/vox-rl/characters/ellie.bin")
SUBTITLES = "text2/eng.subtitles-systemic"


def sid(name):
    value = 0xcbf29ce484222325
    for byte in name.encode("ascii"):
        value = (value ^ byte) * 0x100000001b3 & 0xffffffffffffffff
    return value


def text_keys(blob):
    count, = struct.unpack_from("<I", blob)
    end = 4 + count * 16
    entries = dict(struct.iter_unpack("<QQ", blob[4:end]))
    if len(entries) != count or list(entries) != sorted(entries):
        raise ValueError("Unrecognized subtitle directory")
    return entries, blob[end:]


def text_value(blob, key):
    entries, strings = blob
    if key not in entries:
        return None
    start = entries[key]
    return strings[start:strings.index(0, start)].decode("utf-8")


def event_slot(dc, event):
    table = dc.q(dc.q(56) + 16)
    count, keys, values = (dc.q(table + i) for i in (0, 8, 16))
    if not count or count & (count - 1):
        raise ValueError("Unexpected character event table")
    for distance in range(count):
        slot = (event + distance) & (count - 1)
        key = dc.q(keys + 8 * slot)
        if key == event or key == 0:
            return keys + 8 * slot, values + 8 * slot
    raise ValueError("Character event table is full")


def bank_contents(dc):
    table = dc.q(dc.q(56) + 16)
    count, keys, values = (dc.q(table + i) for i in (0, 8, 16))
    result = {}
    for i in range(count):
        key = dc.q(keys + 8 * i)
        if key:
            _, slot = event_slot(dc, key)
            value = dc.q(values + 8 * i)
            if dc.q(slot) != value or not value:
                raise ValueError("Unreachable stock event")
            size, takes = dc.q(value + 24), dc.q(value + 32)
            result[key] = (dc.q(value), tuple(dc.q(takes + j * 48) for j in range(size)))
    return result


def compose_bank(blob, directions, dc_type):
    dc = dc_type(blob)
    before = bank_contents(dc)
    generic = sid("vox-event-player-spotted-grp-cpr")
    _, existing = event_slot(dc, generic)
    source = dc.q(existing)
    if not source or dc.q(source) != sid("ellie"):
        raise ValueError("Missing stock Ellie voice")
    row = dc.q(source + 32)
    if any(dc.is_ptr(row + i) for i in range(0, 48, 8)):
        raise ValueError("Unexpected pointers in stock take template")
    for direction, lines in directions.items():
        event = sid(EVENT.format(direction))
        key, value = event_slot(dc, event)
        prior = dc.q(value)
        if bool(dc.q(key)) != bool(prior):
            raise ValueError("Invalid occupied event slot")
        group_source = prior or source
        count = dc.q(prior + 24) if prior else 0
        old_start = dc.q(prior + 32) if count else 0
        if dc.q(group_source) != sid("ellie") or any(dc.is_ptr(old_start + off) for off in range(0, count * 48, 8)):
            raise ValueError("Unexpected stock Ellie group")
        data = bytearray(dc.data[old_start:old_start + 48 * count])
        for _, _, name in lines:
            take = bytearray(dc.data[row:row + 48])
            struct.pack_into("<QQ", take, 0, sid(name), sid(name[4:]))
            data.extend(take)
        start = dc.append(data)
        group = bytearray(dc.data[group_source:group_source + 40])
        struct.pack_into("<QQ", group, 24, count + len(lines), start)
        record = dc.append(group, ptr_slots=(32,))
        dc.set_q(key, event)
        dc.set_q(value, record)
        dc._mark(value)
    output = dc.save()
    after = bank_contents(dc_type(output))
    expected = dict(before)
    for direction, lines in directions.items():
        event = sid(EVENT.format(direction))
        original = before.get(event, (sid("ellie"), ()))[1]
        expected[event] = (sid("ellie"), original + tuple(sid(n) for _, _, n in lines))
    if after != expected:
        raise ValueError("Composed bank did not preserve stock events and takes")
    return output


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--pilot", action="store_true", help="compose just the first signed recording")
    cli.add_argument("--toolkit", required=True, type=Path, help="Twelve-Weeks tools directory")
    cli.add_argument("--archive-tools", required=True, type=Path, help="directory with menu_archive.py")
    cli.add_argument("--part1", required=True, type=Path, help="Part I build/pc/main")
    cli.add_argument("--stock-bin", required=True, type=Path, help="Part II bin.psarc")
    cli.add_argument("--out", required=True, type=Path)
    cli.add_argument("--receipt", required=True, type=Path)
    args = cli.parse_args()
    sys.path[:0] = list(map(str, (args.toolkit / "features", args.toolkit / "part1", args.toolkit, args.archive_tools)))
    from dcfile import DcFile
    from menu_archive import archive_bytes, lz4
    import p1_archive
    p1_archive._lz4 = lambda raw, size: lz4()[1](raw, size)
    def open_arc(path):
        return p1_archive.Psarc(path)
    def read(source, name):
        return source.get(name)
    lines = [RIGHT] if args.pilot else catalogue()
    part1 = open_arc(args.part1 / "core.psarc")
    english = open_arc(args.part1 / "speech1/english.psarc")
    stock = open_arc(args.stock_bin)
    donor_bank = DcFile(read(open_arc(args.part1 / "bin.psarc"), "dc1/vox/characters/ellie.bin"))
    donor_rows = bytes(donor_bank.data)
    idx = json.loads((args.part1 / "speech1/english.xvag-index.json").read_bytes())
    texts = [text_keys(read(part1, p)) for p in ("text2/eng.subtitles", SUBTITLES)]
    output, captions, directions, takes = {}, {}, defaultdict(list), []
    for direction, phrase, name in lines:
        stream = f"{sid(name):016X}"
        if idx[name][0] != stream:
            raise ValueError("Part I speech index mismatch: " + name)
        key = sid(name.upper().replace("-", "_"))
        matches = [value for table in texts if (value := text_value(table, key)) is not None
                   and value.rstrip("\r\n") == phrase]
        if len(set(matches)) != 1:
            raise ValueError("Part I subtitle mismatch: " + name)
        audio = read(english, stream)
        if audio[:4] != b"XVAG" or audio[32:36] != b"fmat":
            raise ValueError("Invalid speech payload")
        end, = struct.unpack_from("<I", audio, 4)
        embedded = audio.find(struct.pack("<Q", key), 32, end)
        if embedded < 0:
            raise ValueError("Subtitle key is absent from the recording: " + name)
        dialog = sid(name[4:])
        row = donor_rows.find(struct.pack("<QQ", sid(name), dialog))
        if row < 0 and name != "ell-gam-bil-highschool-hall-start-003":
            raise ValueError("Part I systemic take does not match its dialogue ID: " + name)
        path = "speech1/english/" + stream
        output[path] = audio
        directions[direction].append((direction, phrase, name))
        captions[key] = matches[0]
        takes.append(dict(name=name, phrase=phrase, event=EVENT.format(direction), stream=stream,
                          subtitle=f"{key:016X}", embeddedSubtitleOffset=embedded, dialogue=f"{dialog:016X}",
                          donorSystemicRow=row if row >= 0 else None, bytes=len(audio),
                          sha256=hashlib.sha256(audio).hexdigest()))
    for bank in BANKS:
        output["bin/" + bank] = compose_bank(read(stock, bank), directions, DcFile)
    for global_name in ("dc1/vox2.bin", "dc1/vox2-rl.bin"):
        dc = DcFile(read(stock, global_name))
        exports = {dc.q(40 + i * 24): dc.q(48 + i * 24) for i in range(struct.unpack_from("<I", dc.data, 20)[0])}
        if not all(exports.get(sid(EVENT.format(d))) == sid("vox-info") for d in directions):
            raise ValueError("Part II global direction event is missing")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(archive_bytes(output))
    archive = open_arc(args.out)
    if set(archive.ent) != set(output) or any(read(archive, k) != v for k, v in output.items()):
        raise ValueError("Archive readback mismatch")
    receipt = dict(takes=takes, entries={k:hashlib.sha256(v).hexdigest() for k,v in output.items()},
                   captionText={f"{k:016X}":v for k,v in captions.items()},
                   subtitleLookup="signed-mark lookup in native subtitle databases", bytes=args.out.stat().st_size,
                   sha256=hashlib.sha256(args.out.read_bytes()).hexdigest())
    args.receipt.write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps(receipt))


if __name__ == "__main__":
    main()
