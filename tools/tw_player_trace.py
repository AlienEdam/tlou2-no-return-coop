# SPDX-License-Identifier: GPL-3.0-only
"""Compare two private player movement sidecars by paired boot, scene, stream and source frames.

Run python tw_player_trace.py --host HOST.json --guest GUEST.json after both games close.
Exit 0 means both directions met the printed thresholds in a shared scene, 1 means
an observed mismatch, and 2 means the supplied evidence cannot confirm both views.
"""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path


# Euclidean world distance and shortest full three-dimensional rotation in degrees.
# The r38-r45 thresholds also apply to the archived post-animation comparison.
LIMITS = {
    "ownerToTimeline": (.005, .5),
    "immediate": (.05, 2.0),
    "postBody": (.15, 10.0),
    "visibleRoot": (.15, 10.0),
    "nextBeforeSet": (.20, 15.0),
}
LATE_RIG_LIMITS = {**LIMITS, "nextVisibleRootBeforeSet": (.20, 15.0)}
MIN_SAMPLES = 3
MIN_TRAVEL = .5
MIN_TURN = 30.0
MASK = (1 << 32) - 1


def integer(value, bits, minimum=0):
    if isinstance(value, bool) or not isinstance(value, (int, str)):
        raise ValueError("invalid movement identity or sequence")
    if isinstance(value, str) and (not value.isascii() or not value.isdigit()):
        raise ValueError("invalid movement identity")
    number = int(value)
    if not minimum <= number < 1 << bits:
        raise ValueError("movement identity or sequence out of range")
    return number


def read_scope(values):
    if not isinstance(values, list) or len(values) != 7:
        raise ValueError("invalid scope")
    host, guest, node, sub, look = (integer(x, 64, 1) for x in values[:5])
    if host == guest:
        raise ValueError("host and guest boots must differ")
    return host, guest, node, sub, look, integer(values[5], 32), integer(values[6], 32, 1)


def decode(document, role):
    recorded_role = document.get("role")
    if recorded_role is not None and recorded_role != role:
        raise ValueError(f"{role} input declares its role as {recorded_role!r}")
    tape = document.get("playerMovementTrace", document)
    schema = tape.get("schema") if isinstance(tape, dict) else None
    if type(schema) is not int or schema not in (1, 2):
        raise ValueError(f"{role} input has no supported player movement trace")
    build = document.get("build")
    if isinstance(build, str) and build.startswith("standalone-r"):
        revision = build.removeprefix("standalone-r")
        if revision.isascii() and revision.isdigit() and int(revision) >= 38:
            if schema != (2 if int(revision) >= 46 else 1):
                raise ValueError(f"{role} movement schema conflicts with its game mod build")
    if tape.get("role", role) != role:
        raise ValueError(f"{role} input conflicts with its recorded movement role")
    scopes = list(map(read_scope, tape["scopes"]))
    pair = None
    if "hostBoot" in tape or "guestBoot" in tape:
        pair = (integer(tape["hostBoot"], 64, 1), integer(tape["guestBoot"], 64, 1))
        if pair[0] == pair[1] or any(s[:2] != pair for s in scopes):
            raise ValueError(f"{role} input has a scope outside its paired session")
    owners = {}
    receivers = []
    for raw in tape["owners"]:
        if len(raw) != (9 if schema == 2 else 7):
            raise ValueError("invalid owner row")
        i, seq, tick, fresh, sent, post, visible, *late = raw
        scope = scopes[integer(i, 32)]
        seq, tick = integer(seq, 32), integer(tick, 64, 1)
        if fresh not in (0, 1):
            raise ValueError("invalid capture flag")
        key = scope, seq
        if key in owners:
            raise ValueError("duplicate owner frame in one stream")
        owners[key] = (bool(fresh), pose(sent), pose(post), pose(visible), tick,
                       *(pose(x) for x in late))
    for raw in tape["receivers"]:
        if len(raw) != (13 if schema == 2 else 12):
            raise ValueError("invalid receiver row")
        i, lo, hi, fraction, tick, buffered, direct, *samples = raw
        scope = scopes[integer(i, 32)]
        lo, hi, tick = integer(lo, 32), integer(hi, 32), integer(tick, 64, 1)
        if not isinstance(fraction, (float, int)) or not math.isfinite(fraction) or not 0 <= fraction <= 1:
            raise ValueError("invalid interpolation fraction")
        if buffered not in (0, 1) or direct not in (0, 1):
            raise ValueError("invalid timeline flags")
        if direct and (not buffered or not 0 < ((hi - lo) & MASK) < 1 << 31):
            raise ValueError("a direct interpolation needs two ordered endpoints")
        receivers.append((scope, lo, hi, fraction, tick, bool(direct), [pose(x) for x in samples]))
    failures = {}
    for i, count, seq, tick in tape["setFailures"]:
        scope = scopes[integer(i, 32)]
        if scope in failures:
            raise ValueError("duplicate native placement failure scope")
        failures[scope] = {"count": integer(count, 64, 1), "lastLowerSequence": integer(seq, 32),
                           "lastReceiverTick": integer(tick, 64, 1)}
    return owners, receivers, pair, failures, integer(tape["unscopedSetFailures"], 64), schema


def pose(values):
    if values is None:
        return None
    if (not isinstance(values, list) or len(values) != 7 or
            any(isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) for v in values)):
        raise ValueError("invalid or non-finite transform")
    q = tuple(values[3:])
    length = math.sqrt(dot(q, q))
    if max(map(abs, values[:3])) > 1e6 or not .9 < length < 1.1:
        raise ValueError("transform outside game bounds")
    return tuple(values[:3]), tuple(x / length for x in q)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def conjugate(q):
    return -q[0], -q[1], -q[2], q[3]


def multiply(a, b):
    x, y, z, w = a
    u, v, s, t = b
    return (w*u+x*t+y*s-z*v, w*v+y*t+z*u-x*s,
            w*s+z*t+x*v-y*u, w*t-x*u-y*v-z*s)


def rotate(q, v):
    return multiply(multiply(q, (*v, 0)), conjugate(q))[:3]


def angle(a, b):
    return math.degrees(2 * math.acos(min(1.0, abs(dot(a, b)))))


def blend(a, b, f):
    qa, qb = a[1], b[1]
    d = dot(qa, qb)
    if d < 0:
        qb = tuple(-x for x in qb)
        d = -d
    wa, wb = 1-f, f
    if d < .9995:
        theta = math.acos(d)
        wa = math.sin((1-f)*theta) / math.sin(theta)
        wb = math.sin(f*theta) / math.sin(theta)
    q = tuple(x*wa+y*wb for x, y in zip(qa, qb))
    length = math.sqrt(dot(q, q))
    return tuple(x+(y-x)*f for x, y in zip(a[0], b[0])), tuple(x/length for x in q)


def relative(anchor, child):
    inverse = conjugate(anchor[1])
    return (rotate(inverse, tuple(y-x for x, y in zip(anchor[0], child[0]))),
            multiply(inverse, child[1]))


def compose(anchor, offset):
    delta = rotate(anchor[1], offset[0])
    return tuple(x+y for x, y in zip(anchor[0], delta)), multiply(anchor[1], offset[1])


def difference(a, b):
    return math.dist(a[0], b[0]), angle(a[1], b[1])


def heading(transform):
    # Retail is Y-up, facing +Z at identity. A vertical forward axis has no yaw.
    x, _, z = rotate(transform[1], (0, 0, 1))
    return math.degrees(math.atan2(x, z)) if math.hypot(x, z) > .01 else None


def motion_coverage(points):
    """Measure directly observed continuous horizontal travel and change in facing."""
    previous = None
    group = []
    travel = turn = 0.0
    for _, seq, p in sorted(points, key=lambda value: value[0]):
        if previous:
            prior_seq, prior_p = previous
            if ((seq-prior_seq) & MASK) > 96 or math.dist(p[0], prior_p[0]) > 4.0:
                group = []  # A gap or teleport cannot be evidence of walking/turning.
        facing = heading(p)
        for last, last_heading in group:
            travel = max(travel, math.hypot(p[0][0]-last[0][0], p[0][2]-last[0][2]))
            if facing is not None and last_heading is not None:
                turn = max(turn, abs((facing-last_heading+180) % 360-180))
        group.append((p, facing))
        previous = seq, p
    return travel, turn


def scene_key(scope):
    return scope[0], scope[1], scope[2], scope[3], scope[5]


def scope_labels(scope):
    return dict(zip(("hostBoot", "guestBoot", "node", "sub", "look", "start", "stream"), scope))


def summarize(ranges):
    return {name: {"samples": len(rows), "maxDistance": round(max(x[0] for x in rows), 5),
                   "maxDegrees": round(max(x[1] for x in rows), 4)}
            for name, rows in ranges.items() if rows}


def compare_group(scope, rows, owners, schema):
    limits = LATE_RIG_LIMITS if schema == 2 else LIMITS
    measured_from_target = {"immediate", "postBody", "nextBeforeSet"} if schema == 2 else {"immediate"}
    skipped = Counter()
    observed = Counter()
    stages = defaultdict(list)
    between_writes = defaultdict(list)
    uncertain = Counter()
    failures = []
    points = []
    def measured(name, error, lo, hi, tick):
        distance, degrees = error
        stages[name].append(error)
        max_d, max_q = limits[name]
        if distance > max_d or degrees > max_q:
            observed[name] += 1
            failures.append((max(distance/max_d, degrees/max_q), {
                "stage": name, "lower": lo, "upper": hi, "receiverTick": tick,
                "distance": round(distance, 5), "degrees": round(degrees, 4),
            }))
    for _, lo, hi, fraction, tick, direct, samples in rows:
        target, immediate, post, visible, following = samples[:5]
        next_visual = samples[5] if schema == 2 else None
        if target:
            for name, stage in (("immediateFromSet", immediate), ("postBodyFromSet", post),
                                ("nextFromSet", following)):
                if stage:
                    between_writes[name].append(difference(target, stage))
            if immediate:
                # The game's accepted position must reflect this exact selected
                # target regardless of how TW chose it or retained its endpoints.
                measured("immediate", difference(target, immediate), lo, hi, tick)
            if schema == 2:
                # The replica keeps this one target through both phases, also
                # when it was selected by prediction or recovery.
                for name, stage in (("postBody", post), ("nextBeforeSet", following)):
                    if stage:
                        measured(name, difference(target, stage), lo, hi, tick)
        endpoints = [owners.get((scope, seq)) for seq in (lo, hi)]
        if any(x is None for x in endpoints):
            skipped["ownerEndpointAbsent"] += 1
            continue
        if not all(x[0] for x in endpoints):
            skipped["ownerCaptureRepeated"] += 1
            continue
        a, b = endpoints
        if target is None or a[1] is None or b[1] is None:
            skipped["sourceOrTargetAbsent"] += 1
            continue
        # Nonlinear easing, transition from stock lerp and extrapolation alter the
        # drawn target intentionally. The sampled per-PC deviations above remain
        # meaningful; such rows cannot independently verify the source interpolation.
        if not direct:
            skipped["predictionHoldOrCorrection"] += 1
            # The precise animation pose during an extrapolated interval is
            # unknown. If measured neighbouring owner offsets are stable, a
            # large peer deviation from the actual target still needs explaining.
            # This can withhold confirmation without blaming TW's prediction.
            neighbour = b
            if lo == hi:
                neighbour = next((near for ds in (-1, 1, -2, 2, -3, 3)
                                  if (near := owners.get((scope, (lo+ds) & MASK))) and near[0]), None)
            if neighbour and neighbour[1]:
                if schema == 2:
                    offsets = [("visibleRoot", 2, 3, visible), ("nextVisibleRootBeforeSet", 5, 6, next_visual)]
                else:
                    offsets = [("postBody", 1, 2, post), ("visibleRoot", 1, 3, visible),
                               ("nextBeforeSet", 1, 2, following)]
                for name, base, index, stage in offsets:
                    if stage is None or any(p[k] is None for p in (a, neighbour) for k in (base, index)):
                        continue
                    lhs = relative(a[base], a[index])
                    rhs = relative(neighbour[base], neighbour[index])
                    spread_d, spread_q = difference(lhs, rhs)
                    if spread_d <= .04 and spread_q <= 3:
                        offset = lhs if lo == hi else blend(lhs, rhs, fraction)
                        err_d, err_q = difference(compose(target, offset), stage)
                        limit_d, limit_q = limits[name]
                        if err_d > limit_d or err_q > limit_q:
                            uncertain[name] += 1
            continue
        owner_target = blend(a[1], b[1], fraction)
        errors = {"ownerToTimeline": difference(owner_target, target)}
        if immediate:
            errors["immediate"] = difference(target, immediate)
        else:
            skipped["immediateAbsent"] += 1
        if schema == 2:
            if post:
                errors["postBody"] = difference(target, post)
            else:
                skipped["remotePostBodyAbsent"] += 1
        elif a[2] and b[2]:
            expected_post = compose(target, blend(relative(a[1], a[2]), relative(b[1], b[2]), fraction))
            if post:
                errors["postBody"] = difference(expected_post, post)
            else:
                skipped["remotePostBodyAbsent"] += 1
            if following:
                errors["nextBeforeSet"] = difference(expected_post, following)
            else:
                skipped["nextPreSetAbsent"] += 1
        else:
            skipped["ownerPostBodyAbsent"] += 1
        rig_anchor = 2 if schema == 2 else 1
        if a[rig_anchor] and b[rig_anchor] and a[3] and b[3]:
            # The current schema uses the actor bracketing the owner's rig read.
            # The owner's separate movement since send is outside the selected peer pose.
            expected_vis = compose(target, blend(relative(a[rig_anchor], a[3]), relative(b[rig_anchor], b[3]), fraction))
            if visible:
                errors["visibleRoot"] = difference(expected_vis, visible)
            else:
                skipped["remoteVisibleRootAbsent"] += 1
        else:
            skipped["ownerVisibleRootAbsent"] += 1
        if schema == 2:
            # The remote still owns the previously selected presentation target.
            # The owner may have moved again by its next (differently paced) tick.
            if following is not None:
                errors["nextBeforeSet"] = difference(target, following)
            else:
                skipped["nextPreSetAbsent"] += 1
            if a[5] and a[6] and b[5] and b[6]:
                offset = blend(relative(a[5], a[6]), relative(b[5], b[6]), fraction)
                if next_visual is not None:
                    errors["nextVisibleRootBeforeSet"] = difference(compose(target, offset), next_visual)
                else:
                    skipped["nextVisibleRootAbsent"] += 1
            else:
                skipped["ownerNextBodyOrVisibleRootAbsent"] += 1
        for name, (distance, degrees) in errors.items():
            if name not in measured_from_target:
                measured(name, (distance, degrees), lo, hi, tick)
        if len(errors) == len(limits):
            points.append((tick, lo, owner_target))

    travel, turn = motion_coverage(points)
    distinct = len({row[1] for row in points})
    coverage = (distinct >= MIN_SAMPLES and travel >= MIN_TRAVEL and turn >= MIN_TURN)
    status = "mismatch" if failures else ("matched" if coverage and not uncertain else "insufficient")
    return {"scope": scope_labels(scope), "status": status, "receiverSamples": len(rows),
            "completeDistinctFrames": distinct, "observedHorizontalTravel": round(travel, 4),
            "observedFacingChangeDegrees": round(turn, 3), "excluded": dict(skipped),
            "stages": summarize(stages), "receiverDisplacementFromSelectedTarget": summarize(between_writes),
            "mismatchesByStage": dict(observed), "unresolvedLateDriftDuringPredictionOrCorrection": dict(uncertain),
            "largestMismatches": [row[1] for row in sorted(failures, key=lambda x: -x[0])[:6]]}


def direction(owners, receivers, failed_sets, unscoped_failures, schema):
    groups = defaultdict(list)
    for row in receivers:
        groups[row[0]].append(row)
    matched_scenes = set()
    results = []
    for scope in dict.fromkeys((*groups, *failed_sets)):
        result = compare_group(scope, groups[scope], owners, schema)
        if scope in failed_sets:
            result["status"] = "mismatch"
            result["nativeSetFailures"] = failed_sets[scope]
        if result["status"] == "matched":
            matched_scenes.add(scene_key(scope))
        results.append(result)
    if unscoped_failures or any(x["unresolvedLateDriftDuringPredictionOrCorrection"] for x in results):
        matched_scenes.clear()
    status = "mismatch" if any(x["status"] == "mismatch" for x in results) else (
        "matched" if matched_scenes else "insufficient")
    return {"status": status, "streams": results, "unscopedSetFailures": unscoped_failures}, matched_scenes


def analyze(host_document, guest_document):
    try:
        if any(not isinstance(x, dict) for x in (host_document, guest_document)):
            raise ValueError("both inputs must be movement JSON objects")
        host_build = host_document.get("build")
        guest_build = guest_document.get("build")
        if host_build is not None and guest_build is not None and host_build != guest_build:
            raise ValueError("the captures identify different game mod builds")
        host_owners, host_draws, host_pair, host_failures, host_unscoped, schema = decode(host_document, "host")
        guest_owners, guest_draws, guest_pair, guest_failures, guest_unscoped, guest_schema = decode(guest_document, "guest")
        if schema != guest_schema:
            raise ValueError("the two private movement sidecars use different sampling schemas")
        if host_pair and guest_pair and host_pair != guest_pair:
            raise ValueError("the two private movement sidecars come from different paired sessions")
    except (IndexError, KeyError, ValueError, TypeError) as exc:
        return {"status": "insufficient", "reason": str(exc)}
    client, client_scenes = direction(guest_owners, host_draws, host_failures, host_unscoped, schema)
    host, host_scenes = direction(host_owners, guest_draws, guest_failures, guest_unscoped, schema)
    common = client_scenes & host_scenes
    if client["status"] == "mismatch" or host["status"] == "mismatch":
        status = "mismatch"
    else:
        status = "matched" if common else "insufficient"
    result = {"status": status, "guestOnHost": client, "hostOnGuest": host,
              "matchedSharedScenes": [list(scene) for scene in sorted(common)],
              "sampleRequirements": {"distinctCompleteInterpolations": MIN_SAMPLES,
                                     "horizontalTravel": MIN_TRAVEL, "facingDegrees": MIN_TURN,
                                     "distanceAndDegreesByStage": LATE_RIG_LIMITS if schema == 2 else LIMITS}}
    if status == "insufficient":
        result["reason"] = "Both directions need fresh, moving and turning owner frames with final peer observations in one shared scene."
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True, help="movement sidecar from the session host")
    parser.add_argument("--guest", type=Path, required=True, help="movement sidecar from the session client")
    parser.add_argument("--output", type=Path, help="optional private JSON report path")
    args = parser.parse_args()
    try:
        result = analyze(*(json.loads(path.read_text(encoding="utf-8-sig")) for path in (args.host, args.guest)))
    except (ValueError, OSError) as exc:
        result = {"status": "insufficient", "reason": str(exc)}
    encoded = json.dumps(result, indent=2, allow_nan=False)
    if args.output:
        args.output.write_text(encoded+"\n", encoding="utf-8")
    print(encoded)
    return {"matched": 0, "mismatch": 1, "insufficient": 2}[result["status"]]


if __name__ == "__main__":
    raise SystemExit(main())

