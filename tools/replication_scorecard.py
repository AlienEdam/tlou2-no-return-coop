"""Score a collected Standalone session. All inputs and outputs are in the archive."""
import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import json
import math
import re
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names
import struct

import melee_trace as mt
import enemy_motion
import death_outcomes
import human_replication


ARCHETYPES = ("runner", "stalker", "clicker", "shambler", "other")
FAMILIES = ("ordinary motion", "knife hit", "knife chain", "finisher or execution",
            "infected swing", "grab entry", "grab struggle", "grab release or escape",
            "hit reaction or stun", "death")
WINDOWS = {1: "entry", 8: "first contact", 32: "release", 64: "first ordinary draw"}
BODIES = ("player", "infected")
METRICS = ("geometry", "side", "pose", "step", "presence", "delay", "cause", "debit", "hold")
FIELDS = ("hostBoot", "guestBoot", "run", "encounter", "spawner", "occurrence", "hostId", "guestId")
LIMITS = dict(position_m=0.30, yaw_deg=15, held_ms=200, step_m=1,
              reaction_ms=125, death_hold_ms=4000)
VERSION = 2
SIDE_MARGIN = 0.15
SEATS = ("PC1", "LAN")
def sid(name):
    value = 14695981039346656037
    for byte in name.encode("ascii"):
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return str(value)


SIDS = {int(sid("infected-" + name)): name for name in ARCHETYPES[:-1]}
SIDS[int(sid("infected-bloater"))] = "other"
SIDS[int(sid("infected-shambler-wave-manager"))] = "shambler"
MOTION_KINDS = ("runner", "stalker", "clicker", "shambler", "bloater", "untyped", "human")


def number(x):
    return int(x, 0) if isinstance(x, str) else int(x or 0)


def target(row):
    key = tuple(number(row.get(k)) for k in FIELDS)
    return key if all(key[:5]) and all(key[6:]) else None


def trace_target(c):
    return (*c["room"], c["spawn"], c["occ"], c["host"], c["guest"])


def archetype(value):
    if isinstance(value, str) and value.startswith("infected-"):
        if value == "infected-shambler-wave-manager":
            return "shambler"
        name = value[9:]
        return name if name in ARCHETYPES else "other"
    try:
        return SIDS.get(number(value))
    except ValueError:
        return None


class Births:
    def __init__(self, statuses):
        self.ids = defaultdict(set)
        self.human_evidence = human_replication.birth_evidence(statuses, target, number)
        for key in self.human_evidence:
            self.ids[key[:-1]].add((key[-1], "human"))
        rooms = set()
        historic = {}
        for status in statuses.values():
            births = status.get("enemies", {}).get("waveSpawnOrder", {})
            room = tuple(number(births.get(k)) for k in FIELDS[:4])
            rooms.add(room)
            for row in births.get("history", []):
                key = target(row)
                if key and row.get("archetype"):
                    self.ids[key[:-1]].add((key[-1], archetype(row["archetype"])))
            # Pre-history archives retain both independently resolved rigs on signed actions.
            role = status.get("role")
            witnessed = set()
            for action in status.get("enemies", {}).get("wholePairedActions", {}).get("actions", []):
                key = target(action)
                if key:
                    for landmark in ("first", "contact", "release"):
                        body = ((action.get(landmark) or {}).get("sample") or {}).get("infected") or {}
                        if (number(body.get("id")) == key[-2 if role == "host" else -1]
                                and body.get("generation") and body.get("rig") and body.get("resolvedBody")):
                            witnessed.add(key)
                            break
            if role in ("host", "guest"):
                historic.setdefault(role, set()).update(witnessed)
            for row in births.get("records", []):
                if all(room) and row.get("archetype") and row.get("hostId"):
                    prefix = (*room, number(row["spawner"]), number(row["occurrence"]), number(row["hostId"]))
                    self.ids[prefix].add((number(row.get("guestId")), archetype(row["archetype"])))

            appearance = status.get("enemies", {}).get("spawnAppearance", {}).get("native", {})
            evidence = list(appearance.get("rows", []))
            if appearance.get("lastSpawn"):
                evidence.append(appearance["lastSpawn"])
            for r in evidence:
                expected, actual = r.get("expected") or {}, r.get("actual") or {}
                if r.get("outcome") != "header_and_measured_rig_match" or expected.get("body") != actual.get("body"):
                    continue
                boots = (number(r.get("hostBoot", appearance.get("hostBoot"))),
                         number(r.get("joinBoot", appearance.get("joinBoot"))))
                host, guest = number(expected.get("actorId")), number(actual.get("actorId"))
                prefix = (*boots, number(r.get("run")), number(r.get("encounter")), number(r.get("spawner")),
                          number(r.get("occurrence")), host)
                if not all(prefix[:5]) or not host or not guest or actual.get("body") not in ("human","infected"):
                    continue
                if expected.get("archetype") != actual.get("archetype"):
                    continue
                kind = "human" if actual["body"] == "human" else archetype(actual.get("archetype")) or "other"
                self.ids[prefix].add((guest, kind))

        # Stock named infected have both a typed recipe SID and an occurrence SID.
        # Only use them for earlier rooms whose final birth register was replaced.
        # Mixed/custom recipes and asymmetric IDs require a measured birth.
        recipes = {int(sid("npc-infected-" + typ + "-1")): typ for typ in (*ARCHETYPES[:-1], "bloater")}
        if "host" in historic and "guest" in historic:
            for key in historic["host"] & historic["guest"]:
                typ = recipes.get(key[4])
                if key[:4] in rooms or self.ids.get(key[:-1]) or not typ:
                    continue
                entity = int(sid(f"npc-infected-{typ}-1-{key[5]}"))
                if key[-2:] == (entity, entity):
                    self.ids[key[:-1]].add((entity, typ if typ in ARCHETYPES else "other"))

    def get(self, key):
        kinds = {v for guest, v in self.ids[key[:-1]] if guest in (0, key[-1])}
        kinds.discard(None)
        return next(iter(kinds)) if len(kinds) == 1 else None


def counter():
    return {"passed": 0, "eligible": 0, "missing": 0}


def record(count, verdict):
    if verdict is None:
        count["missing"] += 1
    else:
        count["eligible"] += 1
        count["passed"] += int(verdict)


def quantile(values, p):
    if not values:
        return None
    xs = sorted(values)
    rank = p * (len(xs) - 1)
    lo = math.floor(rank)
    return xs[lo] + (xs[math.ceil(rank)] - xs[lo]) * (rank - lo)


def errors(values):
    return {name: {f"p{q}": quantile([v[i] for v in values], q / 100) for q in (50, 90)}
            for i, name in enumerate(("position_m", "yaw_deg"))}


class Sheet:
    def __init__(self, births):
        self.births = births
        self.rows = {}
        self.samples = defaultdict(list)
        self.issues = []
        self.untyped = set()
        self.humans = set()
        self.unclassified = Counter()
        self.unassigned_steps = []
        for kind in (*ARCHETYPES, *(("human",) if births.human_evidence else ())):
            for family in FAMILIES:
                self.rows[kind, family] = dict(archetype=kind, family=family,
                    metrics={m: counter() for m in METRICS}, windows={}, evidence=[])

    def row(self, key, family):
        if key:
            kind = self.births.get(key)
            if kind == "human":
                self.humans.add(key)
            if kind:
                return self.rows[kind, family]
            self.untyped.add(key)
        return None

    def geometry(self, row, window, role, poses):
        if row["archetype"] == "human" and role == "infected":
            role = "human"
        measure = None
        if poses:
            distance, yaw, measure = mt.metric(*poses)
            self.samples[row["archetype"], row["family"], window, role].append((distance, yaw))
        detail = row["windows"].setdefault(window, {}).setdefault(role, counter())
        record(detail, measure)
        record(row["metrics"]["geometry"], measure)
        return role

    def finish(self):
        for (kind, family), row in self.rows.items():
            all_samples = []
            for window, roles in row["windows"].items():
                for role, count in roles.items():
                    values = self.samples[kind, family, window, role]
                    count.update(errors=errors(values))
                    all_samples.extend(values)
            row["errors"] = errors(all_samples)
        return list(self.rows.values())


def read_json(path):
    return json.loads(path.read_bytes())


def load_archive(folder, selected_only=False):
    if not folder.is_dir() or not any((folder / s).is_dir() for s in (*SEATS, "PC2")):
        raise ValueError("expected a collected session directory containing seat folders")
    paths = {s: folder / s for s in SEATS}
    if not paths["LAN"].exists() and (folder / "PC2").is_dir():
        paths["LAN"] = folder / "PC2"
    statuses, traces, issues = {}, [], []
    manifest = (folder / "manifest.json").is_file()
    machines = read_json(folder / "manifest.json").get("machines", {}) if manifest else {}
    hashes = mt.manifest_hashes(folder)
    seen = set()
    for seat, directory in paths.items():
        machine = machines.get(directory.name, {})
        chosen = machine.get("selectedStatus", recording_names.recorded(directory / "NoReturnCoop.status.json").name)
        if not isinstance(chosen, str) or not re.fullmatch(r"NoReturn(?:Coop|Standalone)\.status(?:\.\d+\.\d+)?\.json", chosen):
            raise ValueError("invalid collector status filename")
        status = directory / chosen
        if status.is_file():
            if "selectedStatus" in machine:
                human_replication.verify_selected(status, machine)
            statuses[seat] = read_json(status)
        else:
            issues.append(f"{directory.name} status missing")
        before = len(traces)
        for path in sorted(recording_names.recordings(directory, "NoReturnCoop.trace.*.bin", recursive=True)):
            member = (seat, path.relative_to(directory).as_posix())
            seen.add(member)
            try:
                if manifest and member not in hashes:
                    raise ValueError("trace absent from collector manifest")
                if selected_only:
                    proc = statuses.get(seat, {})
                    if path.name not in recording_names.names(f"NoReturnCoop.trace.{proc.get('processId')}.{proc.get('processCreationFiletime')}.bin"):
                        continue
                traces.append(mt.Trace(path, seat, hashes.get(member)))
            except (OSError, ValueError, struct.error) as exc:
                issues.append(f"{directory.name}/{path.name} | {exc}")
        if len(traces) == before:
            issues.append(f"{directory.name} has no readable trace")
    issues.extend(f"{s}/{p} missing from archive" for s, p in sorted(hashes.keys() - seen))
    builds = {s.get("build") for s in statuses.values()}
    roles = [s.get("role") for s in statuses.values()]
    if len(builds) > 1 or len(set(roles)) != len(roles) or any(r not in ("host", "guest") for r in roles):
        raise ValueError("status journals disagree on build or seat roles")
    paired_path = folder / "paired-actions.json"
    if paired_path.is_file():
        paired = read_json(paired_path)
        if builds and paired.get("build") not in builds:
            raise ValueError("paired-actions build differs from status")
    else:
        paired = {}
        issues.append("paired-actions.json absent; using the two status journals and signed traces")
    return statuses, traces, paired, issues, {s: p.name for s, p in paths.items()}


class Clocks:
    """Match the same process and pairing interval before using a packet-bracket fit."""
    def __init__(self, traces):
        self.traces = {t.identity: t for t in traces}
        self.timeline, groups, self.ambiguous = mt.controls(traces)
        self.fits = {key: fit for key, samples in groups.items() if (fit := mt.fit_clock(samples))}
        self.starts = {t.identity: [r.q for r in t.control if r.kind == 17] for t in traces}

    def interval(self, t, q):
        return bisect_right(self.starts[t.identity], q)

    def compare(self, room, pc, lan):
        a, aq = pc
        b, bq = lan
        key = (tuple(room[:2]), (a.identity, self.interval(a, aq)), (b.identity, self.interval(b, bq)))
        fit = self.fits.get(key)
        if not fit or a.plugin != b.plugin or a.image != b.image:
            return None
        x = bq / b.freq
        def convert(seconds):
            return fit["intercept"] + fit["slope"] * (seconds - fit["origin"])
        if not (fit["low"] <= x <= fit["high"] and
                convert(fit["low"]) - fit["uncertainty"] <= aq / a.freq <= convert(fit["high"]) + fit["uncertainty"]):
            return None
        return 1000 * (convert(x) - aq / a.freq), 1000 * fit["uncertainty"]

    def from_tick(self, seat, room, tick):
        candidates = []
        for t in self.traces.values():
            if t.seat != seat or room not in t.rooms.values() or not t.clock_anchors:
                continue
            anchors = t.clock_anchors
            if not anchors[0][1] <= tick <= anchors[-1][1]:
                continue
            q, ms = next(a for a in reversed(anchors) if a[1] <= tick)
            candidates.append((t, q + (tick - ms) * t.freq / 1000))
        return candidates[0] if len(candidates) == 1 else None

    def onset(self, room, owner_seat, owner_tick, observer_seat, observer_tick):
        if owner_seat == observer_seat:
            return None
        readings = {seat: self.from_tick(seat, room, tick)
                    for seat, tick in ((owner_seat, owner_tick), (observer_seat, observer_tick))}
        if not all(readings.values()):
            return None
        result = self.compare(room, readings["PC1"], readings["LAN"])
        if result:
            delta, uncertainty = result
            # Each local uptime/QPC conversion includes one Windows tick of quantization.
            return (delta if owner_seat == "PC1" else -delta), uncertainty + 32
        return None

def lateral_offsets(poses):
    if not poses or len(poses) != 2 or any(p is None for p in poses):
        return None
    values = tuple(mt.relative(*side)[1] for side in zip(*poses))
    return values if all(math.isfinite(v) for v in values) else None


def lateral(poses):
    offsets = lateral_offsets(poses)
    if offsets is None:
        return None
    owner, observer = offsets
    if abs(owner) < SIDE_MARGIN:
        return "centred"
    return owner * observer > 0


def frozen(samples):
    """Return pass/fail only for an uninterrupted evaluated observer-layer interval."""
    frames = {}
    for s in samples:
        if not s["clip"] or s["phase"] is None or not s["mask"] & 2:
            continue
        f = s["render"]
        if f in frames and frames[f] != s:
            return None
        frames[f] = s
    last = None
    span_start = held_start = 0
    covered = False
    for f, s in sorted(frames.items()):
        if (not last or f != last["render"] + 1 or s["uptime"] < last["uptime"] or
                (s["entity"], s["generation"], s["ticket"]) != (last["entity"], last["generation"], last["ticket"])):
            span_start = held_start = s["uptime"]
        elif s["clip"] != last["clip"] or abs(s["phase"] - last["phase"]) > 1e-5:
            held_start = s["uptime"]
        if s["uptime"] - held_start > LIMITS["held_ms"]:
            return False
        covered |= s["uptime"] - span_start >= LIMITS["held_ms"]
        last = s
    return True if covered else None


def stage_signature(stage):
    return (trace_target(stage), stage["channel"], stage["issuer"], stage["episode"],
            stage["phase"], stage["move"], stage["wire"], stage["ended"])


def terminal_stages(stages, wounds):
    """A local lethal transition and its signed wire identify precisely one role pair."""
    table = Path(__file__).resolve().parents[1] / "src" / "terminal_tracks.inc"
    track_pairs = {tuple(int(value, 16) for value in re.findall(r"0x([0-9a-f]+)", line))
                   for line in table.read_text(encoding="ascii").splitlines()}
    starts = defaultdict(list)
    for stage in stages:
        if stage["owner"] and stage["channel"] == 1 and not stage["ended"]:
            starts[stage["room"], stage["trace"].seat, stage["host"], stage["guest"],
                   stage["episode"], stage["phase"], stage["wire"]].append(stage)

    terminals = set()
    for key, wound in wounds.items():
        room, host, guest = key[:4], key[4], key[5]
        sources = {pid for pid, _, before, after in wound["source"]
                   if math.isfinite(before) and before > 0 and after == 0}
        matches = set()
        for episode, phase, wire, _, seat in wound["bindings"]:
            candidates = starts.get((room, seat, host, guest, episode, phase, wire), ())
            if len(candidates) != 1:
                continue
            stage, = candidates
            pair = stage["pair"]
            if (stage["trace"].identity in sources and stage["role"] == 0 and pair
                    and tuple(pair.v[:2]) in track_pairs):
                matches.add(stage_signature(stage))
        if len(matches) == 1:
            signature, = matches
            terminals.add(signature)
            terminals.add((*signature[:-2], signature[-2] + 1, True))
    return terminals


def stage_family(c, chains, swings, finishers, terminals=()):
    if terminals and stage_signature(c) in terminals:
        return "finisher or execution"
    family, phase = c["family"], c["phase"]
    episode = (trace_target(c), c["channel"], c["issuer"], c["episode"])
    if family == 3 or (family == 1 and episode in finishers):
        return "finisher or execution"
    if family in (5, 6):
        if c["ended"] or c["rescue"] or family == 6:
            return "grab release or escape"
        return "grab struggle" if phase or c["grab_held"] else "grab entry"
    if family in (1, 2) and c["channel"]:
        if family == 2 or (phase and len(chains[episode]) >= 2):
            return "knife chain"
        if c["role"] == 0 or c["pair"] or len(chains[episode]) >= 2:
            return "knife hit"
    if family == 4 and (episode in swings or c["pair"] or c["local"].get("commit", (False,))[0]):
        return "infected swing"
    return None


def verified_pose(body, expected=None):
    p = body.get("renderedXYZQuat")
    if (not body.get("generation") or not body.get("id") or
            (expected is not None and number(body["id"]) != expected) or
            not isinstance(p, (list, tuple)) or len(p) != 7 or not all(math.isfinite(x) for x in p)):
        return None
    return p if .98 < sum(x*x for x in p[3:]) < 1.02 else None


def journal_points(action, slot, c, roles):
    owner, observer = (action.get("sides", {}).get(s, {}) for s in ("owner", "observer"))
    points = [s.get(slot, {}) for s in (owner, observer)]
    if not action.get("sameSignedEndpoints", {}).get(slot):
        return {}
    if any(tuple(number(p.get(k)) for k in ("wireSerial", "phase", "move")) !=
           (c["wire"], c["phase"], c["move"]) for p in points):
        return {}
    result = {}
    for role in roles:
        if role == "player" and not c["channel"]:
            continue
        pair = []
        for side, name, point in zip((owner, observer), ("physical", "partner"), points):
            body = point.get("postPassRigs", {}).get(name if role == "player" else "infected", {})
            want = None if role == "player" else c["host" if side.get("role") == "host" else "guest"]
            pose = verified_pose(body, want)
            if point.get("verdict") == "all three rigs resolved and visible" and pose:
                pair.append(pose)
        if len(pair) == 2:
            result[role] = pair
    return result


def trace_window(rows, name):
    pairs = {r["actor"]: (r["owner_rig"], r["observer_rig"]) for r in rows
             if r["window"] == name and r.get("eligible")}
    aligned = any(r["window"] == name and "owner_lateral_m" in r for r in rows)
    return pairs, aligned


def step_record(row, key, seat, frames, metres, writer, signed=False):
    verdict = metres <= LIMITS["step_m"]
    record(row["metrics"]["step"], verdict)
    if metres > LIMITS["step_m"]:
        row["evidence"].append(dict(metric="step", target=key, seat=seat, frames=frames,
            metres=round(metres, 5), writer=writer, signed_relocation=signed))


def local_steps(samples):
    ordered = sorted(samples, key=lambda p: p["render"])
    for left, right in zip(ordered, ordered[1:]):
        if (right["render"] == left["render"] + 1 and left["entity"] == right["entity"]
                and left["generation"] == right["generation"]):
            yield left, right, math.dist(left["rig"][:3], right["rig"][:3])


def episode_key(action):
    return (target(action), int(action["channel"] == "player"),
            1 if action["ownerRole"] == "host" else 2, number(action["episode"]))


def journal_indexes(statuses):
    swings, frame_wires, raw_slots = set(), defaultdict(set), defaultdict(list)
    for seat, status in statuses.items():
        enemies = status.get("enemies", {})
        roots = enemies.get("guestVictimRoots", {})
        for name in ("ordinaryAttackHistory", "history"):
            for event in roots.get(name, []):
                key = target(event)
                kind = event.get("event", "")
                owner = {"guest-started": 2, "host-owner-started": 1, "host-started": 2,
                         "guest-copy-started": 1}.get(kind)
                if owner and key:
                    swings.add((key, 0, owner, number(event["episode"])))
        rooms = defaultdict(set)
        for a in enemies.get("wholePairedActions", {}).get("actions", []):
            key = target(a)
            if not key:
                continue
            rooms[number(a["scope"])].add(key[:4])
            issuer = 1 if (status["role"] == "host") == bool(a["owner"]) else 2
            for slot in ("first", "contact", "release"):
                point = a.get(slot) or {}
                signature = (key, int(a["channel"] == "player"), issuer, number(a["episode"]),
                             number(point.get("wireSerial")), number(point.get("phase")), number(point.get("move")))
                if signature[-3] and point.get("sample"):
                    raw_slots[signature, slot, bool(a["owner"])].append((status["role"], point["sample"]))
        for stage in enemies.get("renderedStageReceipts", []):
            room = rooms[number(stage["scope"])]
            if len(room) != 1:
                continue
            key = target(dict(stage, **dict(zip(FIELDS[:4], next(iter(room))))))
            if not key:
                continue
            for slot in ("first", "last"):
                point = stage.get(slot) or {}
                body = point.get("infected") or {}
                if body.get("generation") and body.get("renderFrame"):
                    local = (seat, number(stage["scope"]), key,
                             number(body["generation"]), number(body["renderFrame"]))
                    frame_wires[local].add((int(stage["channel"] == "player"), number(stage["wireSerial"])))
    return swings, frame_wires, raw_slots


def raw_geometry(index, signature, slot, roles):
    sides = [index.get((signature, slot, owner), []) for owner in (True, False)]
    if not all(len(records) == 1 for records in sides):
        return {}, False
    result, frames = {}, []
    for role in roles:
        poses, local_frames = [], []
        for i, records in enumerate(sides):
            seat_role, sample = records[0]
            if role == "player" and not signature[1]:
                break
            field = ("physical", "partner")[i] if role == "player" else "infected"
            body = sample.get(field) or {}
            expected = signature[0][-2 if seat_role == "host" else -1] if role == "infected" else None
            pose = verified_pose(body, expected)
            if not (pose and body.get("objectVisible") and body.get("resolvedBody") and body.get("renderFrame")):
                break
            poses.append(pose)
            local_frames.append(body["renderFrame"])
        if len(poses) == 2:
            result[role] = poses
            frames.append(local_frames)
    return result, len(frames) == 2 and frames[0] == frames[1]


def writer_index(paired):
    index = defaultdict(list)
    for w in paired.get("writerPhases", []):
        room = w.get("room") or []
        if w.get("owner") or len(room) != 4:
            continue
        key = target(dict(w, **dict(zip(FIELDS[:4], room))))
        for channel, field in enumerate(("infectedWire", "playerWire")):
            if not key or not w.get(field):
                continue
            for flag, slot in ((1, "entry"), (32, "release"), (64, "release")):
                if w.get(slot):
                    index[key, w["pc"], channel, number(w[field]), flag].append(w[slot])
    return index


def writer_point(index, c, observer, flag):
    if not observer:
        return None
    choices = index.get((trace_target(c), observer["trace"].seat, c["channel"], c["wire"], flag), [])
    if not choices:
        return None
    first = min(x["tick"] for x in choices)
    unique = [x for x in choices if x["tick"] == first]
    return unique[0] if len(unique) == 1 else None


def writer_geometry(index, c, observer, flag):
    p = writer_point(index, c, observer, flag)
    if not p:
        return {}, False
    ordinary = flag == 64
    compare = p.get("firstOrdinaryComparison" if ordinary else "comparison") or {}
    if compare.get("verdict") not in ("within tolerance", "outside tolerance"):
        return {}, False
    a, b = compare.get("ownerPostRigs", []), p.get("firstOrdinaryRigs" if ordinary else "postRigs", [])
    if len(a) != 2 or len(b) != 2 or any(not v.get("xyzQuat") or not v.get("generation") for v in (*a, *b)):
        return {}, False
    if a[0]["renderFrame"] != a[1]["renderFrame"] or b[0]["renderFrame"] != b[1]["renderFrame"]:
        return {}, False
    return {role: (x["xyzQuat"], y["xyzQuat"]) for role, x, y in zip(BODIES, a, b)}, True


def finisher_side_detail(source, poses, point, after, flag):
    # Both roles must share one render per PC. The expected poses come from the performer.
    def errors(role_pairs):
        result = {}
        for role, pair in zip(BODIES, role_pairs):
            metres, degrees, passed = mt.metric(*pair)
            result[role] = dict(metres=metres, yawDegrees=degrees, passed=passed)
        return result

    detail = dict(source=source, roles=errors(poses))
    if point and after:
        paired = [after[role] for role in BODIES]
        owner, observer = lateral_offsets(paired)
        ordinary = flag == 64
        comparison = point["firstOrdinaryComparison" if ordinary else "comparison"]
        local = point["firstOrdinaryRigs" if ordinary else "postRigs"]
        detail["postJob"] = dict(signedWire=point.get("signedWire"), playerWire=point.get("playerWire"),
                                 infectedWire=point.get("infectedWire"), ownerFrame=comparison["ownerPostRigs"][0]["renderFrame"],
                                 observerFrame=local[0]["renderFrame"], owner_m=owner, observer_m=observer,
                                 roles=errors(paired))
        if not ordinary and "terminalDrawPass" in point:
            detail["postJob"]["terminalDrawPass"] = point["terminalDrawPass"]
    return detail


def pose_run_verdict(case, role, runs):
    if not case:
        return None
    bindings = {(p["ticket"], p["stage"], p["entity"], p["generation"], p["clip"])
                for p in case["samples"] if p["role"] == role and p["ticket"] and p["clip"]}
    key = (case["scope"], case["channel"], case["wire"], case["move"], case["spawn"],
           case["occ"], case["host"], case["guest"], role)
    covered = False
    for r in runs.get(key, []):
        if (r["ticket"], r["stage"], r["actorId"], r["generation"], r["clip"]) not in bindings:
            continue
        duration = r["lastTick"] - r["firstTick"]
        if (r["firstRender"] <= 0 or r["lastRender"] <= r["firstRender"] or not r["firstPose"]
                or not r["lastPose"] or not 0 <= r["longestHeldMs"] <= duration):
            continue
        if r["longestHeldMs"] > LIMITS["held_ms"]:
            return False
        covered |= duration >= LIMITS["held_ms"]
    return True if covered else None


def score_stages(sheet, stages, joins, paired, statuses, terminals=()):
    pose_runs = defaultdict(lambda: defaultdict(list))
    for seat, status in statuses.items():
        for run in status.get("meleeTrace", {}).get("evaluatedPoseRuns", {}).get("rows", []):
            key = tuple(run[k] for k in ("scope","channel","wire","move","spawner","occurrence","hostId","guestId","role"))
            pose_runs[seat][key].append(run)
    actions = defaultdict(list)
    for action in paired.get("actions", []):
        actions[episode_key(action)].append(action)
    chains = defaultdict(set)
    swings, frame_wires, raw_slots = journal_indexes(statuses)
    writers = writer_index(paired)
    finishers = {(trace_target(c), c["channel"], c["issuer"], c["episode"]) for c in stages if c["family"] == 3}
    for c in stages:
        if c["family"] == 1 and c["channel"] and not c["ended"] and c["role"] == 0:
            chains[trace_target(c), c["channel"], c["issuer"], c["episode"]].add(c["phase"])
    wires, candidate_frames, steps = defaultdict(set), defaultdict(set), {}
    matched_episodes, ordinary_draws = set(), set()
    by_wire = defaultdict(list)
    for owner, observer, state in joins:
        c = owner or observer
        signature = (trace_target(c), c["channel"], c["issuer"], c["episode"], c["wire"], c["phase"], c["move"], c["ended"])
        by_wire[signature].append((owner, observer, state))
    for alternatives in by_wire.values():
        owner, observer, state = alternatives[0]
        c = owner or observer
        if len(alternatives) != 1:
            owner = observer = None
            state = "ambiguous local tickets"
        peers = [side for a,b,_ in alternatives for side in (a,b) if side]
        compatible = len({(side["trace"].image, side["trace"].plugin) for side in peers}) == 1
        journal_ok = compatible and len(statuses) == 2 and len({s.get("build") for s in statuses.values()}) == 1

        key = trace_target(c)
        episode = (key, c["channel"], c["issuer"], c["episode"])
        matched_episodes.add(episode)
        family = stage_family(c, chains, swings, finishers, terminals)
        if not family:
            sheet.unclassified["signed offers or stages without confirmed action roles"] += 1
            continue
        row = sheet.row(key, family)
        if not row:
            continue
        wires[key, c["channel"], c["wire"]].add(family)
        is_pair = any(x and x["pair"] and all(x["pair"].v[:2]) for x in (owner, observer))
        roles = BODIES if is_pair or family.startswith(("grab", "finisher")) else (
            ("player", "infected") if family.startswith("knife") else ("infected",))
        metrics = mt.case_results(owner, observer, {})[0] if state == "matched" else []
        action = actions[episode][0] if len(actions[episode]) == 1 and journal_ok else {}
        for flag, name in WINDOWS.items():
            trace_name = "contact" if flag == 8 else name
            values, aligned = trace_window(metrics, trace_name)
            slot = {1: "first", 8: "contact", 32: "release"}.get(flag)
            journal = journal_points(action, slot, c, roles) if slot and action else {}
            raw, coframed = {}, False
            signed_writer, writer_aligned = {}, False
            if journal_ok:
                signature = (*episode, c["wire"], c["phase"], c["move"])
                raw, coframed = raw_geometry(raw_slots, signature, slot, roles)
                if state == "matched":
                    signed_writer, writer_aligned = writer_geometry(writers, c, observer, flag)
            seen = any(p["mask"] & flag for side in (owner, observer) if side for p in side["samples"])
            expected = (flag in (32, 64)) if c["ended"] else (flag == 1 or (flag == 8 and len(roles) == 2))
            if not (expected or seen or journal or raw or signed_writer):
                continue
            for role in roles:
                sources = (("completed trace", values), ("signed endpoint", raw),
                           ("action journal", journal), ("paired writer", signed_writer))
                origin, poses = next(((label, data[role]) for label, data in sources if data.get(role)), (None, None))
                participant = sheet.geometry(row, name, role, poses)
                if family == "finisher or execution":
                    distance, yaw, passed = mt.metric(*poses) if poses else (None, None, None)
                    row.setdefault("landmarks", []).append({
                        "target": list(key), "issuer": c["issuer"], "episode": c["episode"], "channel": c["channel"],
                        "wire": c["wire"], "phase": c["phase"], "move": c["move"], "window": name, "role": participant,
                        "source": origin, "ownerPose": poses[0] if poses else None, "observerPose": poses[1] if poses else None,
                        "metres": distance, "yawDegrees": yaw, "passed": passed,
                    })
            if len(roles) == 2:
                # Journal endpoint poses may come from separate jobs on the same PC.
                source = values if aligned else raw if coframed else signed_writer if writer_aligned else {}
                poses = [source.get(role) for role in roles]
                side = lateral(poses)
                if side == "centred":
                    row["centred"] = row.get("centred", 0) + 1
                else:
                    record(row["metrics"]["side"], side)
                if side is False:
                    a, b = lateral_offsets(poses)
                    failure = dict(metric="side", window=name, target=key, episode=c["episode"],
                                   wire=c["wire"], phase=c["phase"], owner_m=a, observer_m=b)
                    if family == "finisher or execution":
                        basis = "completed trace" if aligned else "signed endpoint" if coframed else "paired writer"
                        point = writer_point(writers, c, observer, flag) if writer_aligned else None
                        failure["finisherDraw"] = finisher_side_detail(basis, poses, point, signed_writer, flag)
                    row["evidence"].append(failure)
            ordinary_pair = values.get("infected") or signed_writer.get("infected")
            if flag == 64 and ordinary_pair:
                sheet.geometry(sheet.row(key, "ordinary motion"), name, "infected", ordinary_pair)
                ordinary_draws.add(key)
        for role in roles:
            rid = BODIES.index(role)
            samples = [p for p in observer["samples"] if p["role"] == rid] if observer else []
            verdict = pose_run_verdict(observer, rid, pose_runs[observer["trace"].seat]) if observer else None
            record(row["metrics"]["pose"], frozen(samples) if verdict is None else verdict)
            found = False
            for case in (owner, observer):
                if not case:
                    continue
                trace, scope = case["trace"], case["scope"]
                local = [p for p in case["samples"] if p["role"] == rid]
                for p in local:
                    if role == "infected":
                        candidate_frames[trace.seat, scope, key, p["generation"], p["render"]].add(family)
                for a, b, metres in local_steps(local):
                    step_key = (trace.seat, key, role, b["generation"], b["render"])
                    # A render can carry more than one landmark; count the transition once.
                    steps.setdefault(step_key, (family, metres, b["writer"]))
                    found = True
            if not found:
                record(row["metrics"]["step"], None)
    for k, labels in frame_wires.items():
        for ch, wire in labels:
            candidate_frames[k].update(wires.get((k[2], ch, wire), ()))
    sheet.unclassified["status episodes without a surviving signed stage"] = len(set(actions) - matched_episodes)
    return wires, candidate_frames, steps, ordinary_draws


def inspect_writer(step):
    end = step["to"]
    gap = end.get("gapWriters") or {}
    cause = gap.get("largestMeasured") or {}
    name = step.get("writer") or end.get("lastRigWriter") or "unobserved"
    # A call in the same gap is attributable only if its measured movement explains the step.
    if cause.get("bodyBefore") and cause.get("bodyAfter"):
        vector = [b - a for a, b in zip(cause["bodyBefore"], cause["bodyAfter"])]
        start_pos, end_pos = step["from"].get("postRigXYZ"), end.get("postRigXYZ")
        if start_pos and end_pos and math.dist(vector, [b - a for a, b in zip(start_pos, end_pos)]) <= .05:
            name = cause.get("writer") or name
            if cause.get("callerReturnRva"):
                name += f" {number(cause['callerReturnRva']):#x}"
    return name


def signed_birth_steps(enemies):
    births = enemies.get("waveSpawnOrder", {})
    members = enemies.get("assaultWaveMembers", {})
    room = tuple(number(births.get(k)) for k in FIELDS[:4])
    if not all(room) or room != tuple(number(members.get(k)) for k in FIELDS[:4]):
        return {}
    generations = defaultdict(set)
    for member in members.get("members", []):
        generations[number(member["spawner"]), number(member["occurrence"]), number(member["hostId"])].add(
            number(member.get("generation")))
    result = {}
    for birth in births.get("records", []):
        key = target(dict(birth, **dict(zip(FIELDS[:4], room))))
        tick, xyz = birth.get("signedBirthVerifiedTick"), birth.get("signedBirthObserved")
        if not key or not tick or not xyz or not birth.get("signedBirthCorrected"):
            continue
        values = generations[key[4:7]]
        if len(values) == 1 and 0 not in values:
            result[key, next(iter(values)), tick] = xyz
    return result


def score_motion(sheet, statuses, candidates, steps, ordinary_draws):
    ordinary = set()
    for seat, status in statuses.items():
        enemies = status.get("enemies", {})
        relocations = signed_birth_steps(enemies)
        for a in enemies.get("nativeEnemyCommands", {}).get("ordinaryAnimationSamples", []):
            if target(a):
                ordinary.add(target(a))
        transitions = enemies.get("infectedPlaybackTrace", {}).get("transitions", {})
        for occurrence in transitions.get("leaseOccurrences", []):
            key = target(occurrence)
            if not key:
                continue
            if occurrence.get("admissions", {}).get("ordinary lease verified", 0):
                ordinary.add(key)
            step = occurrence.get("largestRigStep") or {}
            a, b = (step.get(k) or {} for k in ("from", "to"))
            if not a.get("frame") or b.get("frame") != a["frame"] + 1 or not step.get("generation"):
                continue
            step_key = (seat, key, "infected", step["generation"], b["frame"])
            family = None
            local = (seat, number(occurrence["scope"]), key, step["generation"])
            known = candidates[(*local, b["frame"])] | candidates[(*local, a["frame"])]
            if len(known) == 1:
                family = next(iter(known))
            elif "local roster death" in (a.get("producer"), b.get("producer")):
                family = "death"
            elif a.get("owner") == b.get("owner") == "host ordinary":
                family = "ordinary motion"
            old = steps.get(step_key)
            if old:
                family = old[0]
            writer = inspect_writer(step)
            destination = relocations.get((key, step["generation"], step.get("toTick")))
            signed = bool(destination and b.get("postRigXYZ") and math.dist(destination, b["postRigXYZ"]) <= .05)
            if signed:
                writer = "signed birth correction / " + writer
            metres = step["metres"]
            if signed and not family:
                family = "ordinary motion"
            if family:
                steps[step_key] = (family, metres, writer, signed)
            elif metres > LIMITS["step_m"]:
                sheet.unassigned_steps.append(dict(seat=seat, target=key, frames=[a["frame"], b["frame"]],
                    metres=metres, writer=writer, signed_relocation=signed))
    for key in ordinary:
        row = sheet.row(key, "ordinary motion")
        if row:
            if key not in ordinary_draws:
                sheet.geometry(row, "first ordinary draw", "infected", None)
            record(row["metrics"]["pose"], None)
            if not any(k[1] == key and v[0] == "ordinary motion" for k, v in steps.items()):
                record(row["metrics"]["step"], None)
    for (seat, key, role, generation, frame), (family, metres, writer, *signed) in steps.items():
        row = sheet.row(key, family)
        if row:
            step_record(row, key, seat, [frame - 1, frame], metres, writer, bool(signed and signed[0]))

def wound_key(row, serial="serial", origin="guest"):
    key = target(row)
    return (key, origin, number(row.get(serial))) if key and number(row.get(serial)) else None


def hp_drop(row, prefix):
    before, after = row.get(prefix + "BeforeHp"), row.get(prefix + "AfterHp")
    return (before, after) if before is not None and after is not None and before > after else None


def health_evidence(statuses, wounds, paired, wires):
    """One expected debit per (room, victim occurrence, issuing seat, wound serial)."""
    hits, lethal, families = {}, set(), {}
    host_reports = defaultdict(list)
    written = defaultdict(list)
    for seat, status in statuses.items():
        host = status.get("role") == "host"
        journals = status.get("guestEnemyHits", {})
        for source in ("bulletHistory", "measuredHitHistory", "hostWoundHistory", "guestNativeHitHistory"):
            origin = "host" if source == "hostWoundHistory" else "guest"
            for event in journals.get(source, []):
                key = wound_key(event, "hitSerial" if source == "guestNativeHitHistory" else "serial", origin)
                if not key:
                    continue
                initial = hp_drop(event, origin)
                native = source == "guestNativeHitHistory" and event.get("beforeHp") is not None and event.get("afterHp") is not None and event["beforeHp"] > event["afterHp"]
                if not initial and not native and event.get("result") != "applied":
                    continue
                hits.setdefault(key, set()).add(source)
                if host and event.get("result") == "applied":
                    actual = hp_drop(event, "host")
                    dispatch = event.get("dispatch") or {}
                    if dispatch.get("debitReturned") and dispatch.get("beforeHp") is not None and dispatch.get("afterHp") is not None and dispatch["beforeHp"] > dispatch["afterHp"]:
                        actual = (dispatch["beforeHp"], dispatch["afterHp"])
                    if actual:
                        host_reports[key].append((event.get("tick"), actual))
                        if actual[1] <= 0:
                            lethal.add(key[0])
        for event in status.get("enemies", {}).get("wholePairedActions", {}).get("damage", []):
            key = wound_key(event, "hitSerial")
            if key:
                hits.setdefault(key, set()).add("signed damage")
                if host and "writes" in event:
                    written[key].append(number(event["writes"]))
                elif not host and event.get("wireSerial"):
                    names = wires.get((key[0], 1, number(event["wireSerial"])), set())
                    if len(names) == 1:
                        families[key] = next(iter(names))
    for action in paired.get("actions", []):
        for damage in action.get("damage", []):
            key = wound_key(dict(action, **damage), "hitSerial", action["ownerRole"])
            if key:
                hits.setdefault(key, set()).add("paired damage")
                if damage.get("hostWrites") is not None:
                    written[key].append(number(damage["hostWrites"]))
    trace_index = defaultdict(set)
    for key, origin, serial in hits:
        if origin == "guest":
            trace_index[(*key[:4], *key[-2:], serial)].add((key, origin, serial))
    trace_counts = {}
    for short, receipt in wounds.items():
        candidates = trace_index[short]
        if len(candidates) != 1:
            continue
        key = next(iter(candidates))
        valid = [(pid, q, before, after) for pid, q, before, after in receipt["host"]
                 if all(math.isfinite(hp) and hp >= 0 for hp in (before, after))]
        debits = {(pid, q) for pid, q, before, after in valid if before > after}
        if valid:
            trace_counts[key] = len(debits)
        names = {family for ep, phase, wire, flags, seat in receipt["bindings"] if ep and wire
                 for family in wires.get((key[0], 1, wire), set())}
        if len(names) == 1:
            families.setdefault(key, next(iter(names)))
        if any(before > 0 == after for _, _, before, after in valid):
            lethal.add(key[0])
    results = {}
    for key in hits:
        counts = written[key]
        n = trace_counts.get(key)
        # Multiple sources describe the same write. A cumulative host counter is decisive,
        # except when retained distinct host writes themselves demonstrate a double debit.
        counts = counts + ([n] if n is not None else [])
        if counts:
            results[key] = max(counts)
        elif host_reports[key]:
            results[key] = len(set(host_reports[key]))
        else:
            results[key] = None
    return results, lethal, families


def reaction_verdict(owner, observer):
    local = (owner or {}).get("local", {})
    if not local.get("firstEvaluatedFrame") or not local.get("firstEvaluatedTick") or not local.get("candidateSymbol"):
        return None, None
    if not observer or not observer.get("localWoundBound"):
        return None, None
    witness = observer.get("witness", {})
    if (witness.get("candidateSymbol"), witness.get("generation"), witness.get("onsetTick")) != (
            local["candidateSymbol"], local.get("generation"), local.get("onsetTick")):
        return None, None
    if "observerDraw" in observer:
        draw = observer["observerDraw"]
        first = draw.get("firstContribution", {})
        if first.get("contributes") is True and first.get("frame") and first.get("tick"):
            return True, first["tick"]
        eligible = draw.get("firstEligible", {})
        start, end = observer.get("layerBeganFrame", 0), observer.get("layerExitFrame", 0)
        if (eligible.get("contributes") is False and eligible.get("frame") and
                start and end and start <= eligible["frame"] <= start + 1 and draw.get("lastFrame", 0) >= end - 1 and
                draw.get("incomplete") is False and observer.get("presentationState") in (3, 4, 5)):
            return False, None
        return None, None
    if observer.get("sameEvaluatedNativeTrack"):
        t = observer.get("local", {})
        if t.get("candidateSymbol") == local["candidateSymbol"] and t.get("firstEvaluatedFrame") and t.get("firstEvaluatedTick"):
            return True, t["firstEvaluatedTick"]
    if observer.get("observerFirstFrame") and observer.get("observerFirstTick"):
        return True, observer["observerFirstTick"]
    if observer.get("presentationState") in (3, 4, 5):
        return False, None
    return None, None


def delay_verdict(interval):
    if interval is None:
        return None
    delta, uncertainty = interval
    if abs(delta) + uncertainty <= LIMITS["reaction_ms"]:
        return True
    if abs(delta) - uncertainty > LIMITS["reaction_ms"]:
        return False
    return None


def observed_reaction(owner, observer):
    if not owner or not observer or owner["state"] != "evaluated" or not owner["clip"] or not owner["firstFrame"]:
        return None
    if not owner["generation"] or not observer["generation"]:
        return None
    if observer["state"] == "evaluated" and observer["firstFrame"] and observer["clip"]:
        return owner["clip"] == observer["clip"]
    if observer["state"] == "never evaluated" and observer["clip"] == owner["clip"]:
        return False
    return None


def evaluated_delay(clocks, room, owner, observer):
    readings = {}
    for seat, row in (owner, observer):
        q = row.get("firstQpc")
        matches = [t for t in clocks.traces.values() if t.seat == seat and room in t.rooms.values()
                   and q and t.clock_anchors and t.clock_anchors[0][0] <= q <= t.clock_anchors[-1][0]]
        if len(matches) != 1:
            return None
        readings[seat] = (matches[0], q)
    if set(readings) != set(SEATS):
        return None
    value = clocks.compare(room, readings["PC1"], readings["LAN"])
    return (value[0] if owner[0] == "PC1" else -value[0], value[1]) if value else None


def score_reactions(sheet, statuses, clocks, hits):
    rows = defaultdict(lambda: defaultdict(list))
    for seat, status in statuses.items():
        for item in status.get("meleeTrace", {}).get("clickerWoundReactions", []):
            origin = "host" if item.get("hostOrigin", False) else "guest"
            key = wound_key(item, origin=origin)
            if key:
                rows[key][origin == status["role"]].append((seat, item))
    observed = defaultdict(lambda: defaultdict(list))
    for seat, status in statuses.items():
        for item in status.get("meleeTrace", {}).get("woundObservations", {}).get("rows", []):
            origin = "host" if item.get("hostOrigin") else "guest"
            key = wound_key(item, origin=origin)
            if key:
                observed[key][origin == status["role"]].append((seat, item))
    for key in sorted(set(rows) | set(hits) | set(observed)):
        victim, origin, serial = key
        row = sheet.row(victim, "hit reaction or stun")
        if not row:
            continue
        ledger = rows.get(key, {})
        owner = ledger.get(True, [])
        observer = ledger.get(False, [])
        present, interval = None, None
        if len(owner) == len(observer) == 1:
            a, b = owner[0], observer[0]
            present, tick = reaction_verdict(a[1], b[1])
            if present:
                interval = clocks.onset(victim[:4], a[0], a[1]["local"]["firstEvaluatedTick"], b[0], tick)
        direct = observed.get(key, {})
        measured_draw = any("observerDraw" in item for _, item in observer)
        if not measured_draw and len(direct.get(True, [])) == len(direct.get(False, [])) == 1:
            a, b = direct[True][0], direct[False][0]
            verdict = observed_reaction(a[1], b[1])
            # A clicker may visibly play the witnessed layer after a different local selection.
            if verdict is True or (present is None and verdict is not None):
                present = verdict
                interval = evaluated_delay(clocks, victim[:4], a, b) if verdict else None
        record(row["metrics"]["presence"], present)
        record(row["metrics"]["delay"], delay_verdict(interval))
        if ledger or direct:
            row["evidence"].append(dict(metric="reaction", target=victim, origin=origin, serial=serial,
                                        present=present, delay_and_uncertainty_ms=interval))


def death_hold(events, complete):
    ordered = sorted(events, key=lambda x: x["tick"])
    held = [x["tick"] for x in ordered if x["event"].startswith("infected_death_held_")
            or x["event"] == "kill_held_local_pair"]
    if not held:
        return (True, 0) if complete and any(x["event"] == "dead" for x in ordered) else (None, None)
    start = held[0]
    dead = next((x["tick"] for x in ordered if x["event"] == "dead" and x["tick"] >= start), None)
    if dead is None:
        # Release, order and roster credit do not establish a native death.
        return None, None
    duration = dead - start
    return (False if duration > LIMITS["death_hold_ms"] else True if complete else None), duration


def score_death_draws(sheet, statuses, victims):
    """Join each local renderer to its own registered death and actor generation."""
    sides = {}
    for status in statuses.values():
        role = status.get("role")
        if role not in ("host", "guest"):
            continue
        deaths, draws = defaultdict(set), defaultdict(list)
        for event in status.get("enemies", {}).get("roster", {}).get("deathHistory", []):
            if event.get("event") == "dead":
                deaths[target(event)].add((number(event.get("victimGeneration")), number(event["tick"])))
        for draw in status.get("enemyDeathDraws", {}).get("rows", []):
            draws[target(draw)].append(draw)
        sides[role] = deaths, draws
    for key in sorted(victims):
        row = sheet.row(key, "death")
        if not row:
            continue
        clips, poses = {}, {}
        for role, (deaths, draws) in sides.items():
            if len(deaths[key]) != 1 or len(draws[key]) != 1:
                continue
            generation, died = next(iter(deaths[key]))
            draw = draws[key][0]
            first, last = number(draw.get("firstTick")), number(draw.get("lastTick"))
            pose = verified_pose(draw, key[-2 if role == "host" else -1])
            preceding = number(draw.get("precedingLiveTick"))
            generation_ok = (number(draw.get("generation")) == generation if generation else
                             bool(draw.get("generation") and preceding and preceding <= died <= first <= preceding + 150))
            if (not pose or not generation_ok or not died
                    or not died <= first <= last or last - first > 4000):
                continue
            # Compare only early visible, completed single-clip programs. A missing or
            # blended command graph and a definition/desired clip cannot establish a match.
            if (draw.get("clipFrame") and draw.get("clip") and
                    first <= number(draw.get("clipTick")) <= min(last, died + 150)):
                clips[role] = number(draw["clip"])
            still = number(draw.get("stillSince"))
            if (number(draw.get("draws")) >= 3 and first <= still and last - still >= 350
                    and last - died >= 1000):
                poses[role] = pose
        match = clips["host"] == clips["guest"] if len(clips) == 2 else None
        record(row["metrics"]["pose"], match)
        row["evidence"].append(dict(metric="early drawn death clip", target=key, clips=clips, passed=match))
        pair = [poses["host"], poses["guest"]] if len(poses) == 2 else None
        sheet.geometry(row, "observed rest", "infected", pair)
        result = mt.metric(*pair) if pair else (None, None, None)
        row["evidence"].append(dict(metric="observed death rest", target=key, position_m=result[0],
                                    yaw_deg=result[1], passed=result[2]))


def score_outcomes(sheet, statuses, hits, lethal, families):
    for (victim, origin, serial), debits in hits.items():
        verdict = debits == 1 if debits is not None else None
        key = (victim, origin, serial)
        row = sheet.row(victim, families.get(key, "hit reaction or stun"))
        if row:
            record(row["metrics"]["debit"], verdict)
            row["evidence"].append(dict(metric="debit", target=victim, origin=origin, serial=serial, host_debits=debits, passed=verdict))
    terminal, causes, guest_events = set(), defaultdict(set), defaultdict(list)
    complete = False
    for status in statuses.values():
        host = status.get("role") == "host"
        roster = status.get("enemies", {}).get("roster", {})
        history = roster.get("deathHistory", [])
        if not host:
            complete = roster.get("deathHistoryTotal") == len(history) and not roster.get("eventsLost", 0)
        for event in history:
            key = target(event)
            if not key:
                continue
            if host and event["event"] == "dead":
                terminal.add(key)
            if not host:
                guest_events[key].append(event)
        if not host:
            continue
        for event in roster.get("guestDeathNotices", []):
            key = target(event)
            if not key or not event.get("advancedRoster"):
                continue
            for end in ("first", "last"):
                r = event.get(end) or {}
                if (r.get("authority") and r.get("bound") and r.get("playerLethalSerial")
                        and r.get("playerLethalKind") in ("wound", "bullet", "melee", "paired measured bullet")):
                    causes[key].add(True)
        for event in status.get("meleeTrace", {}).get("clickerNativeDeaths", []):
            key = target(dict(event, hostId=event.get("victim"), guestId=event.get("peerVictim")))
            if not key or event.get("authority") != "host npc-died" or not event.get("bodyGeneration"):
                continue
            terminal.add(key)
            if event.get("nativeKillerSeat") in (0, 1) and event.get("nativeKiller"):
                causes[key].add(True)
            elif event.get("nativeKiller") and "nativeKillerSeat" in event:
                # A host killer that is itself a registered NPC establishes a non-player cause.
                if any(p[:4] == key[:4] and p[-1] == number(event["nativeKiller"])
                       for p in sheet.births.ids):
                    causes[key].add(False)
    score_death_draws(sheet, statuses, terminal)
    for key in terminal | set(guest_events):
        row = sheet.row(key, "death")
        if not row:
            continue
        if key in terminal:
            facts = causes[key] | ({True} if key in lethal else set())
            verdict = next(iter(facts)) if len(facts) == 1 else None
            record(row["metrics"]["cause"], verdict)
            row["evidence"].append(dict(metric="death cause", target=key, passed=verdict))
        events = guest_events[key]
        if key in terminal or any(e["event"] == "dead" or e["event"].startswith("infected_death_held_") for e in events):
            verdict, duration = death_hold(events, complete)
            record(row["metrics"]["hold"], verdict)
            row["evidence"].append(dict(metric="guest death hold", target=key, ms=duration, passed=verdict))


def encounter_summary(statuses):
    result = {}
    for seat, status in statuses.items():
        result[seat] = []
        for a in status.get("encounterOutcome", {}).get("encounters", []):
            events = {k for k, v in a.get("events", {}).items() if v.get("count") or v.get("first")}
            success = events & {"encounter complete", "credited encounter", "assault success", "complete banner"}
            failed = events & {"run failed", "run abandoned", "failed banner", "encounter failed"}
            result[seat].append(dict(sequence=a.get("sequence"), attempt=a.get("attempt"),
                outcome="conflicting" if success and failed else "completed" if success else "failed" if failed
                else "unobserved", evidence=sorted(success | failed)))
    return result


def disconnects(clocks):
    groups = defaultdict(list)
    for r in clocks.timeline:
        room = tuple(r["room"])
        if room and all(room):
            groups[room].append(r)
    incidents = []
    for room, timeline in groups.items():
        # A reset during bootstrap has no live room. One timeout, request and applied
        # reset in a single pair interval describe one disconnect.
        intervals = defaultdict(list)
        for r in timeline:
            if ((r["event"] == "timeout" and r["flags"]) or r["event"] in ("reset applied", "reset request")
                    or r["detail"] == "Leave"):
                intervals[r["peer"], r["pid"], r["birth"], r["interval"]].append(r)
        matched = {}
        for (seat, pid, birth, interval), rows in intervals.items():
            cut = min(r["qpc"] for r in rows)
            peer = "LAN" if seat == "PC1" else "PC1"
            local = [x for x in timeline if x["peer"] == seat and (x["pid"], x["birth"], x["interval"])
                     == (pid, birth, interval) and x["qpc"] <= cut]
            rx = [x for x in local if x["event"] == "accepted" and x["detail"] == "state"]
            first = None
            last = {}
            group = (seat, pid, birth, interval)
            if rx:
                a = max(rx, key=lambda x: x["qpc"])
                last[seat] = a["a"]
                # The received sequence identifies the peer process/interval without a time guess.
                sends = [x for x in timeline if x["peer"] == peer and x["event"] == "send"
                         and x["detail"] == "state" and x["a"] == a["a"] and x["c"] == a["c"]]
                if len(sends) == 1:
                    sent = sends[0]
                    group = tuple(sorted(((seat,pid,birth,interval), (peer,sent["pid"],sent["birth"],sent["interval"]))))
                    other = [x for x in timeline if x["peer"] == peer and x["event"] == "accepted" and
                             x["detail"] == "state" and all(x[k] == sent[k] for k in ("pid", "birth", "interval"))]
                    if other:
                        b = max(other, key=lambda x: x["qpc"])
                        last[peer] = b["a"]
                        readings = {x["peer"]: (clocks.traces[x["peer"], x["pid"], x["birth"]], x["qpc"]) for x in (a, b)}
                        order = clocks.compare(room, readings["PC1"], readings["LAN"])
                        if order and abs(order[0]) > order[1]:
                            first = "PC1" if order[0] > 0 else "LAN"
                        elif b["qpc"] < sent["qpc"]:
                            first = peer
                        else:
                            back = [x for x in local if x["event"] == "send" and x["detail"] == "state"
                                    and x["a"] == b["a"] and x["c"] == b["c"]]
                            if len(back) == 1 and a["qpc"] < back[0]["qpc"]:
                                first = seat
            incident = matched.setdefault(group, dict(room=room, detectors=[], events=set(), last_received_state={},
                                                       orders=set()))
            incident["detectors"].append(dict(seat=seat, pid=pid, birth=birth, interval=interval))
            incident["events"].update(r["event"] if r["detail"] != "Leave" else "Leave" for r in rows)
            incident["last_received_state"].update(last)
            if first:
                incident["orders"].add(first)
        for incident in matched.values():
            orders = incident.pop("orders")
            incident["first_stopped_receiving"] = next(iter(orders)) if len(orders) == 1 else "undetermined"
            incident["detecting_seat"] = " and ".join(d["seat"] for d in incident["detectors"])
            incident["events"] = sorted(incident["events"])
            incidents.append(incident)
    return incidents

def motion_counts(statuses):
    guest = next((s for s in statuses.values() if s.get("role") == "guest"), {})
    e = guest.get("enemies", {})
    totals = {out: e.get(source) for out, source in (("relocations", "hostRelocations"),
        ("glides", "ordinaryJumpGlides"), ("signedBirths", "signedBirthCorrections"),
        ("maxGapMm", "maxRemainingRootGapMm"))}
    detail = e.get("motionCorrections", {})
    elapsed = detail.get("guestActiveMs")
    counts = detail.get("byArchetype", {})
    kinds = MOTION_KINDS
    births = Births(statuses)
    signed = Counter()
    roster = e.get("waveSpawnOrder", {})
    room = {k: roster.get(k) for k in FIELDS[:4]}
    seen = set()
    for b in roster.get("records", []):
        key = target(dict(b, **room))
        if key and b.get("signedBirthCorrected") and key not in seen:
            kind = births.get(key)
            if kind == "other":
                token = b.get("archetype")
                bloater = token == "infected-bloater" or (not isinstance(token, str) or not token.startswith("infected-")) and number(token) == digest.sid("infected-bloater")
                kind = "bloater" if bloater else "untyped"
            signed[kind or "untyped"] += 1
            seen.add(key)
    result = {}
    for kind in kinds:
        row = {}
        for col in ("relocations", "glides", "signedBirths"):
            valid = set(counts) == set(kinds) and all(isinstance(counts[k].get(col), int)
                        and counts[k][col] >= 0 for k in kinds)
            if valid and sum(counts[k][col] for k in kinds) == totals[col]:
                row[col] = counts[kind][col]
            elif col == "signedBirths" and sum(signed.values()) == totals[col]:
                row[col] = signed[kind]
            else:
                row[col] = 0 if totals[col] == 0 else None
        row["relocationsPerMinute"] = ((row["relocations"] + row["signedBirths"]) * 60000 / elapsed
            if elapsed and row["relocations"] is not None and row["signedBirths"] is not None else None)
        row["glidesPerMinute"] = row["glides"] * 60000 / elapsed if elapsed and row["glides"] is not None else None
        result[kind] = row
    return dict(totals=totals, byArchetype=result, guestActiveMs=elapsed)


def score(folder, selected_only=False, humans_only=False):
    statuses, traces, paired, issues, seats = load_archive(folder, selected_only)
    births = Births(statuses)
    capture = death_outcomes.read_motion(folder, seats, statuses)
    for key, kinds in capture.kinds.items():
        if kinds - {"untyped"} == {"human"}:
            births.ids[key[:-1]].add((key[-1], "human"))
            births.human_evidence[key] = "proven: native class on completed pose job"
    if humans_only:
        for s in statuses.values():
            for r in s.get("enemies", {}).get("waveSpawnOrder", {}).get("history", []):
                key = target(r)
                if key and births.get(key) is None and not archetype(r.get("archetype")):
                    births.ids[key[:-1]].add((key[-1], "human"))
                    births.human_evidence[key] = "inferred: signed birth in a user-declared humans-only session"
    sheet = Sheet(births)
    clocks = Clocks(traces)
    stages = [c for t in traces for c in mt.read_cases(t)]
    joins = mt.join(stages)
    wounds = mt.wound_records(traces)
    terminals = terminal_stages(stages, wounds)
    wires, candidates, steps, ordinary_draws = score_stages(sheet, stages, joins, paired, statuses, terminals)
    score_motion(sheet, statuses, candidates, steps, ordinary_draws)
    hits, lethal, families = health_evidence(statuses, wounds, paired, wires)
    score_reactions(sheet, statuses, clocks, hits)
    score_outcomes(sheet, statuses, hits, lethal, families)
    integrity = [dict(seat=t.seat, pid=t.pid, birth=t.birth, schema=t.version, trace_sha256=t.digest,
        plugin_sha256=t.plugin, finalized=bool(t.clean), capped_frames=t.limited,
        ring_drops=sum(r[3] for r in t.rings), producer_excess=t.excess, lost_mailbox=t.mail_lost,
        undrained=t.queued-t.drained, unadmitted_cases=t.uncounted, censored_cases=len(t.censored),
        loss=[x for x in t.loss if not x.startswith("case (")],
        disabled_taps=[name for i, name in enumerate(mt.TAPS) if not t.enabled & (1 << i)]) for t in traces]
    human = human_replication.score(capture, statuses, births, target, sid, quantile)
    return dict(scorecard_version=VERSION, session=folder.name,
        build=next((v.get("build") for v in statuses.values()), None), limits=LIMITS,
        supported="r225 schema 1 and later schema 2 archives",
        owner_side_margin_m=SIDE_MARGIN,
        summary=dict(motion=motion_counts(statuses), enemyMotion=enemy_motion.score_session(folder,seats,statuses,archetype,selected_only),
            **({"humanReplication":human} if human else {}),
            seats=seats, roles={s: v.get("role") for s, v in statuses.items()},
            peerDeaths=death_outcomes.score(folder, seats, statuses, clocks, target, verified_pose, LIMITS["death_hold_ms"], capture),
            encounters=encounter_summary(statuses), disconnects=disconnects(clocks), trace=integrity,
            clock_fits=[dict(boots=k[0], pc1=k[1], lan=k[2], **f) for k, f in clocks.fits.items()],
            excluded_clock_brackets=clocks.ambiguous, signed_stage_joins=dict(Counter(s for _, _, s in joins)),
            terminal_stages=[list(row) for row in sorted(terminals) if not row[-1]],
            paired_status_episodes=len(paired.get("actions", [])), status_overflow=paired.get("overflow", {}),
            unclassified=dict(sheet.unclassified), untyped_targets=sorted(sheet.untyped),
            **({"human_targets":sorted(births.human_evidence)} if human else {"excluded_human_targets":[]}),
            unassigned_steps=sheet.unassigned_steps, issues=issues), rows=sheet.finish())


def apply_baseline(card, baseline):
    if baseline.get("scorecard_version") not in (1, VERSION) or baseline.get("limits") != card["limits"]:
        raise ValueError("baseline has a different scorecard version or thresholds")
    old = {(r["archetype"], r["family"]): r for r in baseline["rows"]}
    comparable = {(r["archetype"], r["family"]) for r in card["rows"] if r["archetype"] != "human"}
    if len(baseline["rows"]) != len(old) or {k for k in old if k[0] != "human"} != comparable:
        raise ValueError("baseline has missing, duplicate or unknown rows")
    card["baseline"] = dict(session=baseline["session"], build=baseline["build"], legacySide=baseline.get("scorecard_version") == 1)
    current = card.get("summary", {}).get("motion", {})
    previous = baseline.get("summary", {}).get("motion", {})
    if current and previous:
        comp = card["baseline"]["motion"] = {}
        for name, prior in previous["totals"].items():
            now = current["totals"].get(name)
            if prior is not None and now is not None:
                comp[name] = dict(before=prior, after=now, delta=now-prior)
    for row in card["rows"]:
        before = old.get((row["archetype"], row["family"]))
        if before is None:
            continue
        changes, worse = {}, []
        def compare(name, a, b):
            if a == b:
                return
            delta = {k: b[k] - a[k] for k in ("passed", "eligible", "missing")}
            if a["eligible"] and b["eligible"]:
                drop = b["passed"] / b["eligible"] - a["passed"] / a["eligible"]
                delta["pass_pp"] = round(100 * drop, 4)
                if drop < -1e-12:
                    worse.append(name + " pass rate")
            total_a, total_b = a["eligible"] + a["missing"], b["eligible"] + b["missing"]
            if total_a and total_b:
                coverage = b["eligible"] / total_b - a["eligible"] / total_a
                delta["coverage_pp"] = round(100 * coverage, 4)
                if coverage < -1e-12:
                    worse.append(name + " coverage")
            elif a["eligible"] and not total_b:
                worse.append(name + " coverage lost")
            changes[name] = delta
        def distribution(name, a, b):
            for unit, values in a.items():
                for q, prev in values.items():
                    now = b[unit][q]
                    if prev is not None and now is not None and abs(now - prev) > 1e-9:
                        label = " ".join((name, unit, q)).strip()
                        changes[label] = now - prev
                        if now > prev:
                            worse.append(label)
        for name in METRICS:
            if name == "side" and baseline.get("scorecard_version") == 1:
                continue
            compare(name, before["metrics"][name], row["metrics"][name])
        distribution("", before["errors"], row["errors"])
        for name in WINDOWS.values():
            for role in BODIES:
                a = before["windows"].get(name, {}).get(role, {})
                b = row["windows"].get(name, {}).get(role, {})
                compare(f"{name} {role}", {k: a.get(k, 0) for k in counter()}, {k: b.get(k, 0) for k in counter()})
                distribution(f"{name} {role}", a.get("errors", errors([])), b.get("errors", errors([])))
        row["delta"] = dict(regression=bool(worse), reasons=worse, changes=changes)


def cell(m):
    return f"{m['passed']}/{m['eligible']} ({m['missing']})"


def fmt(value, precision=2):
    return "—" if value is None else f"{value:.{precision}f}"


def table(card):
    cols = ["Archetype", "Action", "Root + yaw", "m p50/p90", "° p50/p90", "Side", "Pose", "Step",
            "Reaction", "≤125 ms", "Cause", "Debit", "≤1 s hold", "Relocations / glides per guest minute"]
    if "baseline" in card:
        cols.append("Delta")
    out = ["| " + " | ".join(cols) + " |", "|" + "|".join(["---"] * len(cols)) + "|"]
    for row in card["rows"]:
        m, err = row["metrics"], row["errors"]
        quantiles = ["/".join(fmt(err[u][p], 3 if u == "position_m" else 1) for p in ("p50", "p90"))
                     for u in ("position_m", "yaw_deg")]
        values = [row["archetype"], row["family"], cell(m["geometry"]), *quantiles,
                  *(cell(m[k]) for k in METRICS[1:])]
        motion = card["summary"]["motion"]["byArchetype"].get(row["archetype"])
        values.append(" / ".join(fmt(motion[k]) for k in ("relocationsPerMinute", "glidesPerMinute"))
                      if row["family"] == "ordinary motion" and motion else "—")
        if row.get("centred"):
            values[5] += f" · {row['centred']} centred"
        if "delta" in row:
            d = row["delta"]
            rates = [f"{k} {v['passed']:+d}/{v['eligible']:+d} ({v['missing']:+d})"
                     for k, v in d["changes"].items() if k in METRICS]
            shifts = [f"{k} {v:+.3g}" for k, v in d["changes"].items() if isinstance(v, float)
                      and k.split()[0] in ("position_m", "yaw_deg")]
            detail = ", ".join(rates + shifts) or ", ".join(d["reasons"][:2]) or "unchanged"
            values.append(("**REGRESSION** " if d["regression"] else "") + detail)
        out.append("| " + " | ".join(values) + " |")
    return "\n".join(out)


def markdown(card):
    s = card["summary"]
    out = [f"# Replication scorecard · {card['build']} · {card['session']}", "",
        "Cells show passed/eligible (missing evidence). Empty populations show 0/0 (0).",
        "Root and yaw must both pass on each participating body. Percentiles use measured body windows only.", ""]
    if card.get("baseline"):
        out.extend([f"Compared with {card['baseline']['build']} · {card['baseline']['session']}.", ""])
    out.extend([table(card), "", "## Motion corrections", ""])
    motion = s["motion"]
    totals = motion["totals"]
    out.append(f"Guest recorded {totals['relocations']} host relocations, {totals['glides']} glide starts and "
               f"{totals['signedBirths']} separate signed birth corrections. Peak remaining gap {totals['maxGapMm']} mm.")
    out.append("Rates use active guest encounter time and include signed birth corrections. A dash indicates a missing measurement.")
    out.extend(["", "| Archetype | Host relocations | Glide starts | Signed birth corrections | Relocations / min | Glides / min |", "|---|---:|---:|---:|---:|---:|"])
    for kind, counts in motion["byArchetype"].items():
        out.append("| " + " | ".join([kind] + [fmt(counts[k], 0) for k in ("relocations","glides","signedBirths")]
                                   + [fmt(counts[k]) for k in ("relocationsPerMinute", "glidesPerMinute")]) + " |")
    for name, delta in card.get("baseline", {}).get("motion", {}).items():
        out.append(f"- {name} changed from {delta['before']} to {delta['after']} ({delta['delta']:+d}).")
    if "enemyMotion" in s:
        out.extend(enemy_motion.markdown(s["enemyMotion"]))
    out.extend(["", "## Paired side", "", "Owner offsets under 0.15 m are centred and excluded from the side denominator.", ""])
    failures = [(r, e) for r in card["rows"] for e in r["evidence"] if e["metric"] == "side"]
    for r, e in failures:
        out.append(f"- {r['archetype']} · {r['family']} · {e['window']} · actor {e['target'][-2]} · "
                   f"episode {e['episode']} phase {e['phase']} wire {e['wire']} · owner {e['owner_m']:+.5f} m, observer {e['observer_m']:+.5f} m.")
        detail = e.get("finisherDraw")
        if detail:
            roles = detail["roles"]
            out[-1] += (f" {detail['source'].capitalize()}. Player yaw error {roles['player']['yawDegrees']:.1f} degrees, "
                        f"infected yaw error {roles['infected']['yawDegrees']:.1f} degrees.")
            if draw := detail.get("postJob"):
                out[-1] += (f" Paired draw on signed wire {draw['signedWire']}, player wire {draw['playerWire']} "
                            f"(owner {draw['owner_m']:+.3f} m, observer {draw['observer_m']:+.3f} m).")
                if passes := draw.get("terminalDrawPass"):
                    for role, result in zip(BODIES, passes):
                        if result:
                            out[-1] += f" {role.capitalize()} post-job result was {result['result']} (wire {result['wire']})."
    if not failures:
        out.append("No eligible window failed the side check.")
    if card.get("baseline", {}).get("legacySide"):
        out.append("The original baseline used the earlier side threshold. Other metrics retain their baseline comparisons.")
    out.extend(["", "## Session", ""])
    for seat, source in s["seats"].items():
        encounters = ", ".join(f"{x['sequence']} ({x['outcome']})" for x in s["encounters"].get(seat, []))
        out.append(f"- {source} ({s['roles'].get(seat, 'unobserved')}) · encounters {encounters or 'unobserved'}.")
    for d in s["disconnects"]:
        out.append(f"- {d['detecting_seat']} recorded {', '.join(d['events'])}. First to stop receiving "
                   f"{d['first_stopped_receiving']}. Last accepted sequences {d['last_received_state']}.")
    if not s["disconnects"]:
        out.append("- No scoped disconnect marker was retained.")
    for t in s["trace"]:
        out.append(f"- {t['seat']} PID {t['pid']}, schema {t['schema']} · {t['ring_drops']} ring drops, "
                   f"{t['capped_frames']} capped frames, {t['producer_excess']} unassigned producer observations, "
                   f"{t['lost_mailbox']} lost pose submissions, {t['censored_cases']} censored cases.")
    out.append(f"- Shared clock fits {len(s['clock_fits'])}. Excluded incomplete or ambiguous brackets "
               f"{s['excluded_clock_brackets']}.")
    if "humanReplication" in s:
        out.extend(human_replication.markdown(s["humanReplication"]))
    else:
        out.append(f"- Unresolved archetypes {len(s['untyped_targets'])}. Verified human occurrences excluded 0.")
    for fault in s["issues"]:
        out.append("- " + fault)
    out.extend(["", "## Geometry by landmark and participant", "",
        "| Archetype | Action | Landmark | Body | Passed/eligible (missing) | m p50/p90 | ° p50/p90 |",
        "|---|---|---|---|---|---|---|"])
    for row in card["rows"]:
        for name, bodies in row["windows"].items():
            for body, count in bodies.items():
                err = count["errors"]
                values = ["/".join(fmt(err[u][p], 3 if u == "position_m" else 1) for p in ("p50", "p90"))
                          for u in ("position_m", "yaw_deg")]
                out.append("| " + " | ".join((row["archetype"], row["family"], name, body, cell(count), *values)) + " |")
    out.extend(["", "## One-render steps over 1 m", ""])
    jumps = [(r["archetype"] + " · " + r["family"], e) for r in card["rows"] for e in r["evidence"] if e["metric"] == "step"]
    jumps.extend(("action unresolved", e) for e in s["unassigned_steps"])
    for label, e in jumps:
        out.append(f"- {label} · {e['seat']} frames {e['frames'][0]}–{e['frames'][1]} · {e['metres']:.3f} m · "
                   f"{e['writer']} · signed relocation {'verified' if e['signed_relocation'] else 'unverified'}.")
    if not jumps:
        out.append("No qualifying jump in the retained samples.")
    out.extend(["", "## Outcome exceptions", ""])
    exceptions = [e for r in card["rows"] for e in r["evidence"]
                  if e["metric"] in ("debit", "death cause", "guest death hold") and e["passed"] is False]
    for e in exceptions:
        if e["metric"] == "debit":
            reason = f"{e['origin']} wound {e['serial']} ? {e['host_debits']} host debits"
        elif e["metric"] == "guest death hold":
            reason = f"guest held the death for {e['ms']} ms"
        else:
            reason = "host recorded a non-player killer"
        out.append(f"- Run {e['target'][2]}, encounter {e['target'][3]}, host actor {e['target'][-2]} ? {reason}.")
    if not exceptions:
        out.append("No failed outcome check in the eligible evidence.")
    if "peerDeaths" in s:
        out.extend(death_outcomes.markdown(s["peerDeaths"]))
    return "\n".join(out) + "\n"


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--session", required=True, type=Path)
    p.add_argument("--baseline", type=Path)
    p.add_argument("--output-dir", type=Path, help="save a separate scorecard and preserve the archive")
    p.add_argument("--selected-launches", action="store_true", help="restrict traces and motion to the collector-selected processes")
    p.add_argument("--humans-only", action="store_true", help="label untyped signed births in a known humans-only session as inferred")
    args = p.parse_args(argv)
    try:
        card = score(args.session, args.selected_launches or args.humans_only, args.humans_only)
        if args.baseline:
            base = read_json(args.baseline)
            if base.get("scorecard_version") == 1 and base.get("session") == args.baseline.parent.name:
                journals = {s: read_json(q) for s in SEATS
                            if (q := recording_names.recorded(args.baseline.parent/s/"NoReturnCoop.status.json")).is_file()}
                if journals and all(v.get("build") == base["build"] for v in journals.values()):
                    base.setdefault("summary", {})["motion"] = motion_counts(journals)
            apply_baseline(card, base)
        out = args.output_dir or args.session
        if args.baseline and (out/"scorecard.json").resolve() == args.baseline.resolve():
            raise ValueError("choose --output-dir to preserve the input baseline")
        out.mkdir(parents=True, exist_ok=True)
        content = markdown(card)
        (out / "scorecard.json").write_text(json.dumps(card, ensure_ascii=False, indent=2, allow_nan=False)
                                                    + "\n", encoding="utf-8")
        (out / "scorecard.md").write_text(content, encoding="utf-8")
        print(f"{card['build']} | {args.session} | {len(card['rows'])} rows")
    except (OSError, ValueError, KeyError, TypeError, struct.error) as exc:
        print(f"Scorecard unavailable | {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

