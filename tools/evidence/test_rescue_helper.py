"""Offline physical helper and historical calibration checks."""
import json
import math
from pathlib import Path
import struct
import tempfile

import rescue_alignment as ra
import rescue_helper as reader
from test_rescue_alignment import batch


def bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def fixture(host, incomplete=False):
    rec = []
    def add(event, role=0, reason="", position=None, angle=0, **data):
        values = dict(utc=10000+len(rec), order=len(rec)+1, tick=1000+16*frame,
                      frame=frame, grab=10, press=3, role=role,
                      scope=1, encounter=4, hostBoot=1, joinBoot=2, flags=4*host,
                      phase=-1)
        values.update(data)
        if position is not None:
            values["flags"] |= 1
        half = math.radians(angle)/2
        x, z = position or (0, 0)
        rec.append(ra.ROW.pack(*(values.get(k, 0) for k in ra.FIELDS), x, 0, z,
                               0, math.sin(half), 0, math.cos(half), event.encode(), reason.encode()))
    frame = 1
    add("script", 3, sample=1, flags=8)
    add("reserved", 3)
    for i, clip in enumerate((11, 12, 13)):
        add("selected clip", i, "main", clip=clip)
        add("projection", i, "identity", (1-i, 0), phase=0, clip=clip)
    add("selected clip", 0, "intro", clip=10)
    add("projection", 0, "identity", (0, 0), phase=0, clip=10)
    add("projection", 0, "placed", (20, 30), phase=0, clip=10)
    for frame in range(2, 8):
        if frame == 2:
            add("layer", 0, "accepted", (10, 5), clip=10, phase=0, sequence=bits(.08))
            add("helper begin", 0, "supplied", (9, 5), clip=10, age=88, sequence=70, detail=bits(.12))
        if frame == 3:
            add("projection", 0, "identity", (0, .5), phase=.5, clip=10)
        if frame == 4:
            add("helper dispatch", sequence=5, age=88, detail=bits(.1) | bits(.85) << 32, phase=.91)
            add("layer", 0, "accepted", clip=11, phase=0, sequence=bits(.08))
            add("layer", 0, "refused", (3, 0), clip=11, phase=0, sequence=bits(.125))
        if frame == 5:
            add("publish" if host else "receive", 3, detail=7)
        if frame == 7:
            add("helper root", sample=frame, tick=2081)
            continue
        add("script", 3, sample=frame)
        add("helper root", position=(3, 1) if frame < 5 else (7, 7), angle=90, sequence=70,
            caller=11 if frame >= 4 else 0, age=88 | bits((frame-4)/5) << 32,
            flags=(4*host) | 8192 | (128 if frame >= 5 else 0), parent=44 if frame >= 5 else 0,
            clip=10 if frame <= 4 else 0, phase=(frame-2)/2,
            detail=bits(.75) | bits(.25) << 32, sample=frame)
        for role, position in enumerate(((2.1, 0), (1, 0), (0, 0))):
            if incomplete and ((frame == 4 and role == 2) or (frame == 3 and role == 0)):
                continue
            for name in ("draw", "body"):
                add(name, role, position=position, angle=(170 if frame == 2 else -170) if not role else 0,
                    sample=frame)
    return batch(rec)


def run():
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder)/"trial.bin"
        for host in (True, False):
            for incomplete in (False, True):
                path.write_bytes(fixture(host, incomplete))
                groups, health = ra.read(path)
                rows, = groups.values()
                summary, frames = reader.summarize(rows)
                assert len(frames) == 5 and not health["lost"]
                assert summary["mainFrame"] == 4 and summary["host"] == host
                assert summary["againstVictimCm"] == 10
                assert summary["againstInfectedCm"] == (None if incomplete else 10)
                assert summary["introTurnDeg"] == (None if incomplete else 20)
                assert frames[1]["intro"]["estimatedDeltaCmDeg"] == [0, 25, 0]
                assert frames[2]["main"]["lastAcceptedRequest"]["reference"]["kind"] == "none"
                assert frames[2]["intro"]["lastAcceptedRequest"]["reference"]["kind"] == "world"
                assert frames[2]["calls"][0]["row"] == 5 and round(frames[2]["calls"][0]["prior"], 2) == .85
                assert frames[2]["main"]["fade"] == .25 and frames[2]["intro"]["fade"] == .75
                assert round(frames[0]["calls"][1]["blendSeconds"], 2) == .12
                assert frames[3]["referenceSince"]["frame"] == 5 and frames[4]["reference"]["binding"] == 44
                assert frames[4]["reference"]["kind"] == "unverified space"
                assert summary["firstObservedMainFrame"] == 4 and not summary["mainPhaseGap"]
                legacy = dict(event="helper root", flags=128, parent=0, pose=(8,0,0,0,0,0,1))
                for flags in (128, 128 | 256):
                    ref = reader.reference(dict(legacy, flags=flags))
                    assert ref["kind"] == "unverified space" and ref["pose"] == legacy["pose"]
                    assert ref["binding"] is None
                # First nonzero main phase follows an unclassified draw.
                missed = [dict(r, caller=0, clip=0) if r["event"] == "helper root" and
                          r["frame"] == 4 else r for r in rows]
                late, _ = reader.summarize(missed)
                assert late["firstObservedMainFrame"] == 5 and late["mainPhaseGap"]
                assert all(late[k] is None for k in ("mainFrame","againstVictimCm","againstInfectedCm","introTurnDeg"))
                continuous, _ = reader.summarize([dict(r, caller=0) if r["event"] == "helper root"
                                                  and r["frame"] == 4 else r for r in rows])
                assert continuous["mainFrame"] == 5 and not continuous["mainPhaseGap"]
                assert not frames[4]["main"]["estimatedMotionCmDeg"]
                assert reader.summarize([dict(r, flags=r["flags"] | 2) for r in rows]) == (None, [])
                json.dumps([summary, frames], allow_nan=False)
        print("PASS r663 physical summaries, wrap, concurrent clips, layer arguments, release fence and missing samples")
    clip = 446043620421317055
    first = reader.MEASURED[clip]["openingCmDeg"]
    assert reader.motion(clip, .95, first) is None
    assert reader.motion(clip, -.1, first) is None
    assert reader.motion(0, 0, first) is None
    assert reader.motion(clip, 0, first) == [0, 0, 0]
    assert abs(reader.motion(clip, .705521, first)[1]+242.611) < .001
    assert reader.relative(reader.compose([0, 0, 90], [10, 20, 30]), [0, 0, 90]) == [10, 20, 30]
    print("PASS r663 measured motion interpolation, common frame and no extrapolation")


if __name__ == "__main__":
    run()
