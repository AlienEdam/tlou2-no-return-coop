"""Compare living post-pose infected draws using the two PCs' local motion journals."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
from dataclasses import dataclass, replace
import hashlib
import json
import math
import re
from enemy_motion_writers import WriterIntervals, peer_step

FILE = re.compile(r"NoReturn(?:Coop|Standalone)\.enemy-motion\.(\d+)\.(\d+)\.jsonl", re.I)
MAX_DRAW_US = 125_000
MAX_CLOCK_GAP_US = 6_000_000
MAX_CLOCK_ERROR_US = 25_000
KINDS = ("runner", "stalker", "clicker", "shambler", "bloater", "untyped", "dog")


@dataclass(slots=True)
class Draw:
    frame: int
    us: int
    gen: int
    alive: bool
    visible: bool
    rig: tuple | None
    nav: str
    writer: str
    root: str
    owner: str
    age: int
    body: tuple | None
    wire: tuple | None
    stock: tuple | None
    before_job: tuple | None
    binding: tuple
    nav_frame: int
    caller: int
    segment: tuple
    draw_state: dict | None = None
    yaw: float | None = None
    human_state: tuple | None = None
    presentation: dict | None = None

    def drawn(self):
        return self.alive and self.visible and self.rig is not None


def point(value):
    if value is None:
        return None
    if len(value) != 3 or not all(isinstance(v, (float, int)) and math.isfinite(v) for v in value):
        raise ValueError("invalid enemy motion position")
    return tuple(value)


def dog_summary(status):
    """Read command counters separately from model visibility and job refusals."""
    return {field: status.get(field) for field in (
        "capture", "sent", "received", "stored", "selected", "applied", "fallback",
        "refused", "submittedRoots", "visibleRigs", "rejectedJobs")}


class Capture:
    def __init__(self):
        self.draws = defaultdict(lambda: defaultdict(list))
        self.relocations = defaultdict(list)
        self.clocks = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
        self.kinds = defaultdict(set)
        self.sources = defaultdict(lambda: defaultdict(set))
        self.files = []
        self.issues = []
        self.boundaries = defaultdict(list)
        self.draw_counts = Counter()
        self.writers = defaultdict(list)
        self.host_writers = defaultdict(list)
        self.host_writer_rows = Counter()
        self.writer_sources = set()
        self.state_sources = set()
        self.writer_counters = {}
        self.glide_starts = []
        self.has_glide_journal = False
        self.infected_renders = {}

    def batch(self, b, source, host):
        labels = b["labels"]
        actors = b["actors"]

        def actor(i):
            descriptor = actors[i]
            key = descriptor[:8]
            gen, kind, role = descriptor[8:11]
            if (len(key) != 8 or not all(key[:5]) or gen <= 0 or role != int(host)
                    or (kind not in KINDS and kind != "human") or not key[6 if host else 7]):
                raise ValueError("invalid motion actor or role")
            key = tuple(key)
            self.sources[key[:4]][host].add(source)
            self.kinds[key].add(kind)
            return key, gen, tuple(descriptor[11:15]), (*source,descriptor[15])

        def states(field, count):
            decoded = {}
            for idx, nav, move, owner, reason, owner_move, solver, *rest in b.get(field, []):
                if host or not 0 <= idx < count or idx in decoded:
                    raise ValueError("invalid motion state reference")
                if labels[owner] not in ("Free", "Committed", "Unknown") or min(move, owner_move) < 0:
                    raise ValueError("invalid motion owner state")
                state = dict(navigationAction=labels[nav], navigationMove=move, ownerState=labels[owner],
                             ownerReason=labels[reason], ownerMove=owner_move, sameFrameSolver=labels[solver])
                if field == "setterStates":
                    replaced, disposition = rest
                    if replaced not in (0, 1):
                        raise ValueError("invalid root replacement flag")
                    state.update(replaced=bool(replaced), disposition=labels[disposition])
                elif rest:
                    raise ValueError("invalid draw state")
                decoded[idx] = state
            return decoded

        if not host and "setterStates" in b:
            self.state_sources.add(source)
        draw_states = states("drawStates", len(b["draws"]))
        human = {}
        for idx, yaw, tick, behavior, move, flags, shooting in b.get("humanDraws", []):
            if (not 0 <= idx < len(b["draws"]) or idx in human or actors[b["draws"][idx][0]][9] != "human"
                    or (yaw is not None and (not math.isfinite(yaw) or abs(yaw) > 180.001))
                    or min(tick, behavior, move, flags) < 0 or flags > 63 or shooting not in (0, 1)):
                raise ValueError("invalid human draw observation")
            human[idx] = yaw, (tick, behavior, move, flags, shooting)
        presentation = {}
        for observation in b.get("humanPresentation", ()):
            idx = observation["draw"]
            if idx not in human or idx in presentation:
                raise ValueError("invalid human presentation draw")
            presentation[idx] = observation
        host_roots = {r["draw"]: r for r in b.get("hostRootDraws", ())}
        for witness in b.get("infectedRenderDraws", ()):
            idx = witness["draw"]
            if host or not 0 <= idx < len(b["draws"]):
                raise ValueError("invalid guest infected render")
            actor_index, frame, us = b["draws"][idx][:3]
            key, generation, _, segment = actor(actor_index)
            self.infected_renders[key, generation, segment, frame, us] = witness, host_roots.get(idx, {})
        for index, values in enumerate(b["draws"]):
            i, frame, us, alive, visible, rig, nav, writer, root, owner, age, body, wire, stock, before, nav_frame, caller = values
            key, gen, binding, segment = actor(i)
            self.draw_counts[segment,key[:4]] += 1
            if frame <= 0 or us <= 0:
                raise ValueError("invalid motion draw time")
            self.draws[key][host].append(Draw(frame, us, gen, alive, visible, point(rig),
                labels[nav], labels[writer], labels[root], labels[owner], age,
                point(body), point(wire), point(stock), point(before), binding, nav_frame, caller, segment, draw_states.get(index),
                *human.get(index, (None, None)), presentation.get(index)))
        for i, frame, us, cause, nav, before, after, target, nav_frame in b["relocations"]:
            key, gen, _, segment = actor(i)
            self.relocations[key].append(dict(frame=frame, us=us, generation=gen, cause=labels[cause],
                navigation=labels[nav], navigationFrame=nav_frame, bodyBefore=point(before), bodyAfter=point(after),
                target=point(target),segment=segment))
        if "glides" in b and not host:
            self.has_glide_journal = True
            for idx, frame, us, before, target, first in b["glides"]:
                key, gen, _, segment = actor(idx)
                self.glide_starts.append(dict(target=key, generation=gen, frame=frame, us=us, segment=segment,
                                              displayed=point(before), requested=point(target), firstDraw=point(first)))
        if "writes" in b and not host:
            self.writer_sources.add(source)
        writes = b.get("writes", [])
        destination = self.host_writers if host else self.writers
        role = "host" if host else "guest"
        setter_states = states("setterStates", len(writes))
        actions = {}
        for idx, reason, move, proposal in b.get("rootActions", []):
            if not 0 <= idx < len(writes) or idx in actions or writes[idx][5] or writes[idx][7] != 0x1D5A89F:
                raise ValueError("invalid root action writer reference")
            actions[idx] = dict(rootAuthority=labels[reason], nativeMove=move, stockProposal=point(proposal))
        for index, values in enumerate(writes):
            i, begin, end, first, last, matrix, site, caller, before, after, submitted, other, nav_result, in_world = values
            if not 0 <= i < len(actors):
                raise ValueError(f"invalid {role} motion writer actor reference")
            key, gen, binding, segment = actor(i)
            if (not (0 < begin <= end and 0 < first <= last and all(binding))
                    or matrix not in (0,1) or in_world not in (0,1)):
                raise ValueError(f"invalid {role} motion writer identity or interval")
            if before is None or after is None:
                raise ValueError(f"missing {role} motion writer readback")
            destination[key].append(dict(segment=segment,generation=gen,binding=binding,beginUs=begin,endUs=end,
                firstFrame=first,lastFrame=last,matrix=bool(matrix),site=labels[site],callerRva=caller,
                before=point(before),after=point(after),submitted=point(submitted),otherAtEntry=point(other),
                navigationResult=point(nav_result),submittedInWorld=bool(in_world),**actions.get(index, {}),
                **({"setterState": setter_states[index]} if index in setter_states else {})))
        if host and writes:
            self.host_writer_rows[source] += len(writes)
        for hb, gb, run, enc, sent, at, host_receive, segment in b["clocks"]:
            room = (hb, gb, run, enc)
            if host != bool(host_receive) or not all(room) or min(sent, at) <= 0:
                raise ValueError("invalid motion clock role or room")
            self.sources[room][host].add(source)
            self.clocks[room][sent][host].append((at,(*source,segment)))
        for hb, gb, run, enc, opened, count, drops, segment in b.get("rooms",[]):
            self.boundaries[(*source,segment),(hb,gb,run,enc)].append((opened,count,drops))

    def read(self, path, source, host, expected):
        digest = hashlib.sha256()
        count = 0
        # Verify before admitting any observations from this file.
        if expected is not None:
            with path.open("rb") as f:
                for block in iter(lambda: f.read(1024 * 1024), b""):
                    digest.update(block)
            if digest.hexdigest() != expected:
                raise ValueError("motion journal SHA-256 differs from collector manifest")
        with path.open("rb") as f:
            for line in f:
                if not line.endswith(b"\n"):
                    self.issues.append(f"{path.name} has an incomplete final batch")
                    break
                b = json.loads(line)
                if b.get("v") != 1 or b["batch"] != count + 1:
                    raise ValueError("unsupported or discontinuous motion journal")
                self.batch(b, source, host)
                count += 1
        self.files.append(dict(seat=source[0], file=path.name, batches=count))


class SharedClock:
    """Each host receive lies between an authenticated guest send and its accepted echo."""
    def __init__(self, exchanges):
        self.anchors = []
        self.rejected = 0
        for sent, sides in sorted(exchanges.items()):
            if len(sides[True]) == len(sides[False]) == 1:
                (host,hp),(ack,gp) = sides[True][0], sides[False][0]
                error = (ack - sent) / 2
                if 0 < error <= MAX_CLOCK_ERROR_US:
                    self.anchors.append((sent + error, host, error, gp, hp))
                    continue
            self.rejected += 1
        self.times = [a[0] for a in self.anchors]

    def host_time(self, us, period):
        i = bisect_right(self.times, us)
        if i == 0 or len(self.times) < 2:
            return None
        if i == len(self.times):
            if us != self.times[-1]:
                return None
            i -= 1
        a, b = self.anchors[i-1:i+1]
        if a[3:] != b[3:] or a[3] != period:
            return None
        width, advance = b[0] - a[0], b[1] - a[1]
        if not (0 < width <= MAX_CLOCK_GAP_US and advance > 0
                and abs(advance - width) <= a[2] + b[2] + width * .001):
            return None
        t = (us - a[0]) / width
        return a[1] + t * advance, (1-t) * a[2] + t * b[2], a[4]


def consecutive(a, b):
    return (a.segment == b.segment and a.gen == b.gen and b.frame == a.frame + 1 and 0 < b.us-a.us <= MAX_DRAW_US
            and a.drawn() and b.drawn())


def latest(draws):
    # A final job may publish twice in one render. Keep its last readback.
    by_frame = {}
    ambiguous = set()
    for d in sorted(draws, key=lambda d: d.us):
        key = (d.segment,d.frame)
        prior = by_frame.get(key)
        if prior and prior.alive and d.alive and (prior.gen,prior.binding[1]) != (d.gen,d.binding[1]):
            ambiguous.add(key)
        by_frame[key] = d
    for key in ambiguous:
        by_frame[key] = replace(by_frame[key],rig=None,writer="multiple live bindings in one render")
    return sorted(by_frame.values(), key=lambda d: d.us)


class HostDraws:
    def __init__(self, rows, include_corpses=False):
        self.rows = rows
        self.include_corpses = include_corpses
        self.times = [d.us for d in rows]
        # A prefix sum also checks every interval crossed by the clock error bounds.
        self.breaks = [0]
        for a, b in zip(rows, rows[1:]):
            good = self.continuous(a, b) and math.dist(a.rig, b.rig) <= 1
            self.breaks.append(self.breaks[-1] + int(not good))

    def visible(self, d):
        return d.visible and d.rig is not None if self.include_corpses else d.drawn()

    def continuous(self, a, b):
        if not self.include_corpses:
            return consecutive(a, b)
        return (a.segment == b.segment and a.gen == b.gen and a.alive == b.alive
                and a.binding[1:3] == b.binding[1:3] and b.frame == a.frame + 1
                and 0 < b.us-a.us <= MAX_DRAW_US and self.visible(a) and self.visible(b))

    def at(self, us, error, period):
        left = bisect_right(self.times, us-error)-1
        right = bisect_left(self.times, us+error)
        if (left < 0 or right >= len(self.rows) or self.breaks[left] != self.breaks[right]
                or self.rows[left].segment != period or self.rows[right].segment != period):
            return None
        i = bisect_left(self.times, us)
        b = self.rows[i]
        if b.us == us:
            return (b.rig, b.gen, self.breaks[i]) if self.visible(b) else None
        a = self.rows[i-1]
        t = (us-a.us)/(b.us-a.us)
        return tuple(x+t*(y-x) for x, y in zip(a.rig, b.rig)), b.gen, self.breaks[i]


def outside(a, b, threshold):
    """Fractional intervals outside the sphere for a linearly interpolated relative root."""
    v = tuple(y-x for x, y in zip(a,b))
    aa = sum(x*x for x in v)
    bb = 2*sum(x*y for x, y in zip(a,v))
    cc = sum(x*x for x in a)-threshold*threshold
    cuts = [0., 1.]
    disc = bb*bb-4*aa*cc
    if aa and disc > 0:
        cuts += [t for sign in (-1,1) if 0 < (t := (-bb+sign*math.sqrt(disc))/(2*aa)) < 1]
    cuts.sort()
    spans = []
    for lo, hi in zip(cuts, cuts[1:]):
        mid = (lo+hi)*.5
        if (aa*mid+bb)*mid+cc > 0:
            spans.append((lo,hi))
    return spans


def witness(d):
    return dict(frame=d.frame, navigation=d.nav, writer=d.writer, rootBranch=d.root, owner=d.owner,
                hostPacketAgeMs=d.age if d.age >= 0 else None, guestRig=d.rig, body=d.body,
                receivedHost=d.wire, stockNavigation=d.stock, beforeNativeJob=d.before_job,
                bodyHandleRigModel=d.binding, navigationFrame=d.nav_frame, writerCallerRva=d.caller)


def totals():
    return dict(occurrences=0, hostDraws=0, guestDraws=0, hostObservedMs=0., matchedDraws=0, pairedMs=0.,
                over2Ms=0., over5Ms=0., unmeasuredMs=0., unknownDraws=Counter(),
                guestConsecutiveSteps=0, unsignedStepsOver1m=0, signedStepsOver1m=0,
                outOfPlaceDrawConditions=Counter())


def measure(key, host, guest, clock, events, row, episodes, jumps, writers, observe_interval=None):
    reference = HostDraws(host)
    row["hostDraws"] += len(host)
    row["guestDraws"] += len(guest)
    row["hostObservedMs"] += sum((b.us-a.us)/1000 for a,b in zip(host,host[1:]) if consecutive(a,b))
    times_guest = [d.us for d in guest]
    for e in events:
        e["drawnGapBeforeM"] = e["drawnGapAfterM"] = None
        i = bisect_left(times_guest,e["us"])
        if not clock or not 0 < i < len(guest):
            continue
        a,b = guest[i-1:i+1]
        if not consecutive(a,b) or b.gen != e["generation"] or b.segment != e["segment"]:
            continue
        for d,field in ((a,"drawnGapBeforeM"),(b,"drawnGapAfterM")):
            timing = clock.host_time(d.us,d.segment)
            paired = reference.at(*timing) if timing else None
            if paired:
                e[field] = math.dist(d.rig,paired[0])
    prev = previous_match = episode = None
    signed = defaultdict(list)
    for e in events:
        if e["cause"] in ("confirmed host teleport","signed birth"):
            signed[e["segment"],e["generation"],e["frame"]].append(e)
    for d in guest:
        times = clock.host_time(d.us,d.segment) if clock else None
        matched = reference.at(*times) if times and d.drawn() else None
        if not matched:
            reason = ("dead" if not d.alive else "hidden or rig unavailable" if not d.drawn()
                      else "unbound occurrence" if not all(key[6:]) else "missing peer draw" if not host
                      else "clock unavailable" if not times else "host draw gap or discontinuity")
            row["unknownDraws"][reason] += 1
        else:
            row["matchedDraws"] += 1
            if math.dist(d.rig,matched[0]) > 2:
                for label, condition in (("navigation",d.nav),("root",d.root),("writer",d.writer)):
                    row["outOfPlaceDrawConditions"][label+" / "+condition] += 1
                freshness = "wire age unavailable" if d.age < 0 else "wire older than 150 ms" if d.age > 150 else "wire at most 150 ms"
                row["outOfPlaceDrawConditions"][freshness] += 1
        step_ok = prev is not None and consecutive(prev,d)
        if step_ok:
            row["guestConsecutiveSteps"] += 1
            step = math.dist(prev.rig,d.rig)
            if step > 1:
                verified = matched is not None and math.dist(matched[0],d.rig) <= .30 and any(
                               prev.us <= e["us"] <= d.us and math.dist(e["target"],d.rig) <= .30
                               for frame in (prev.frame,d.frame) for e in signed[d.segment,d.gen,frame])
                row["signedStepsOver1m" if verified else "unsignedStepsOver1m"] += 1
                path = writers.between(prev, d)
                jumps.append(dict(target=key, generation=d.gen, frames=[prev.frame,d.frame], metres=step,
                    signedRelocation=verified, previousRig=prev.rig, previousBinding=prev.binding,
                    peerDraw=peer_step(prev,d,previous_match,matched), writerPath=path, **writers.step_state(prev, d, path), **witness(d)))
        if not (step_ok and matched and previous_match and matched[1:] == previous_match[1:]):
            if prev and prev.alive and d.us >= prev.us:
                row["unmeasuredMs"] += (d.us-prev.us)/1000
            episode = None
        else:
            a = tuple(x-y for x,y in zip(prev.rig,previous_match[0]))
            b = tuple(x-y for x,y in zip(d.rig,matched[0]))
            dt = d.us-prev.us
            row["pairedMs"] += dt/1000
            for threshold in (5,2):
                spans = outside(a,b,threshold)
                outside_ms = sum(hi-lo for lo,hi in spans)*dt/1000
                row[f"over{threshold}Ms"] += outside_ms
                if threshold == 5:
                    over5_ms = outside_ms
                    continue
                if observe_interval is not None:
                    observe_interval(key,d,dt/1000,outside_ms,over5_ms)
                for lo,hi in spans:
                    start, end = prev.us+lo*dt, prev.us+hi*dt
                    if episode is None or episode["endGuestUs"] != start:
                        episode = dict(target=key, hostGeneration=matched[1], guestGeneration=d.gen,
                                       startGuestUs=start, startHostUs=clock.host_time(start,d.segment)[0], maxGapM=0.)
                        crossed = math.dist(prev.rig,previous_match[0]) <= 2
                        episode["entry"] = dict(crossedFromWithin2m=crossed,frames=[prev.frame,d.frame],
                            guestBefore=prev.rig,guestAfter=d.rig,navigation=d.nav,navigationFrame=d.nav_frame,
                            peerDraw=peer_step(prev,d,previous_match,matched),writerPath=writers.between(prev,d))
                        episodes.append(episode)
                    episode["endGuestUs"] = end
                    episode["endHostUs"] = clock.host_time(end,d.segment)[0]
                    for fraction, sample, host_root in ((lo,prev,previous_match[0]),(hi,d,matched[0])):
                        gap = math.sqrt(sum((x+fraction*(y-x))**2 for x,y in zip(a,b)))
                        if gap > episode["maxGapM"]:
                            episode.update(maxGapM=gap, evidence=witness(sample), hostRig=host_root,
                                           cause="unresolved", observedRootBranch=sample.root, clockUncertaintyUs=times[1])
                if not spans or spans[-1][1] < 1:
                    episode = None
        prev, previous_match = d, matched


def score_capture(capture, births=(), *, observe_interval=None):
    clocks = {}
    for room, exchanges in capture.clocks.items():
        if all(len(capture.sources[room][s]) == 1 for s in (True,False)):
            clocks[room] = SharedClock(exchanges)
    rows = {kind:totals() for kind in KINDS}
    stalker_rooms = defaultdict(Counter)
    room_fields = ("pairedMs", "over2Ms", "unmeasuredMs", "unsignedStepsOver1m", "guestConsecutiveSteps")
    episodes, jumps, relocations, missing = [], [], [], []
    for key, kind in births:
        if kind in KINDS:
            capture.kinds[key].add(kind)
    for key, kinds in sorted(capture.kinds.items()):
        if kinds - {"untyped"} == {"human"}:
            continue  # These occurrences are measured from the selected peer journals in human_replication.
        known = kinds-{"untyped"}
        kind = next(iter(known)) if len(known)==1 else "untyped"
        sides = capture.draws[key]
        host, guest = latest(sides[True]), latest(sides[False])
        row = rows[kind]
        row["occurrences"] += 1
        if not host or not guest:
            missing.append(dict(target=key, archetype=kind, hostDraws=len(host),guestDraws=len(guest)))
        events = capture.relocations[key]
        writers = WriterIntervals(capture.writers[key], capture.writer_sources, capture.state_sources)
        before = {f:row[f] for f in room_fields} if kind=="stalker" else {}
        measure(key, host, guest, clocks.get(key[:4]) if all(key[6:]) else None,
                events,row,episodes,jumps,writers,observe_interval)
        if before:
            room_row = stalker_rooms[key[:4]]
            for field, previous in before.items():
                room_row[field] += row[field]-previous
        relocations.extend(dict(occurrenceKey=key, archetype=kind, **e) for e in events)
    coverage=[]
    for source,room in sorted(set(capture.draw_counts)|set(capture.boundaries)):
        markers=capture.boundaries[source,room]
        closes=[(count,drops) for opened,count,drops in markers if not opened]
        recorded=capture.draw_counts[source,room]
        complete=(bool(markers) and markers[-1][0]==0 and sum(bool(e[0]) for e in markers)==len(closes)
                  and all(not drops for _,drops in closes) and sum(count for count,_ in closes)==recorded)
        coverage.append(dict(seat=source[0],process=source[1:3],segment=source[3],room=room,recordedDraws=recorded,
                             closedAndDrained=complete))
    for row in rows.values():
        if not row["pairedMs"]:
            row["over2Ms"]=row["over5Ms"]=None
    for jump in jumps:
        kind = capture.kinds[jump["target"]] - {"untyped"}
        row = rows[next(iter(kind)) if len(kind)==1 else "untyped"]
        if not jump["signedRelocation"]:
            row.setdefault("unsignedStepDirections",Counter())[jump["peerDraw"]["direction"]] += 1
            row.setdefault("unsignedStepWriterPaths",Counter())[jump["writerPath"]["result"]] += 1
    for episode in episodes:
        entry = episode["entry"]
        path = entry["writerPath"]
        peer = entry["peerDraw"]
        # Compare both guest draws to the same ending host draw so host travel
        # alone cannot establish the cause of a threshold crossing.
        if (entry["crossedFromWithin2m"] and peer["direction"]=="farther"
                and peer["gapHoldingGuestStillM"]<=2<peer["gapAfterM"] and peer["guestStepContributionM"]>.30
                and path["result"]=="body setter and matrix store match drawn step"):
            episode["cause"] = path["bodySite"]+" followed by "+path["matrixSite"]+" at departure"
    stalker_encounters = []
    for room, values in sorted(stalker_rooms.items()):
        journals = [c for c in coverage if c["room"]==room]
        closed = (all(len(capture.sources[room][role])==1 for role in (False,True)) and
                  len({c["seat"] for c in journals})==2 and all(c["closedAndDrained"] for c in journals))
        percent = 100*values["over2Ms"]/values["pairedMs"] if values["pairedMs"] else None
        # An observed breach is reportable even if the process ended early.
        # A partial or empty journal cannot establish a low whole-encounter count.
        count = values["unsignedStepsOver1m"]
        steps_met = None
        if count>=10:
            steps_met = False
        elif closed and percent is not None and values["guestConsecutiveSteps"]:
            steps_met = True
        stalker_encounters.append(dict(room=room, **values, over2Percent=percent, bothJournalsClosed=closed,
            pairedTimeUnder5Percent=percent<5 if percent is not None else None, unsignedStepsUnder10=steps_met))
    result = dict(files=capture.files, issues=capture.issues, captureCoverage=coverage, byArchetype=rows, stalkerEncounters=stalker_encounters,
                writerCoverage=list(capture.writer_counters.values()),
                clocks=[dict(room=room,anchors=len(c.anchors),rejected=c.rejected) for room,c in clocks.items()],
                missingOccurrences=missing, episodes=episodes, guestStepsOver1m=jumps, relocations=relocations,
                **({"ordinaryGlideStarts": capture.glide_starts} if capture.has_glide_journal else {}))
    if capture.host_writer_rows:
        lives = defaultdict(lambda: defaultdict(Counter))
        for target, entries in capture.host_writers.items():
            for call in entries:
                segment = call["segment"]
                life = target, call["generation"], segment[-1]
                counts = lives[segment[:-1]][life]
                counts["matrix" if call["matrix"] else "body"] += 1
        result["hostWriterCoverage"] = [
            dict(seat=seat, process=[pid, birth], role="host", recordedRows=count,
                 occurrences=[dict(target=target, generation=gen, segment=segment,
                                   bodyRows=n["body"], matrixRows=n["matrix"])
                              for (target, gen, segment), n in sorted(lives[seat,pid,birth].items())])
            for (seat, pid, birth), count in sorted(capture.host_writer_rows.items())]
    if capture.infected_renders:
        from infected_render_score import score
        result["infectedRender"] = score(capture, latest, consecutive)
    return result


def score_session(folder, seats, statuses, classify, selected_only=False):
    cap = Capture()
    births = set()
    manifest = folder/"manifest.json"
    machines = json.loads(manifest.read_bytes()).get("machines",{}) if manifest.exists() else {}
    if not any("enemyMotion" in s for s in statuses.values()) and not any(
            next(recording_names.recordings(folder/name, "NoReturnCoop.enemy-motion.*.*.jsonl"),None) for name in seats.values()
    ) and not any(r.get("kind")=="enemyMotion" for m in machines.values() for r in m.get("files",[]) if isinstance(r,dict)):
        return score_capture(cap)
    for seat, name in seats.items():
        directory = folder/name
        status = statuses.get(seat,{})
        if not directory.is_dir():
            continue
        roles = defaultdict(set)
        observed_roles = defaultdict(set)
        writer_samples = {}
        snapshots = [status]
        for path in recording_names.recordings(directory, "NoReturnCoop.status.*.*.json"):
            snapshots.append(json.loads(path.read_bytes()))
        for snapshot in snapshots:
            if selected_only and any(snapshot.get(k) != status.get(k) for k in ("processId", "processCreationFiletime")):
                continue
            if snapshot.get("build") != status.get("build"):
                continue
            proc = snapshot.get("processId"),snapshot.get("processCreationFiletime")
            role = snapshot.get("role")
            stats = snapshot.get("enemyMotion", {})
            if all(proc) and role in ("host", "guest"):
                roles[proc].add(role)
                if stats.get("observations", 0) or stats.get("savedDraws", 0):
                    observed_roles[proc].add(role)
            for b in snapshot.get("enemies",{}).get("waveSpawnOrder",{}).get("history",[]):
                k = tuple(b.get(n,0) for n in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId"))
                if all(k[:5]) and all(k[6:]):
                    births.add((k,classify(b.get("archetype"))))
            if "writerCalls" in stats and role == "guest":
                count = stats.get("observations", 0)
                if proc not in writer_samples or count > writer_samples[proc][0]:
                    writer_samples[proc] = count, stats["writerCalls"]
            if stats.get("queueDrops"):
                cap.issues.append(f"{name} PID {proc[0]} reports {stats['queueDrops']} motion queue drops")
        for proc, (_, counters) in writer_samples.items():
            if (observed_roles[proc] or roles[proc]) == {"guest"}:
                cap.writer_counters[name,proc] = dict(seat=name,process=proc,**counters)
        receipts = {v["path"]:v["sha256"] for v in machines.get(name,{}).get("files",[])
                    if isinstance(v,dict) and FILE.fullmatch(v.get("path",""))}
        if status.get("enemyMotion",{}).get("observations") and not any(recording_names.recordings(directory, "NoReturnCoop.enemy-motion.*.*.jsonl")):
            cap.issues.append(f"{name} recorded enemy motion but its process journal is missing")
        for path in sorted(recording_names.recordings(directory, "NoReturnCoop.enemy-motion.*.*.jsonl")):
            match = FILE.fullmatch(path.name)
            if not match:
                continue
            proc = tuple(map(int,match.groups()))
            if selected_only and proc != (status.get("processId"),status.get("processCreationFiletime")):
                continue
            launch_roles = observed_roles[proc] or roles[proc]
            if not launch_roles:
                cap.issues.append(f"{name}/{path.name} has no matching launch status")
                continue
            if len(launch_roles) != 1:
                cap.issues.append(f"{name}/{path.name} has conflicting launch roles")
                continue
            if manifest.exists() and path.name not in receipts:
                cap.issues.append(f"{name}/{path.name} is absent from the collector manifest")
                continue
            cap.read(path,(name,*proc),"host" in launch_roles,receipts.get(path.name))
        cap.issues.extend(f"{name}/{p} is missing" for p in receipts if not (directory/p).is_file())
    return score_capture(cap,births)


def markdown(result):
    out = ["", "## Living enemy positions on the shared clock", ""]
    if not result["files"]:
        return out+["Paired drawn-root time is unavailable in this archive."]
    for entry in result.get("hostWriterCoverage", ()):
        out.extend([f"{entry['seat']} recorded {entry['recordedRows']:,} host motion writer rows "
                    f"for PID {entry['process'][0]}.", ""])
    out += ["Times are enemy-seconds. Durations interpolate consecutive visible guest draws against the host’s evaluated rig. Missing coverage includes gaps in either draw stream and in the clock brackets.", "",
            "| Archetype | Paired s | >2 m s | >5 m s | Unmeasured s | Guest steps >1 m without a verified relocation |",
            "|---|---:|---:|---:|---:|---:|"]
    for kind,row in result["byArchetype"].items():
        if row["occurrences"]:
            times = [f"{row[k]/1000:.3f}" if row["pairedMs"] else "—" for k in ("pairedMs","over2Ms","over5Ms")]
            out.append("| "+" | ".join([kind,*times,f"{row['unmeasuredMs']/1000:.3f}",str(row["unsignedStepsOver1m"])])+" |")
    if result.get("stalkerEncounters"):
        out += ["", "The stalker targets are below 5% of paired time beyond 2 m and fewer than 10 unsigned steps over 1 m per encounter.", "",
                "| Stalker encounter (host boot / guest boot / run / encounter) | Paired s | Time >2 m | Unsigned steps >1 m | Both journals closed |",
                "|---|---:|---:|---:|---|"]
        for r in result["stalkerEncounters"]:
            room = " / ".join(map(str,r["room"]))
            percent = "unmeasured" if r["over2Percent"] is None else f"{r['over2Percent']:.2f}%"
            closed = "yes" if r["bothJournalsClosed"] else "no"
            out.append(f"| {room} | {r['pairedMs']/1000:.3f} | {percent} | {r['unsignedStepsOver1m']} | {closed} |")
    if "infectedRender" in result:
        out += ["", "| Ordinary infected | Eligible enemy-s | Glide s | Unresolved moving s | Twitches / min | 1 cm / min | Contrary writers | Prediction reversals |",
                "|---|---:|---:|---:|---:|---:|---:|---:|"]
        for kind,r in result["infectedRender"]["archetypes"].items():
            def rate(k): return f"{r[k]:.2f}" if r[k] is not None else "unscored"
            out.append(f"| {kind} | {r['eligibleUs']/1e6:.3f} | {r['glideUs']/1e6:.3f} | {r['unknownMovementUs']/1e6:.3f} | "
                       f"{rate('fullPerMinute')} | {rate('geometry1cmPerMinute')} | {r['contraryFinalWriters']} | {r['predictionReversals']} |")
    complete=sum(r["closedAndDrained"] for r in result["captureCoverage"])
    out += ["", f"{len(result['episodes'])} out-of-place episodes. {len(result['missingOccurrences'])} occurrences lack a draw stream on at least one seat. {complete}/{len(result['captureCoverage'])} seat/encounter journals have a recorded end and every observed draw. The JSON includes each episode’s endpoints, maximum gap and guest writer observations."]
    out.extend("- "+issue for issue in result["issues"])
    for kind,row in result["byArchetype"].items():
        if row.get("unsignedStepDirections"):
            directions=", ".join(f"{n} {label}" for label,n in sorted(row["unsignedStepDirections"].items()))
            paths=", ".join(f"{n} {label}" for label,n in sorted(row["unsignedStepWriterPaths"].items()))
            out.append(f"- {kind.capitalize()} unsigned steps on paired draws or with missing host coverage: {directions}. Writer evidence: {paths}.")
    return out
