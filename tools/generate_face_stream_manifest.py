"""Verify the two retail Ellie idle streams and generate their metadata-only index."""

import argparse
import bisect
from collections import defaultdict
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re
import struct
import sys


FEATURE = Path(__file__).resolve().parents[1]
HEADER = FEATURE / "src/tw_face_stream_manifest.hpp"
CATALOG = FEATURE / "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/r23_face_catalog.hpp"
COMMON = ("facial-ambi-idle-streaming", "stream-facial-tense-b", "stream-facial-uneasy")
CHUNK = re.compile(r"(.+)-chunk-([1-9][0-9]*)")
VARIANT = re.compile(r"\{0x([0-9a-f]{16})ull,(\d+),(\d+),0x([0-9a-f]{8})u,0x([0-9a-f]{8})u\},")


@dataclass(frozen=True)
class Stream:
    label: str
    archive: str
    entry: int
    member: str
    digest: str
    space: int
    hierarchy: int
    families: tuple


STREAMS = (
    Stream("Adult", "build/pc/main/sp-common.psarc", 1486,
           "animstream97/anim-ellie-facial-idles.igc-stream-facial-anims.stm",
           "a1652ac99a92e1bed5e8bff373f99ea4d5570e4152fba8cc3a044f8ea3101d4f",
           0xaa644c88, 0x5abe1b4c, COMMON + ("stream-facial-calm-subtle",)),
    Stream("Young", "build/pc/main/world-flashback-guitar.psarc", 641,
           "animstream97/anim-ellie-14-player-facial.igc-stream-facial.stm",
           "387d5ee4edc64c4c8e63ee4fb41bd9199f9e526b0cf9557cc3d195ac5b579a83",
           0x9a018a16, 0x1fc2728f, COMMON),
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def hexdigest(data):
    return hashlib.sha256(data).hexdigest()


def catalog_rows(text, stream):
    bank_text, rows = text.split("inline constexpr Variant Variants[]{", 1)
    banks = re.findall(r'\{"([^"]+)",0x([0-9a-f]{8})u,0x([0-9a-f]{8})u\}', bank_text)
    selected = ("ellie", f"{stream.space:08x}", f"{stream.hierarchy:08x}")
    require(banks.count(selected) == 1, f"Cannot identify {stream.label} Ellie's face bank")
    index = banks.index(selected)
    return {
        (int(sid, 16), int(frames))
        for sid, bank, frames, space, hierarchy in VARIANT.findall(rows)
        if int(bank) == index and int(space, 16) == stream.space and int(hierarchy, 16) == stream.hierarchy
    }


def archive_blocks(archive, entry):
    start, size = entry["offset"], entry["size"]
    require(archive.chunks and 0 < size <= 32 * 1024 * 1024, "Unexpected member size or container")
    # Direct physical slices are valid only when the inner PSAR has no zlib blocks.
    for index, offset in enumerate(range(0, size, archive.block), entry["zindex"]):
        require(archive.zsizes[index] in (0, min(archive.block, size - offset)), "Inner compressed data")
    first = bisect.bisect_right(archive.offsets, start) - 1
    last = bisect.bisect_right(archive.offsets, start + size - 1) - 1
    require(0 <= first <= last < len(archive.chunks), "Missing outer archive block")
    selected = archive.chunks[first:last + 1]
    skip = start - selected[0][0]
    result = []
    for _, physical, unpacked, packed, kind in selected:
        require(kind == 3 and 0 < unpacked <= 262144 and 0 < packed <= 2 * 262144,
                "Unknown physical block encoding or bounds")
        result.append((physical, packed, unpacked, kind))
    require(0 <= skip < result[0][2] and sum(b[2] for b in result) - result[-1][2] < skip + size
            <= sum(b[2] for b in result), "Physical archive blocks do not cover exactly this member")
    return skip, result


def inspect_stream(stream, raw, allowed, stream_packages):
    clips = {}
    families = defaultdict(set)
    examples = {}
    # Each package is normalized independently so this digest is independent of the load address.
    normalized_member = hashlib.sha256()
    for package_start, package in stream_packages(raw):
        normalized_member.update(raw[package_start - 16:package_start])
        fixture_base = 0x0000018000000000
        prepared = package.materialize(fixture_base)
        normalized = package.normalized(prepared, fixture_base)
        normalized_member.update(normalized)
        anims = [item for item in package.items if item.kind == b"ANIM"]
        require(len(anims) == 1, "Expected one concrete animation per stream package")
        item = anims[0]
        name = item.name.decode("ascii")
        match = CHUNK.fullmatch(name)
        require(match and match[1] in stream.families, f"Unexpected facial animation {name}")
        family, ordinal = match[1], int(match[2])
        require(1 <= ordinal <= 43 and ordinal not in families[family], f"Duplicate or unknown ordinal: {name}")
        families[family].add(ordinal)
        identity = item.key[0]
        kind, content = package.writes[item.offset + 0x38]
        require(kind == "absolute" and package.relocations == ((item.offset + 0x38, content),),
                f"Unexpected owned content relocation: {name}")
        package.span(item.offset, 0x60)
        require(struct.unpack_from("<Q", prepared, item.offset + 0x58)[0] == 0,
                f"Unexpected animation effect track: {name}")
        package.span(content, 0x30)
        flags = package.unpack("<I", item.offset + 0x34)[0]
        space = package.unpack("<I", item.offset + 0x50)[0]
        hierarchy = package.unpack("<I", content + 4)[0]
        frames = package.u16(content + 0x22)
        require(space == stream.space and hierarchy == stream.hierarchy and flags == 0x19,
                f"Foreign rig or virtual clip: {name}")
        require(frames == (7 if ordinal == 43 else 31) and (identity, frames) in allowed,
                f"Frame range or guarded catalog disagrees for {name}")
        require(identity not in clips and item.offset in package.exports, f"Duplicate or unexported {name}")
        clips[identity] = package_start + item.offset
        if family == COMMON[0] and ordinal in (1, 22, 43):
            examples[ordinal] = {
                "name": name, "sid": f"{identity:016x}", "frames": frames, "flags": flags,
                "packageStart": package_start, "descriptor": clips[identity], "content": package_start + content,
                "packageSha256": package.sha256, "normalizedPackageSha256": hexdigest(normalized),
            }
    require(set(families) == set(stream.families)
            and all(ordinals == set(range(1, 44)) for ordinals in families.values()),
            "Incomplete concrete facial stream")
    return sorted(clips.items()), normalized_member.hexdigest(), list(examples.values())


def block_array(name, blocks):
    body = [f"    {{0x{physical:x}ull, {packed}u, {unpacked}u, {kind}u}},"
            for physical, packed, unpacked, kind in blocks]
    return [f"inline constexpr ArchiveBlock {name}Blocks[]{{", *body, "};", ""]


def clip_array(name, clips):
    body = [f"    {{0x{sid:016x}ull, {descriptor}u}}," for sid, descriptor in clips]
    return [f"inline constexpr ClipEntry {name}Clips[]{{", *body, "};", ""]


def generate(game_root, research):
    sys.path[:0] = [str(research), str(research / "native-animation-state-20261112/native-asset-investigation-v3")]
    from owned_package import stream_packages
    from read_archive import Archive

    catalog = CATALOG.read_text(encoding="ascii")
    lines = ["#pragma once", "", "// Generated by tools/generate_face_stream_manifest.py.",
             "// Metadata for the installed game's numbered facial stream clips.", "namespace tw_face_stream {", ""]
    stream_lines = []
    evidence = []
    for stream in STREAMS:
        archive = Archive(game_root / stream.archive)
        try:
            entry = archive.entries[stream.entry]
            require(entry["name"] == stream.member, "Archive member identity changed")
            raw = archive.entry(stream.entry, 32 * 1024 * 1024)
            require(hexdigest(raw) == stream.digest, "Retail facial member digest changed")
            skip, blocks = archive_blocks(archive, entry)
            require(archive.read(entry["offset"], len(raw)) == raw, "Incorrect inner PSAR extents")
            clips, normalized, examples = inspect_stream(stream, raw, catalog_rows(catalog, stream), stream_packages)
        finally:
            archive.chunk.cache_clear()
            archive.file.close()
        lines.extend(block_array(stream.label, blocks))
        lines.extend(clip_array(stream.label, clips))
        digest = ", ".join(f"0x{byte:02x}" for byte in bytes.fromhex(stream.digest))
        stream_lines.extend([f'    {{L"{stream.archive}", {skip}u, {len(raw)}u, '
                             f'0x{stream.space:08x}u, 0x{stream.hierarchy:08x}u,',
                             f"     {{{digest}}}, {stream.label}Blocks, {stream.label}Clips}},"])
        evidence.append({
            "archive": stream.archive, "member": stream.member, "entry": stream.entry,
            "memberBytes": len(raw), "sha256": stream.digest, "physicalBlocks": len(blocks),
            "rig": f"{stream.space:08x}", "hierarchy": f"{stream.hierarchy:08x}",
            "guardedConcreteChunks": len(clips), "families": sorted(stream.families),
            "preparedDescriptorsWithNullEffectTrack": len(clips),
            "positiveOrdinals": [1, 43], "ordinaryChunkFrames": 31, "lastChunkFrames": 7,
            "normalizedMemberSha256": normalized, "checkedExamples": examples,
        })
    lines.extend(["inline constexpr StreamManifest Streams[]{", *stream_lines, "};", "", "} // namespace tw_face_stream", ""])
    header = "\n".join(lines).encode("ascii")
    report = {"format": 1, "checkedAgainst": "retail archives and the checked-in r83 facial catalog",
              "scope": "Offline metadata, original compressed block coordinates, bounded package relocation and all chunk frame ranges.",
              "normalizedMember": "SHA-256 over each original 16-byte stream prefix followed by its prepared package with absolute pointers normalized to package offsets.",
              "headerSha256": hexdigest(header), "streams": evidence}
    return header, (json.dumps(report, indent=2) + "\n").encode("ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, help="Project workspace containing the archive and package readers")
    parser.add_argument("--game-root", type=Path, help="Retail install or archive snapshot containing build/pc/main")
    parser.add_argument("--receipt", type=Path, help="Optional metadata verification receipt")
    parser.add_argument("--write", action="store_true", help="Regenerate the header and optional receipt")
    args = parser.parse_args()
    workspace = args.workspace or next((p for p in FEATURE.parents if (p / "COOP_ONLINE_MEMORY.md").is_file()), None)
    if workspace is None:
        parser.error("Supply --workspace with the project archive readers")
    game_root = args.game_root or workspace / "private-backups/game-relocation-20261123/original"
    header, receipt = generate(game_root, workspace / "online-multiplayer/research")
    outputs = [(HEADER, header)]
    if args.receipt:
        outputs.append((args.receipt, receipt))
    for path, expected in outputs:
        if args.write:
            path.write_bytes(expected)
        require(path.read_bytes() == expected, f"Regeneration differs: {path}")
    print(f"Verified {len(STREAMS)} retail facial streams and {hexdigest(header)}")


if __name__ == "__main__":
    sys.dont_write_bytecode = True
    main()
