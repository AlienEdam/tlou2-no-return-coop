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
    include("frame", "coop_revive_game.hpp", "inline void Script(", "inline std::string Status(")
    if (src / "grab_replay_native.hpp").exists():
        include("decision", "grab_replay_native.hpp", "inline bool CanPresent(", "    bool Prepare(")


def build(cl, out, version, src):
    dest = out / version
    dest.mkdir(exist_ok=True)
    extract(src, dest)
    exe = dest / "timing.exe"
    cmd = [cl, "/nologo", "/std:c++20", "/EHsc", "/Od", "/bigobj", "/MT", "/utf-8",
           "/W4", "/WX", "/DNOMINMAX", "/I" + str(dest), "/I" + str(src),
           "/Fe" + str(exe), "/Fo" + str(dest / "timing.obj"), str(TESTS / "grab_timing.cpp")]
    if version != "r553":
        cmd.insert(1, "/DPLAYBACK")
    subprocess.run(cmd, cwd=dest, check=True)
    return exe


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
        for case in ("setup", "bound", "late", "helper-loss", "silent", "sparse", "owner", "helper", "timeout",
                     "owner-expiry", "helper-expiry", "timeout-expiry"):
            traces = []
            for exe in (old, new):
                path = exe.parent / f"{seat}-{case}.csv"
                with path.open("w") as log:
                    subprocess.run([exe, seat, case], stdout=log, check=True)
                with path.open() as log:
                    traces.append(list(csv.DictReader(log)))
            # Connected ends restart the tier. Compare their rescue against
            # an ordinary injury at the release instant. Loss has no offset.
            reference, actual = traces
            assert reference and actual
            assert len(reference) == len(actual), (seat, case, len(reference), len(actual))
            for before, after in zip(reference, actual):
                assert before == after, (seat, case, before, after)
            print("PASS", seat, case, len(actual), "matching observations", flush=True)


if __name__ == "__main__":
    main(*sys.argv[1:])
