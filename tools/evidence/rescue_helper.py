"""Physical rescue turns in one or two rescue-alignment.v2 files.

Print one JSON summary per physical rescue. --frames outputs one JSON row per
sampled draw. All angles are degrees, horizontal distances are centimetres.
The stored comparison data are derived measurements, not a universal rig.
"""
import argparse
import bisect
import collections
import json
import math
from pathlib import Path
import struct

import rescue_alignment as alignment

MEASURED = {int(k): v for k, v in json.loads(
    Path(__file__).with_name("helper_measurements.json").read_text()).items()}
ROLES = ("helper", "victim", "infected")
LOCAL, UNKNOWN_SPACE, HISTORY = 128, 256, 8


def number(bits):
    v, = struct.unpack("<f", struct.pack("<I", bits & 0xffffffff))
    return v if math.isfinite(v) else None


def wrap(degrees):
    return (degrees + 180) % 360 - 180


def planar(p):
    if not p:
        return None
    x, y, z, w = p[3:]
    dx, dz = 2*(w*y+x*z), w*w + z*z - x*x - y*y
    if math.hypot(dx, dz) < 1e-6:
        return None
    return [100*p[0], 100*p[2], math.degrees(math.atan2(dx, dz))]


def relative(p, origin):
    if not p or not origin:
        return None
    angle = math.radians(origin[2])
    c, s = math.cos(angle), math.sin(angle)
    x, z = p[0]-origin[0], p[1]-origin[1]
    return [x*c-z*s, x*s+z*c, wrap(p[2]-origin[2])]


def compose(origin, p):
    if not origin or not p:
        return None
    angle = math.radians(origin[2])
    c, s = math.cos(angle), math.sin(angle)
    return [origin[0]+p[0]*c+p[1]*s, origin[1]-p[0]*s+p[1]*c, wrap(origin[2]+p[2])]


def reference(r):
    if not r or "pose" not in r:
        return {"kind": "none" if r and r["reason"] == "none" else "unknown"}
    # Legacy rows also used Local alone when the parent check failed.
    kind = "unverified space" if r["flags"] & (UNKNOWN_SPACE | LOCAL) else "world"
    pose = planar(r["pose"])
    return dict(kind=kind, pose=r["pose"], headingDeg=pose[2] if pose else None,
                binding=r["parent"] or None)


def arguments(r):
    event = r["event"]
    info = dict(event=event, tick=r["tick"], frame=r["frame"], order=r["order"])
    if event == "helper dispatch":
        return dict(info, row=r["sequence"], generation=r["age"],
                    blend=number(r["detail"]), prior=number(r["detail"] >> 32),
                    current=r["phase"] if math.isfinite(r["phase"]) else None)
    if event == "layer":
        return dict(info, result=r["reason"], clip=r["clip"], requestedPhase=r["phase"],
                    blendSeconds=number(r["sequence"]) if r["sequence"] else None,
                    reference=reference(r) if "pose" in r else {"kind": "none"})
    return dict(info, action=r["sequence"], generation=r["age"], clip=r["clip"],
                blendSeconds=number(r["detail"]), reference=reference(r))


def opening(rows, clip, role):
    # Only an identity projection at zero is an absolute clip offset.
    offsets = [planar(r["pose"]) for r in rows if r["event"] == "projection" and
               r["role"] == role and r["clip"] == clip and r["phase"] == 0 and
               r["reason"] == "identity" and r.get("space") == "world" and "pose" in r]
    if offsets:
        if not all(offsets) or any(math.dist(p, offsets[0]) > .1 for p in offsets):
            return None, "conflicting projections"
        return offsets[0], "local projection"
    if clip in MEASURED:
        return MEASURED[clip]["openingCmDeg"], "archive estimate"
    return None, "unknown"


def motion(clip, phase, zero):
    # Interpolate the measured single-root curve only inside its observed span.
    if clip not in MEASURED or phase is None or zero is None:
        return None
    curve = MEASURED[clip]["motionCmDeg"]
    if not curve[0][0] <= phase <= curve[-1][0]:
        return None
    i = bisect.bisect_left([v[0] for v in curve], phase)
    a, b = curve[max(0, i-1)], curve[i]
    t = (phase-a[0])/(b[0]-a[0]) if i else 0
    delta = [x+t*(y-x) for x, y in zip(a[1:], b[1:])]
    base = MEASURED[clip]["openingCmDeg"]
    if math.hypot(*base[:2]) > .01:
        scale = math.hypot(*zero[:2])/math.hypot(*base[:2])
        if not .5 < scale < 2:
            return None
        delta[:2] = [v*scale for v in delta[:2]]
    return delta


def projected_motion(events, clip, phase, zero):
    """Undo the doubled channel as in ClipRoot::World, on the small-yaw branch."""
    if phase == 0 and zero[1] == "local projection":
        return [0, 0, 0]
    candidates = [r for r in events if r["event"] == "projection" and r["role"] == 0
                  and r["clip"] == clip and r["reason"] == "identity" and r.get("space") == "world"
                  and "pose" in r and abs(r["phase"]-phase) < 1e-6]
    if not candidates or zero[1] != "local projection":
        return None
    values = [relative(planar(r["pose"]), zero[0]) for r in candidates]
    if not all(values) or any(math.dist(v, values[0]) > .1 for v in values):
        return None
    x, z, angle = values[0]
    if abs(angle) >= 170:
        return None
    half = math.radians(angle/2)
    c, s = 1+math.cos(half), math.sin(half)
    return [(c*x-s*z)/(2*c), (s*x+c*z)/(2*c), angle/2]


def layer_sample(events, root, clip, intro):
    if not clip:
        return None
    if root and root["clip" if intro else "caller"] == clip:
        phase = root["phase"] if intro else number(root["age"] >> 32)
        fade = number(root["detail"] >> (0 if intro else 32))
        if phase is not None and fade is not None and 0 <= phase <= 1 and 0 <= fade <= 1:
            return dict(clip=clip, phase=phase, fade=fade, source="instance")
    # Never use a remote phase or a request as observed local playback.
    observed = [r for r in events if r["event"] == "clip" and r["role"] == 0 and
                r["clip"] == clip and r["reason"] == "measured" and 0 <= r["phase"] <= 1]
    if observed:
        return dict(clip=clip, phase=observed[-1]["phase"], fade=None, source="local query")
    return None


def summarize(rows):
    rows = [r for r in rows if not r["flags"] & HISTORY]
    if not rows or any(r["flags"] & 2 for r in rows):
        return None, []
    first = next((r for r in rows if r["event"] == "reserved"), None)
    roots = [r for r in rows if r["event"] == "helper root"]
    selected = {(r["role"], r["reason"]): r["clip"] for r in rows if r["event"] == "selected clip"}
    if not roots and not (first and selected):
        return None, []
    start = first or roots[0]
    rows = [r for r in rows if r["order"] >= start["order"]]
    release = next((r for r in rows if r["event"] in ("publish", "receive") and
                    r["role"] == 3 and r["detail"] == 7), None)
    end = release["tick"] + 1000 if release else None
    by_frame = collections.defaultdict(list)
    by_sample = collections.defaultdict(list)
    for r in rows:
        if end is not None and r["tick"] > end:
            continue
        by_frame[r["frame"]].append(r)
        if r["sample"]:
            by_sample[r["sample"]].append(r)
    intro = selected.get((0, "intro"))
    main, victim, enemy = [selected.get((i, "main")) for i in range(3)]
    offsets = [opening(rows, clip, role) for role, clip in enumerate((main, victim, enemy))]
    offsets.append(opening(rows, intro, 0))
    result = dict(host=bool(start["flags"] & 4), grab=start["grab"], press=start["press"],
                  connection=[start[k] for k in ("hostBoot","joinBoot","encounter")],
                  releaseTick=release["tick"] if release else None, introTurnDeg=None, mainFrame=None,
                  firstObservedMainFrame=None, firstObservedMainPhase=None, mainPhaseGap=False,
                  againstInfectedCm=None, againstVictimCm=None, offsets=dict(zip((*ROLES, "intro"), offsets)),
                  input="physical samples" if roots else "legacy alignment", missingSamples=0)
    frames = []
    prior = None
    requests = {}
    calls = [arguments(r) for r in rows if r["role"] == 0 and
             r["event"] in ("helper begin", "helper dispatch", "layer") and
             (end is None or r["tick"] <= end)]
    result["calls"] = calls
    call_index = 0
    last_change = last_ref = None
    first_intro = main_index = None
    for sample, group in sorted(by_sample.items()):
        raw = next((r for r in group if r["event"] == "helper root"), None)
        anchor = raw or next((r for r in group if r["event"] == "script"), None)
        if not anchor or not anchor["frame"]:
            continue
        frame, tick = anchor["frame"], anchor["tick"]
        if prior and frame == prior["frame"]:
            continue
        events = by_frame[frame]
        def poses(event):
            return {ROLES[r["role"]]: r["pose"] for r in group if r["frame"] == frame and
                    r["role"] < 3 and r["event"] == event and "pose" in r and r["space"] == "world"}
        drawn, bodies = poses("draw"), poses("body")
        same = prior and prior["sample"]+1 == sample and prior["frame"]+1 == frame and not any(
            r["event"] == "binding break" for r in group)
        if len(drawn) != 3 or (roots and not raw):
            result["missingSamples"] += 1
        ref = reference(raw)
        action = (raw["sequence"] or None) if raw else None
        gen = ((raw["age"] & 0xffffffff) or None) if raw else None
        if "pose" in ref:
            signature = (action, gen, ref)
            if not same or signature != last_ref:
                last_change = dict(tick=tick, frame=frame,
                                   observed="change" if same and last_ref else "first visible")
            last_ref = signature
        else:
            last_ref = last_change = None
        if any(r["event"] == "binding break" for r in group):
            requests.clear()
        while call_index < len(calls) and calls[call_index]["order"] <= anchor["order"]:
            call = calls[call_index]
            if call["event"] == "layer" and call["result"] == "accepted":
                requests[call["clip"]] = call
            call_index += 1
        row = dict(sample=sample, frame=frame, tick=tick, action=action, generation=gen,
                   controller=(raw["reason"] or "live") if raw else "unobserved",
                   reference=ref, referenceSince=last_change, draw=drawn, body=bodies,
                   loss=anchor["loss"], calls=[c for c in calls if c["frame"] == frame],
                   projections=[dict(clip=r["clip"], phase=r["phase"], root=r.get("pose"), input=r["reason"])
                                for r in events if r["role"] == 0 and r["event"] == "projection"])
        for field in ("draw", "body"):
            row[field+"DeltaCmDeg"] = relative(planar(row[field].get("helper")),
                                                planar(prior[field].get("helper"))) if same else None
        for label, clip, index in (("intro", intro, 3), ("main", main, 0)):
            layer = layer_sample(events, raw, clip, label == "intro")
            row[label] = layer
            if not layer:
                continue
            layer["lastAcceptedRequest"] = requests.get(clip)
            delta = projected_motion(events, clip, layer["phase"], offsets[index])
            layer["motionSource"] = "local projection" if delta else "archive interpolation"
            if not delta:
                delta = motion(clip, layer["phase"], offsets[index][0])
            if not delta:
                layer["motionSource"] = "unknown"
            previous = prior[label] if same else None
            layer["estimatedMotionCmDeg"] = delta
            layer["estimatedDeltaCmDeg"] = relative(delta, previous["estimatedMotionCmDeg"]) if (
                previous and previous["phase"] <= layer["phase"] and
                (previous["phase"] == 0 or previous["motionSource"] == layer["motionSource"])) else None
        if ref["kind"] == "world" and action and bool(row["intro"]) != bool(row["main"]):
            layer = row["intro"] or row["main"]
            zero = offsets[3 if row["intro"] else 0][0]
            layer["estimatedTargetCmDeg"] = compose(planar(ref["pose"]), compose(zero, layer["estimatedMotionCmDeg"]))
        if row["intro"] and first_intro is None and main_index is None:
            first_intro = len(frames)
        if row["main"] and main_index is None:
            main_index = len(frames)
            phase = row["main"]["phase"]
            transition = bool(same and prior["intro"] and not prior["main"])
            result.update(firstObservedMainFrame=frame, firstObservedMainPhase=phase,
                          mainPhaseGap=phase != 0 and not transition)
        frames.append(row)
        prior = row
    result["frames"] = len(frames)
    result["lastTick"] = frames[-1]["tick"] if frames else None
    result["tailMs"] = max(0, result["lastTick"] - release["tick"]) if release and frames else None
    result["gaps"] = sum(b["sample"] != a["sample"]+1 or b["frame"] != a["frame"]+1
                         for a, b in zip(frames, frames[1:]))
    if main_index is not None and not result["mainPhaseGap"]:
        at = frames[main_index]
        result.update(mainFrame=at["frame"], mainPhase=at["main"]["phase"])
        helper = planar(at["draw"].get("helper"))
        for label, i in (("againstInfectedCm", 2), ("againstVictimCm", 1)):
            actual = relative(helper, planar(at["draw"].get(ROLES[i])))
            ideal = relative(offsets[0][0], offsets[i][0])
            if actual and ideal:
                result[label] = round(math.dist(actual[:2], ideal[:2]), 3)
        if first_intro is not None and first_intro < main_index:
            span = frames[first_intro:main_index]
            result.update(introFrame=span[0]["frame"], lastIntroFrame=span[-1]["frame"])
            steps = [r["drawDeltaCmDeg"] for r in span[1:]]
            if steps and all(steps) and all(r["intro"] for r in span) and span[-1]["frame"]+1 == at["frame"] and at["sample"] == span[-1]["sample"]+1:
                result["introTurnDeg"] = round(sum(d[2] for d in steps), 3)
    return result, frames


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+")
    parser.add_argument("--frames", type=Path)
    args = parser.parse_args()
    if args.frames and args.frames.resolve() in {Path(p).resolve() for p in args.files}:
        parser.error("choose a different path for the frame output")
    out = args.frames.open("w", encoding="utf8") if args.frames else None
    try:
        for path in args.files:
            groups, health = alignment.read(path)
            for key, rows in groups.items():
                if not key[4]:
                    continue
                summary, frames = summarize(rows)
                if summary:
                    # Keep the console to one concise line. Frame details include the call arguments.
                    summary["offsetSources"] = {k: v[1] for k, v in summary.pop("offsets").items()}
                    summary["callCount"] = len(summary.pop("calls"))
                    print(json.dumps(dict(summary, lost=health["lost"], capped=health["capped"],
                                          fileWarning=health.get("warning")), allow_nan=False))
                    if out:
                        for row in frames:
                            print(json.dumps(dict(row, key=key, host=summary["host"]), allow_nan=False), file=out)
    finally:
        if out:
            out.close()


if __name__ == "__main__":
    main()
