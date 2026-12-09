"""Offline evidence from completed human jobs, the generated clip catalogue and the arrival journal."""
from collections import Counter, defaultdict
from bisect import bisect_left, bisect_right
import re

import enemy_motion as motion
from human_replication import Reference
from human_presentation import reference_layers


def catalogue(path):
    text = path.read_text()
    def array(name):
        return re.search(r"\b"+name+r"\[[^\]]+\]=\{(.*?)\};", text, re.S)[1]
    def numbers(name):
        return [int(re.sub(r"[uUlL]+$", "", token.strip()), 0)
                for token in array(name).split(",") if token.strip()]
    names = re.findall(r'"([^"]+)"', array("Names"))
    index = defaultdict(list)
    for clip, namespace, package in zip(numbers("Clips"), numbers("Namespaces"), numbers("Packages"), strict=True):
        index[clip].append([f"{namespace:08x}", names[package]])
    return index


def source_verdict(a, sources):
    def lookup(stamp, seq):
        return [h for h in sources.get(stamp, ()) if h["sequence"] in (0, seq)]
    if not (a["completed"] and a["peer"] and a["sequence"]):
        return "unavailable"
    older = lookup(a["captureUs"], a["sequence"])
    if a["afterSequence"]:
        newer = lookup(a["afterCaptureUs"], a["afterSequence"])
        weight = a["alpha"]
        if weight == 1:
            older = newer
        elif 0 < weight < 1:
            older = [dict(completed=1, layers=[
                *[dict(layer, weight=weight*layer["weight"]) for layer in n["layers"]],
                *[dict(layer, weight=(1-weight)*layer["weight"]) for layer in o["layers"]]])
                for n in newer for o in older if n["layers"] and o["layers"]]
    outcomes = {reference_layers(a, h) for h in older}
    return outcomes.pop() if len(outcomes) == 1 else "unavailable"


def animation(cap, keys, statuses, index):
    native = defaultdict(Counter)
    screen, cases, fallbacks = Counter(), Counter(), Counter()
    candidates, bylife, completed_clips = [], [], defaultdict(lambda: defaultdict(Counter))
    simultaneous, cover_records, sampled_states = Counter(), Counter(), Counter()
    named_frames, missing_frames = defaultdict(set), defaultdict(set)
    guest = next(s for s in statuses.values() if s["role"] == "guest")
    cmds = guest["enemies"]["nativeEnemyCommands"]
    misses = cmds["enemyMissingClipDetails"]
    for key in sorted(keys):
        sources = defaultdict(list)
        local, provenance = Counter(), Counter()
        host_ref = Reference(motion.latest(cap.draws[key][True]))
        clock = motion.SharedClock(cap.clocks[key[:4]])
        for host in (True, False):
            seat = "LAN" if host else "PC1"
            for d in motion.latest(cap.draws[key][host]):
                if not d.presentation:
                    continue
                a = d.presentation["animation"]
                if d.drawn() and d.human_state:
                    sampled_states[seat,bool(d.human_state[0]),bool(d.human_state[3]&32),
                                   bool(d.human_state[3]&4)] += 1
                if d.human_state and d.human_state[3]&4 and d.drawn():
                    p = d.presentation
                    cover_records[seat,bool(p["coverHandle"]),bool(p["coverEntity"]),
                                  bool(p["anchorPosition"]),bool(p["anchorFacing"])] += 1
                if host and a["completed"] and a["captureUs"] and d.drawn():
                    sources[a["captureUs"]].append(a)
                stream = seat + (" peer" if a["peer"] else " native")
                for clip in {layer["clip"] for layer in a["layers"] if layer["weight"] > 0}:
                    if a["completed"] and d.drawn():
                        native[stream][clip] += 1
                        completed_clips[stream][key][clip] += 1
                        if not host:
                            named_frames[clip].add((d.segment,d.frame,key))
                if host:
                    continue
                outcome = a["outcome"] if d.drawn() else "unavailable"
                if outcome == "unavailable":
                    outcome = source_verdict(a, sources) if d.drawn() else "unavailable"
                if outcome == "unavailable" and d.drawn() and a["completed"] and a["layers"]:
                    timing = clock.host_time(d.us,d.segment)
                    verdict = "no continuous host bracket"
                    if timing and host_ref.at(*timing):
                        us,error,_ = timing
                        lo = bisect_right(host_ref.times,us-error)-1
                        hi = bisect_left(host_ref.times,us+error)
                        comparisons = {reference_layers(a,(h.presentation or {}).get("animation"))
                                       for h in host_ref.rows[lo:hi+1]}
                        verdict = comparisons.pop() if len(comparisons)==1 else "mixed bracket"
                    simultaneous[verdict] += 1
                if not d.alive:
                    display = "visible corpse" if d.visible and d.rig else "corpse without visible rig"
                elif not a["completed"]:
                    display = "live rig, job unobserved" if d.drawn() else "no complete visible rig"
                else:
                    display = ("peer" if a["peer"] else "native") + (" with named output" if a["layers"] else " with no named output")
                cases[outcome] += 1
                local[outcome] += 1
                screen[outcome, display] += 1
                provenance[display] += 1
                fallbacks.update((outcome, f) for f in a["fallbacks"])
                if outcome == "unresolved required layer":
                    missing_frames[d.segment,d.frame].add(key)
                    categories = [f for f in a["fallbacks"] if f in ("required final output", "required foot placement")]
                    if len(categories) != 1:
                        raise ValueError("ambiguous missing-layer disposition")
        bylife.append(dict(target=key, outcomes=local, display=provenance))
    for r in misses["top"]:
        clip = int(r["clip"], 16)
        candidates.append(dict(**r, catalogue=index.get(clip, []),
            namedCompletedDraws={stream: counts[clip] for stream, counts in native.items()},
            guestSuccessFramesWithOtherLifeRequiredMiss=sum(bool(missing_frames[s,f]-{life})
                for s,f,life in named_frames[clip])))
    banks = {p["package"] for p in candidates}
    bank_evidence = {}
    for stream, rows in native.items():
        evidence = defaultdict(list)
        for clip, n in rows.items():
            packages = {p for _, p in index.get(clip, [])}
            # Only a clip unique to a package witnesses use of that catalogue bank.
            if len(packages) == 1 and next(iter(packages)) in banks:
                evidence[next(iter(packages))].append(dict(clip=f"{clip:016x}", draws=n))
        bank_evidence[stream] = dict(evidence)
    return dict(outcomes=cases, screens=[[*k,n] for k,n in sorted(screen.items())],
                fallbackFlags=[[*k,n] for k,n in sorted(fallbacks.items())], occurrences=bylife,
                strictLookupVisits=cmds["ordinaryTwinUnresolvedClips"],
                missJournal={k:v for k,v in misses.items() if k not in ("top", "packages")},
                top=candidates, nativeBankEvidence=bank_evidence, sameScreenTimeForUnjoinedNamed=simultaneous,
                coverRecordFields=[[*k,n] for k,n in sorted(cover_records.items())],
                liveCoverSampling=[[*k,n] for k,n in sorted(sampled_states.items())],
                completedSids={s:{f"{k:016x}":n for k,n in sorted(rows.items())} for s,rows in native.items()},
                perLifeCompletedSids={s:[dict(target=k, clips={f"{c:016x}":n for c,n in counts.items()})
                    for k,counts in sorted(lives.items())] for s,lives in completed_clips.items()})


def binding(statuses):
    g = next(s for s in statuses.values() if s["role"] == "guest")
    e = g["enemies"]
    cmd = e["nativeEnemyCommands"]
    refs = cmd["ordinaryAnimationRefusals"]
    by_key = {(r["spawner"], r["occurrence"]):r for r in refs["byOccurrence"]}
    causes, targets = Counter(), []
    for r in cmd["ordinaryAnimationArrivals"]["byOccurrence"]:
        why = [v for v in r["reasons"] if v["decision"] == "no current slot for occurrence"]
        key = r["spawner"], r["occurrence"]
        count = sum(v["count"] for v in why)
        if count != by_key[key]["unboundCounts"]["binding"]:
            raise ValueError("refusals and arrival decisions disagree")
        for v in why:
            causes[v["cause"]] += v["count"]
        targets.append(dict(spawner=key[0], occurrence=key[1], refusals=count,
            arrivals=r["count"], outcomes=r["outcomes"], reasons=r["reasons"]))
    if sum(causes.values()) != refs["binding"]:
        raise ValueError("unattributed no-slot refusal")
    shots = g["enemyGunfire"]["shotService"]
    host = next(s for s in statuses.values() if s["role"] == "host")
    def target(row):
        return tuple(row[k] for k in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId"))
    published = {(target(r),r["shot"],r["weapon"],r["targetPlayer"]) for r in host["enemyGunfire"]["events"]
                 if r["shot"] and r["event"] == "host-emitted"}
    for r in shots["rows"]:
        if (tuple(r["target"]),r["shot"],r["weapon"],r["targetPlayer"]) not in published:
            raise ValueError("guest service without corresponding host emission")
    return dict(total=refs["binding"], byCause=causes, occurrences=targets,
        otherRefusals={k:v for k,v in refs.items() if isinstance(v,int) and k!="binding"},
        shots=shots["rows"], serviceDrops=shots["dropped"], deathHistory=e["roster"]["deathHistory"],
        rosters={s["role"]:s["enemies"]["roster"]["dead"] for s in statuses.values()},
        appearance={k:e["spawnAppearance"]["native"].get(k) for k in ("humanApplied","humanRefused","humanSkipped","lastSpawn")})
