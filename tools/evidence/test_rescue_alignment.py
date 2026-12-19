"""Offline counterexamples for the paired rescue reader."""
import json
from pathlib import Path
import struct
import tempfile
import rescue_alignment as ra


def pack(event, pose=0., reason="", **fields):
    return ra.ROW.pack(*(fields.get(k, 0) for k in ra.FIELDS), pose, 0., 0., 0., 0., 0., 1.,
                       event.encode(), reason.encode() if isinstance(reason, str) else reason)


def batch(rows, at=0):
    return (pack("alignment-v2", sequence=len(rows), order=at)+b"".join(rows)
            + pack("committed-v2", sequence=len(rows), order=at, reason=bytes(56)+struct.pack("<Q", len(rows))))


def generate(seat, press=1, skew=0, delays=(2, 2), moving=False, repeat=False, missing=False, mode="full"):
    rows = []

    def add(event, ms, role=3, x=None, sample=0, reason="", op=0, parent=0, seq=0, detail=0, flags=0):
        rows.append(pack(event, x or 0., reason, utc=134000000000000000+(press*10000+ms+seat*skew)*10000,
                         order=len(rows)+1, frame=100+ms//16 if role!=2 else 0, sample=sample, role=role,
                         flags=flags | (2 if seat else 4) | int(x is not None), scope=seat+1, hostBoot=11, joinBoot=22,
                         encounter=33, grab=77, press=press, spawner=45, sequence=seq, detail=detail,
                         op=op, parent=parent, caller=op+100, clip=51))
    if not seat:
        add("press", 0)
        add("start gate", 1, 0, reason="no echo", seq=4)
        add("signed intro", 65, 0, reason="accepted", seq=8, detail=51)
    for sender, delay in enumerate(delays):
        if delay is not None:
            add("send" if sender == seat else "receive", 3+(0 if sender == seat else delay), seq=sender+10, detail=5)
    for sample in range(1, 10):
        t = 16*sample
        x = .13*sample if moving else .16 if not seat and sample >= 4 else 0.
        if not seat and sample == 4:
            def stage(event, op, name, parent=0, flags=0):
                add(event, t-5, 0, x if event != "finished" else None, reason=name, op=op, parent=parent, flags=flags)
            if repeat:
                stage("asked", 10, "ordinary locator")
                for n in (11, 12):
                    stage("asked", n, "native setter")
                    stage("issued", n, "native setter")
            for event in ra.STAGES[:2]:
                stage(event, 20, "partner return", flags=ra.LOCAL if mode=="local" else 0)
            for event in ra.STAGES:
                stage(event, 21, "rig commit", parent=20)
            stage("finished", 20, "partner return", flags=ra.REJECTED if mode=="rejected" else 0)
            if mode!="missing":
                stage("readback", 20, "partner return")
        add("script", t, sample=sample)
        for role in range(3):
            if missing and role==2 and sample==4:
                add("unbound", t, role, sample=sample)
                continue
            value = x if role == 0 else 0.
            add("body", t, role, value, sample)
            add("draw", t, role, value, sample)
    return rows


def test():
    with tempfile.TemporaryDirectory() as d:
        a, b = Path(d)/"A.bin", Path(d)/"B.bin"

        def compare(**opts):
            for seat, path in enumerate((a, b)):
                path.write_bytes(batch(generate(seat, **opts)))
            return next(ra.analyze(ra.read(a)[0], ra.read(b)[0]))

        def helper(record):
            return record["world"]["helper"][10]

        # Three host rescues with no guest request. Only accepted guest
        # hold offers carry the reverse direction, outside the press groups.
        for seat, path in enumerate((a, b)):
            rows = []
            for press in range(1, 4):
                rows.extend(generate(seat, press, skew=35, delays=(2, None)))
                rows.append(pack("send" if seat else "receive", utc=134000000000000000+
                                 (press*10000+(35 if seat else 3))*10000, order=press, role=3,
                                 flags=ra.CLOCK_OFFER, hostBoot=11, joinBoot=22, encounter=33,
                                 grab=666, sequence=press, age=9, detail=1))
            path.write_bytes(batch(rows))
        assists = list(ra.analyze(ra.read(a)[0], ra.read(b)[0]))
        assert len(assists) == 3 and all(r["offsetRangeMs"] == [32., 37.] for r in assists)
        print("PASS r639 three host rescues with reverse guest offers and no guest request")
        base = compare(skew=137)
        rows = next(iter(ra.read(a)[0].values()))
        draw = next(r for r in rows if r["event"] == "draw" and r["sample"] == 4 and not r["role"])
        for r in rows:
            r["loss"] = 7
        assert ra.trace(rows, draw)["writer"].startswith("partner return")
        draw["loss"] += 1
        assert ra.trace(rows, draw)["writer"] == "candidates"
        draw["loss"] -= 1
        # L8, helper X relative to the earlier draw. Synthetic nested
        # writer precedes the body, but the following display is delayed.
        for r in rows:
            if r["role"] or not r["sample"] or r["sample"] not in (4, 5, 6):
                continue
            i = r["sample"]-4
            r["frame"] = 15539+i
            shift = (0., .277518, .425396, .52)[i + int(r["event"] == "body")]
            r["position"] = (shift, 0., 0.)
        for r in rows:
            if r["op"] and "position" in r:
                r["position"] = (.277518, 0., 0.)
        draws = [r for r in rows if not r["role"] and r["event"] == "draw" and r["sample"] in (5, 6)]
        for r in draws:
            result = ra.trace(rows, r)
            prior, current = result["bodies"]
            assert result["writer"] == "candidates" and prior["matches"] and not current["matches"]
            assert prior["frame"] == r["frame"]-1 and prior["firstDraw"]["frame"] == r["frame"]
            assert result["timeline"][-1]["event"] == "draw"
        print("PASS r639 L8 delayed draws at 15540 and 15541, interval losses and earlier loss")
        assert base["offsetRangeMs"] == [135., 139.]
        assert helper(base)["writer"].startswith("A helper partner return #20")
        assert base["relative"]["helper"][10]["samples"] == [4, 4]
        assert base["A"]["start"]["state"] == "late"
        assert ra.starts([dict(event="start gate", reason="gate"), dict(event="receive", detail=7)])["state"]=="unknown"
        assert len(base["A"]["localSteps"]) == len(base["A"]["relativeSteps"]) == 1
        step = compare(missing=True, repeat=True)
        assert helper(step)["samples"] == [4, 4] and helper(step)["writer"] == "candidates"
        assert [c["op"] for c in helper(step)["evidence"]["A helper"]["candidates"]] == [10, 11, 12, 20, 21]
        assert step["relative"]["helper"][10]["samples"] == [5, 5]
        for mode in ("local", "rejected", "missing"):
            assert helper(compare(mode=mode))["writer"] == "candidates"
        assert helper(compare(moving=True))["state"] == "not observed"
        for skew, delays in ((32, (2, None)), (0, (2, 66))):
            result = compare(skew=skew, moving=True, delays=delays)
            assert helper(result)["state"] == "unknown"
            assert result["world"]["helper"][20]["state"] == "unknown"
        for seat, path in enumerate((a, b)):
            r = generate(seat, delays=(2, None))
            s = generate(seat, press=2, delays=(None, 2))
            path.write_bytes(batch(r)+batch(s, len(r)+2))
        left, info = ra.read(a)
        pooled = list(ra.analyze(left, ra.read(b)[0]))
        assert all(helper(r)["samples"] == [4, 4] for r in pooled)
        assert list(ra.analyze(left, {}))[0]["A"]["localSteps"]
        prefix = a.read_bytes()
        for tail in (pack("draw"), b"torn", batch(r)[:-1], batch(r)[:-ra.ROW.size]):
            a.write_bytes(prefix+tail)
            recovered, h = ra.read(a)
            assert recovered == left and h["rows"] == info["rows"] and h["warning"]
        print("PASS r639 clock range, one-way, 2/66 ms, pooled attempts, guard then late start, committed prefix")
        print("PASS r639 missing infected, local step, serial grouping, repeated operations, rejected completion and local space")
        print(json.dumps(dict(stable=helper(base)["writer"], repeated=helper(step)["writer"], rows=info["rows"])))


if __name__ == "__main__":
    test()
