"""Index the pinned facial streams and their resident packages from retail audit receipts."""

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path, PurePosixPath
import re

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "src/tw_face_stream_manifest.hpp"


def byte_array(value):
    return "{" + ",".join(f"0x{x:02x}" for x in bytes.fromhex(value)) + "}"


def read_banks(audit, supplement):
    # Body package and both rig signatures came from the package's JOINT_HIERARCHY.
    rigs = {(int(r["skeleton"], 16), int(r["hierarchy"], 16)): r for r in audit["rigs"]}
    inputs = list(audit["inputs"])
    for row in supplement["streams"]:
        rig = rigs[int(row["rig"], 16), int(row["hierarchy"], 16)]
        inputs.append(dict(archive=PurePosixPath(row["archive"]).name, entry=row["member"],
                           index=row["entry"], bytes=row["memberBytes"], sha256=row["sha256"],
                           variantsByRig={str(audit["rigs"].index(rig)): row["guardedConcreteChunks"]}))

    data = []
    for i, rig in enumerate(audit["rigs"]):
        body, = rig["bodyPackages"]
        members, packages = {}, set()
        for row in inputs:
            n = row["variantsByRig"].get(str(i), 0)
            if not n:
                continue
            path = PurePosixPath(row["entry"])
            if path.suffix == ".stm":
                assert len(row["variantsByRig"]) == 1
                key = (row["archive"], row["index"])
                info = (str(path), row["bytes"], n, row["sha256"])
                if members.setdefault(key, info) != info:
                    raise ValueError(f"Conflicting archive records for {path}")
                packages.add(path.name.split(".igc-", 1)[0])
            elif path.suffix == ".pak" and path.stem != body:
                packages.add(path.stem)
        data.append((rig, body, sorted(packages), sorted(members.items())))
    return data


def generate(audit, supplement):
    banks = read_banks(audit, supplement)
    # Extend the existing playerFaceStreams array without moving its published rows.
    prior = {(s["rig"], s["hierarchy"]): i for i, s in enumerate(supplement["streams"])}
    banks.sort(key=lambda b: prior.get((b[0]["skeleton"], b[0]["hierarchy"]), len(prior)))
    lines = ["#pragma once", "", "// Generated from the pinned retail face and skeleton package inventories.",
             '#include "tw_face_bank_types.hpp"', "", "namespace tw_face_stream {"]
    all_packages = sorted({p for _, _, packages, _ in banks for p in packages})
    lines.append("inline constexpr const char* Packages[]{")
    lines.extend(f'    "{name}",' for name in all_packages)
    lines.extend(["};", "inline constexpr Member Members[]{"])
    for _, _, _, members in banks:
        for (archive, index), (name, size, clips, digest) in members:
            key = hashlib.md5(name.encode("ascii")).hexdigest()
            lines.extend([f'    {{L"build/pc/main/{archive}", {index}, {size}, {clips}, // {name}',
                          f'     {byte_array(key)}, {byte_array(digest)}}},'])
    lines.extend(["};", "inline constexpr Bank Banks[]{"])
    offset = 0
    for rig, body, packages, members in banks:
        assert len(packages) <= 2
        # Put the resident, non-idle facial package first for the existing status field.
        packages.sort(key=lambda s: ("-idles" in s, s))
        ids = [str(all_packages.index(s)) for s in packages]
        ids += ["NoPackage"] * (2 - len(ids))
        lines.append(f'    {{"{rig["family"]}", "{body}", 0x{rig["skeleton"]}u, 0x{rig["hierarchy"]}u, '
                     f'{offset}, {len(members)}, {{{", ".join(ids)}}}}},')
        offset += len(members)
    lines.append("};")
    named = defaultdict(list)
    for identity, clip in audit["clips"].items():
        name = clip["name"]
        if re.fullmatch(r".+-chunk-[1-9][0-9]*", name):
            named["Numbered"].append(identity)
        elif "blink" in name:
            named["Blinks"].append(identity)
        elif "-eyes-look-" in name:
            named["Gazes"].append(identity)
    for group, identities in named.items():
        lines.append(f"inline constexpr std::uint64_t {group}[]{{")
        ids = sorted(identities)
        for start in range(0, len(ids), 4):
            lines.append("    " + ", ".join("0x" + x + "ull" for x in ids[start:start+4]) + ",")
        lines.append("};")
    lines.extend(["} // namespace tw_face_stream", ""])
    return "\n".join(lines), banks


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--workspace", required=True, type=Path, help="Workspace containing the verified retail audits")
    cli.add_argument("--game-root", type=Path, help="Optional offline archive snapshot for independent byte verification")
    cli.add_argument("--receipt", type=Path)
    cli.add_argument("--write", action="store_true")
    args = cli.parse_args()
    private = args.workspace / "features"
    audit = json.loads((private / "standalone-no-return-20261126-r23/private-evidence/r23-facial-sources.json").read_bytes())
    supplement = json.loads((private / "standalone-player-idle-face-20261129-f1/private-evidence/face-stream-manifest.json").read_bytes())
    header, banks = generate(audit, supplement)
    if args.game_root:
        import sys
        sys.path.insert(0, str(args.workspace / "online-multiplayer/research"))
        from read_archive import Archive
        for archive in sorted({key[0] for _, _, _, members in banks for key, _ in members}):
            arc = Archive(args.game_root / "build/pc/main" / archive)
            try:
                for _, _, _, members in banks:
                    for (which, index), (name, size, _, digest) in members:
                        if which == archive:
                            entry = arc.entries[index]
                            assert (entry["name"], entry["size"]) == (name, size)
                            assert hashlib.sha256(arc.entry(index, size)).hexdigest() == digest
            finally:
                arc.chunk.cache_clear()
                arc.file.close()
    if args.write:
        HEADER.write_bytes(header.encode("ascii"))
    if HEADER.read_text(encoding="ascii") != header:
        raise ValueError("Face bank manifest differs from the retail audits")
    if args.receipt:
        evidence = {body: dict(packages=packages, skeleton=rig["skeleton"], hierarchy=rig["hierarchy"],
                               streams=[dict(archive=key[0], index=key[1], member=m[0], size=m[1],
                                             clips=m[2], sha256=m[3]) for key, m in members])
                    for rig, body, packages, members in banks}
        args.receipt.write_text(json.dumps(evidence, indent=2) + "\n", encoding="ascii")
    print(f"Verified {len(banks)} rigs and {sum(len(m) for _, _, _, m in banks)} retail stream members")


if __name__ == "__main__":
    main()
