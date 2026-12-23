"""Prepare the read-only inputs for the rescue selector comparison from three archived sessions."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import recording_names
import subprocess


def find_journal(value):
    if isinstance(value, dict):
        if "partnerGrappleRescue" in value:
            return value["partnerGrappleRescue"]["events"]
        for child in value.values():
            journal = find_journal(child)
            if journal is not None:
                return journal
    return None


def key(row):
    return row["victimHost"], row["grab"], row["press"], *row["target"], row["variant"]


def selectors():
    pieces = []
    hashes = {}
    for ns, commit in [("base", "4ac5e37355cb4fd93ad1aa4b0844bbba0c144681"),
                       ("previous", "68a588960f0a47a763c9565f93d03e1373322868")]:
        def source(path):
            return subprocess.check_output(["git", "show", f"{commit}:{path}"]).decode("utf-8").replace("\r\n", "\n")
        path = "src/player_dodge_native.hpp"
        text = source(path)
        start = text.index("inline std::array<grapple_rescue::SearchRole,2> RescueSearchRoles")
        code = text[start:text.index("inline void __fastcall PrepareContinuation", start)]
        hashes[commit] = sha256(code.encode()).hexdigest()
        common = text[text.index("inline std::uint8_t FindPlayerMoveImplementation("):start]
        current = Path(path).read_text(encoding="utf-8")
        assert common.strip() in current
        assert source("src/grapple_rescue_input.hpp") == Path("src/grapple_rescue_input.hpp").read_text(encoding="utf-8")
        assert source("src/grapple_rescue.hpp") == Path("src/grapple_rescue.hpp").read_text(encoding="utf-8")
        pieces.append(f"namespace archived_rescue_{ns} {{\nusing namespace standalone;\n"
                      "namespace participants=player_melee_participants;\nnamespace mem=native_join::native;\n"
                      "using player_dodge::FindPlayerMoveImplementation;\nusing grapple_rescue::Id;\n" + code + "}\n")
    return "".join(pieces), hashes


def press_inputs(root, release, geometries, crash):
    manifest = json.loads((root / "manifest.json").read_bytes())
    seats, hashes = {}, {}
    for seat in ("PC1", "LAN"):
        name = recording_names.recorded(root / seat / "NoReturnCoop.status.json").name
        item = next(x for x in manifest["machines"][seat]["files"] if x["path"] == name)
        data = (root / seat / name).read_bytes()
        hashes[seat] = sha256(data).hexdigest()
        assert hashes[seat] == item["sha256"]
        seats[seat] = find_journal(json.loads(data))
    helper, owner = ("LAN", "PC1") if release == 327 else ("PC1", "LAN")
    rows = []
    for edge in (x for x in seats[helper] if x["event"] == "mapped press before queue"):
        taps = [x for x in seats[helper] if key(x) == key(edge)]
        remote = [x for x in seats[owner] if key(x) == key(edge)]
        queue, = [x for x in taps if x["event"] in ("ordinary queue pass-through", "original queue entry reserved", "press covered by existing rescue")]
        attempts = [x for x in remote if x["event"] == "stock start declined"]
        reason = queue.get("reason", "")
        rose, = [x for x in taps if x["event"] == "mapped combo rose"]
        assert rose["frame"] == edge["frame"] and rose["actors"] == edge["actors"]
        pose = [rose["helperVictimInfected"][i] for i in (0, 2)]
        covered = 0
        if queue["event"] == "press covered by existing rescue":
            gate, covered = "covered", queue["value"]
        elif reason == "infected outside helper facing":
            gate = "facing"
            assert release == 322
            item = next(x for x in geometries["facing"] if tuple(x["key"]) == key(edge))
            assert item["frame"] == edge["frame"]
            assert pose == item["poses"]
        elif reason == "helper swing has another participant":
            gate = "other"
        elif reason == "helper melee action occupied":
            gate = "occupied"
        elif attempts:
            gate = "stock"
        elif any(x.get("reason") == "melee press expired before stock commit" for x in remote):
            gate = "expired"
        else:
            assert release == 327 and edge["press"] == 1
            gate = "crash"
            attempts = [x for x in remote if x["event"] == "owner stock input locators"]
            assert len(attempts) == 1 and crash["session"] == root.name
            assert crash["exception"]["actorReturn"] == 0 and crash["roles"][0]["atFault"]["generation"] == 0
        if release == 322 and attempts:
            matched = [x for x in geometries["attempts"] if x["press"] == edge["press"] and x["target"] == edge["target"]]
            assert [x["entry"] for x in matched] == [x["value"] for x in attempts]
            assert matched[0]["physicalFrame"] == edge["frame"]
        if release == 327:
            assert pose == [crash["paired"]["helperPose"]["helperVictimInfected"][i] for i in (0, 2)]
        actor = attempts[0] if attempts else edge
        row = dict(release=release, press=edge["press"], grab=edge["grab"], host=edge["victimHost"], variant=edge["variant"],
                   target=edge["target"], frame=edge["frame"], gate=gate, coveredBy=covered, poses=pose,
                   physicalActors=edge["actors"], physicalGenerations=edge["generations"],
                   actors=actor["actors"], generations=actor["generations"], entries=[x["value"] for x in attempts],
                   ownerFrames=[x["frame"] for x in attempts], reasons=[x.get("reason") for x in attempts],
                   gateMask=queue["value"], recordedRestores=sum(x["event"] == "original queue entry restored" for x in taps))
        rows.append(row)
    assert [x["press"] for x in rows] == list(range(1, len(rows) + 1))
    return rows, hashes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("geometry", type=Path)
    parser.add_argument("crash", type=Path)
    parser.add_argument("sessions", type=Path, nargs=3, metavar="session")
    args = parser.parse_args()
    geometry = json.loads(args.geometry.read_bytes())
    crash = json.loads(args.crash.read_bytes())
    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    header, commits = selectors()
    all_rows, sources = [], {}
    for release, session in zip((317, 322, 327), args.sessions):
        rows, hashes = press_inputs(session, release, geometry["rescue"], crash)
        sources[session.name] = hashes
        if release == 322:
            assert next(geometry["sourceHashes"][key] for key in recording_names.names("PC1/NoReturnCoop.status.json") if key in geometry["sourceHashes"]) == hashes["PC1"]
            assert next(geometry["sourceHashes"][key] for key in recording_names.names("LAN/NoReturnCoop.status.json") if key in geometry["sourceHashes"]) == hashes["LAN"]
        all_rows.extend(rows)
    assert Counter(r["release"] for r in all_rows) == {317: 14, 322: 27, 327: 1}
    assert sum(len(r["entries"]) for r in all_rows if r["release"] == 322) == 14
    lines = []
    for r in all_rows:
        poses = [v for p in r["poses"] for v in p[2:9]]
        cols = [r["release"], r["press"], r["grab"], r["host"], int(r["variant"] == "wall"), *r["target"],
                r["gate"], r["coveredBy"], *r["physicalActors"], *r["physicalGenerations"], *r["actors"], *r["generations"], *poses,
                len(r["entries"]), *r["entries"]]
        lines.append(" ".join(map(str, cols)))
    (out / "presses.tsv").write_text("\n".join(lines) + "\n", encoding="ascii")
    (out / "archived_rescue_selectors.hpp").write_text(header, encoding="utf-8")
    (out / "inputs.json").write_text(json.dumps(dict(sources=sources, selectorHashes=commits, rows=all_rows),
                                                indent=2) + "\n", encoding="utf-8")
    print(f"Prepared {len(lines)} joined press inputs and both historical mod selectors.")


if __name__ == "__main__":
    main()
