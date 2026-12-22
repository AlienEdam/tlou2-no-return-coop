# SPDX-License-Identifier: GPL-3.0-only
"""Run from an Idle x64 MSVC shell: python tests/grab_timing.py cl OUTPUT_DIR.
Build the same offline VM fixture against the actual r553 tree and this checkout.
The native headers mix logic and process-specific calls. Include the original
function bodies verbatim, substituting only the platform and game interfaces.
"""
import csv
import io
from pathlib import Path
import subprocess
import sys
import zipfile

BASE = "2a597c560f38dddc29ba69940344779b1183d68c"
TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parent


def extract(src, dest):
    if (src / "standing_playback.inl").exists():
        fixture = Path(__file__).resolve().with_name("standing_scene_fixture.inl")
        (dest / fixture.name).write_bytes(fixture.read_bytes())
        if (src / "standing_draw.hpp").exists():
            (dest / "standing_draw_checks.hpp").write_text(
                '#include "' + (TESTS / "standing_draw_checks.hpp").as_posix() + '"\n')

    def include(name, header, start, end):
        text = (src / header).read_text(encoding="utf-8-sig")
        first = text.index(start)
        last = text.index(end, first)
        (dest / (name + ".inl")).write_text(text[first:last], encoding="utf-8")

    for name, first, after in [
        ("seats", "struct Seat {", "inline Ptr Physical()"),
        ("readseat", "inline Seat ReadSeat(", "inline Card CurrentCard()"),
        ("binding", "inline bool Current(const Pair&", "inline bool Vitals("),
        ("target", "struct Target {", "inline std::atomic<bool> downedNoTarget"),
        ("sethp", "inline bool Set(void*", "inline bool HoldPrediction("),
        ("restore", "inline const char* LivingPatientRefusal(", "inline void FinishSecondary("),
        ("release", "inline bool ReleaseTerminal(", "inline std::string Status("),
    ]:
        include(name, "coop_revive_health.hpp", first, after)
    include("actor", "guest_hit_owners.hpp", "struct Actor {", "    bool StillSameOrRetired(")
    include("hold", "coop_revive_pose.hpp", "struct HoldInput {", "enum class Motion")
    include("input", "coop_revive_play.hpp", "struct Seats {", "inline bool Control(")
    include("frame", "coop_revive_game.hpp", "inline void Script(", "inline std::string Status(")
    if (src / "grab_replay_native.hpp").exists():
        include("decision", "grab_replay_native.hpp", "inline bool CanPresent(", "\n}\n}")


def build(cl, out, version, src):
    dest = out / version
    dest.mkdir(exist_ok=True)
    extract(src, dest)
    exe = dest / "timing.exe"
    cmd = [cl, "/nologo", "/std:c++20", "/EHsc", "/Od", "/bigobj", "/MT", "/utf-8",
           "/W4", "/WX", "/DNOMINMAX", "/I" + str(dest), "/I" + str(src),
           "/Fe" + str(exe), "/Fo" + str(dest / "timing.obj"), str(TESTS / "grab_timing.cpp")]
    if version == "r559d":
        cmd.insert(1, "/DPLAYBACK")
    subprocess.run(cmd, cwd=dest, check=True)
    return exe


def end(rows):
    return next(int(r["age"]) for r in rows if not int(r["down"]))


def fixed_cut(cl, out, old, new, archive):
    # Independent counterfactual for an identical 10,075 ms disconnect.
    # Leave the archived baseline intact. In a third, separate copy change
    # just the third injury deadline, retaining the original verdict code.
    with zipfile.ZipFile(io.BytesIO(archive)) as tree:
        tree.extractall(out / "deadline-only")
    src = out / "deadline-only/src"
    header = src / "coop_revive.hpp"
    code = header.read_bytes()
    original = b"owner_.bleedEnd=now+BleedWindow(owner_.revives);"
    assert code.count(original) == 1
    header.write_bytes(code.replace(original, original[:-1] + b"+(owner_.revives==2?12000:0);"))
    control = build(cl, out, "deadline-only", src)
    for seat in ("host", "guest"):
        traces = []
        for exe in (old, control, new):
            path = exe.parent / (seat + "-fixed-cut.csv")
            with path.open("w") as log:
                subprocess.run([exe, seat, "2", "12000", "fixed-cut"], stdout=log, check=True)
            with path.open() as log:
                traces.append(list(csv.DictReader(log)))
        ordinary, shifted, actual = traces
        assert ordinary[0]["committed"] == "1" and end(ordinary) == 10075
        assert shifted == actual and end(actual) == 25500
        print("FIXED-CUT", seat, "ordinary", end(ordinary), "deadline-only", end(shifted),
              "candidate", end(actual), "rows", len(actual), flush=True)


def setup_holds(old, new):
    for seat in ("host", "guest"):
        for tier in range(3):
            for case in ("zero", "partial", "binding", "alignment", "retry"):
                name = f"{seat}-{tier+1}-hold-{case}"
                traces = []
                for exe in (old, new):
                    path = exe.parent / (name + ".csv")
                    with path.open("w") as log:
                        subprocess.run([exe, seat, str(tier), "2600", "hold-" + case], stdout=log, check=True)
                    with path.open() as log:
                        traces.append(list(csv.DictReader(log)))
                rows, actual = traces
                assert len(rows) == 241 and rows == actual, name

                def first(field, value=1):
                    return next(int(r["age"]) for r in rows if int(r[field]) == value)

                assert first("patientUI") == first("helperUI") == 0, name
                assert first("input") == first("awaiting") == first("firstHelp", 100) == 100, name
                # The patient consumes the capped packet on its next 25 ms frame.
                assert first("accepted") == 125 and first("fullHold", 5125) == 5125, name
                assert all(int(r["restores"]) == tier + (int(r["age"]) >= 5150) for r in rows), name
                print("SETUP", name, len(rows), "matching observations", flush=True)


def main(cl, folder):
    out = Path(folder).resolve()
    out.mkdir(exist_ok=True, parents=True)
    archive = subprocess.check_output(["git", "archive", "--format=zip", BASE, "src"], cwd=ROOT)
    with zipfile.ZipFile(io.BytesIO(archive)) as tree:
        assert tree.comment.decode() == BASE
        tree.extractall(out / "r553")
    old = build(cl, out, "r553", out / "r553/src")
    new = build(cl, out, "r559d", ROOT / "src")
    for seat in ("host", "guest"):
        for mode in ("wall", "open", "drain", "foreign", "released", "borrowed"):
            subprocess.run([new, seat, "0", "3000", mode], check=True)
            print("SUCCESSOR", seat, mode, flush=True)
    setup_holds(old, new)
    cases = ("rescue", "reply", "offer", "accept", "commit", "receipt", "silent", "sparse",
             "start", "middle", "before", "helper-loss", "limit-loss", "owner", "helper",
             "disabled", "delay", "setup", "partial")
    summary = []
    for seat in ("host", "guest"):
        for tier in range(3):
            for clip in (2600, 12000):
                for case in cases:
                    name = f"{seat}-{tier + 1}-{clip}-{case}"
                    extension = 0 if case in ("disabled", "setup", "partial") else clip
                    traces = []
                    for exe in (old, new):
                        path = exe.parent / f"{name}.csv"
                        with path.open("w") as log:
                            subprocess.run([exe, seat, str(tier), str(clip), case], stdout=log, check=True)
                        with path.open() as log:
                            traces.append(list(csv.DictReader(log)))
                    reference, actual = traces
                    assert reference and len(reference) == len(actual), name
                    # Both injury clocks start at zero. Match identical delivery
                    # opportunities around each expiry, including every reply.
                    for before, after in zip(reference, actual):
                        shifted = dict(before, age=str(int(before["age"]) + extension))
                        assert shifted == after, (name, shifted, after)
                    a, b = map(end, traces)
                    assert b == a + extension, (name, a, b)
                    summary.append((name, extension, a, b, len(actual)))
                    print("PASS", seat, f"{tier+1}-{clip}-{case}", len(actual), "matching observations", flush=True)
    with (out / "totals.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(("case", "extension", "r553DownMs", "candidateDownMs", "rows"))
        writer.writerows(summary)
    fixed_cut(cl, out, old, new, archive)


if __name__ == "__main__":
    main(*sys.argv[1:])
