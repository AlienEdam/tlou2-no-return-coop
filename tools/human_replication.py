"""Human-only rows from two selected launches. All joins use the full signed occurrence."""
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
import hashlib
import math

import enemy_motion as motion


STATES = ("idle or patrol", "alert or search", "combat moving", "in cover", "shooting",
          "melee", "hit reaction", "death", "combat stationary", "unknown")
HUMAN_CLASSES = {0x2B9C020, 0x2BADD30}


def verify_selected(path, machine):
    receipts = [f["sha256"] for f in machine.get("files", []) if f.get("path") == path.name and f.get("sha256")]
    if len(receipts) != 1 or hashlib.sha256(path.read_bytes()).hexdigest() != receipts[0]:
        raise ValueError(f"selected status has no matching collector receipt: {path.name}")


def birth_evidence(statuses, target, number):
    def token(value):
        try:
            return number(value)
        except ValueError:
            return value
    direct, recipes, history = {}, defaultdict(set), {}
    for s in statuses.values():
        e = s.get("enemies", {})
        book = e.get("waveSpawnOrder", {})
        room = {k:book.get(k) for k in ("hostBoot", "guestBoot", "run", "encounter")}
        for r in book.get("history", []):
            if (key := target(r)) and r.get("archetype"):
                history[key] = token(r["archetype"])
        for r in book.get("records", []):
            cls = number(r.get("nativeClass"))
            if cls not in HUMAN_CLASSES | {0x2B9E658} or not r.get("archetype"):
                continue
            typed = cls in HUMAN_CLASSES
            key = target({**room, **r, "guestId":r.get("guestId") or r.get("acceptedClaimGuestId")})
            boots = tuple(number(room[k]) for k in ("hostBoot", "guestBoot"))
            if all(boots):
                recipes[boots, token(r["archetype"])].add(typed)
            if key and typed:
                direct[key] = "proven: occurrence native class"
        native = e.get("spawnAppearance", {}).get("native", {})
        for r in [*native.get("rows", []), native.get("lastSpawn") or {}]:
            ex, ac = r.get("expected") or {}, r.get("actual") or {}
            if (r.get("outcome") != "header_and_measured_rig_match" or ex.get("body") != ac.get("body")
                    or ac.get("body") not in ("human", "infected") or not ac.get("archetype")
                    or token(ex.get("archetype")) != token(ac["archetype"])):
                continue
            key = target(dict(r, hostBoot=r.get("hostBoot",native.get("hostBoot")),
                              guestBoot=r.get("joinBoot",native.get("joinBoot")),
                              hostId=ex.get("actorId"), guestId=ac.get("actorId")))
            if key:
                human = ac["body"] == "human"
                recipes[key[:2], token(ac["archetype"])].add(human)
                if human:
                    direct[key] = "proven: matched appearance and rig"
    for key, recipe in history.items():
        if recipes[key[:2], recipe] == {True}:
            direct.setdefault(key, "inferred: same archetype SID as a class-verified birth in this pairing")
    return direct


def angle(delta):
    return (delta + 180) % 360 - 180


class Reference(motion.HostDraws):
    def __init__(self, draws):
        super().__init__(draws, include_corpses=True)

    def facing(self, us):
        i = bisect_left(self.times, us)
        b = self.rows[i]
        if b.us == us:
            return b.yaw
        a = self.rows[i-1]
        if a.yaw is not None and b.yaw is not None:
            return a.yaw + angle(b.yaw-a.yaw) * (us-a.us)/(b.us-a.us)
        return None

    def missing(self, timing):
        if not self.rows:
            return "no peer observation for occurrence"
        if not timing:
            return "clock unavailable"
        us, error, period = timing
        left, right = bisect_right(self.times, us-error)-1, bisect_left(self.times, us+error)
        if 0 <= left <= right < len(self.rows):
            window = self.rows[left:right+1]
            if (all(d.segment == period and all(d.binding) and not d.visible for d in window)
                    and all(a.gen == b.gen and a.binding == b.binding and b.frame == a.frame+1 and 0 < b.us-a.us <= motion.MAX_DRAW_US
                            for a,b in zip(window, window[1:]))):
                return "peer recorded hidden"
        return "peer interval unmeasurable"


def inverse(clock):
    inverted = motion.SharedClock({})
    inverted.anchors = [(h,g,e,hp,gp) for g,h,e,gp,hp in clock.anchors]
    inverted.times = [a[0] for a in inverted.anchors]
    if any(b <= a for a,b in zip(inverted.times, inverted.times[1:])):
        return None
    return inverted


def state(d, prev, reference, behavior_names):
    if not d.alive:
        return "death"
    if not d.human_state:
        return "unknown"
    tick, behavior, move, flags, shooting = d.human_state
    if shooting:
        return "shooting"
    if not tick:
        return "unknown"
    if flags & 8:
        return "hit reaction"
    if flags & 16 and move:
        return "melee"
    if flags & 4:
        return "in cover"
    if behavior in behavior_names:
        return behavior_names[behavior]
    if flags & 2:
        if prev is None or not reference.continuous(prev, d):
            return "unknown"
        return "combat moving" if math.dist(prev.rig,d.rig) > .001 else "combat stationary"
    if flags & 32:  # An unresolved controller, contact or stale action cache cannot establish a quiet state.
        return "unknown"
    return "alert or search" if flags & 1 else "idle or patrol"


def empty():
    return dict(guestDraws=0, hostDraws=0, guestOnlyDraws=0, hostOnlyDraws=0, pairedDraws=0,
                position=[], yaw=[], pairedMs=0., over2Ms=0., over5Ms=0.,
                eligibleSteps=0, unsignedStepsOver1m=0, signedStepsOver1m=0, glideStarts=0)


def finisher_returns(status):
    windows = defaultdict(list)
    history = status.get("enemies", {}).get("playerMeleeHistory", [])
    releases = status.get("bystanderPairFrames", {}).get("finisherRelease", {}).get("rows", [])
    handbacks = status.get("bystanderPairFrames", {}).get("handbacks", [])
    for r in releases:
        matches = {tuple(h.get(k) for k in ("hostBoot","guestBoot","run","encounter","spawner","occurrence","hostId","guestId"))
                   for h in history if h.get("event")=="copy-end-received" and h.get("episode")==r.get("episode")
                   and h.get("wireSerial")==r.get("endWire")}
        if len(matches)==1 and r.get("placementSucceeded") and r.get("frame"):
            events = [h for h in handbacks if h.get("scope")==r.get("scope") and h.get("action")==r.get("episode")
                      and h.get("signedWire")==r.get("endWire")]
            start = [h["tick"] for h in events if h.get("event")=="started" and h.get("bodyGeneration")==r.get("generation")]
            end = [h["tick"] for h in events if h.get("event")=="complete"]
            if len(start)==len(end)==1 and start[0] <= end[0]:
                windows[matches.pop()].append((start[0],end[0]))
    return windows


def drift_class(draw, label, returns):
    if (draw.segment,draw.gen,draw.frame) in returns:
        return "after signed finisher"
    if label in ("death","melee","in cover"):
        return label
    if label in ("combat moving","idle or patrol","alert or search"):
        return "free movement candidate"
    return "other or unknown"


def motion_rows(cap, keys, sid, quantile, releases=None, positions=None):
    rows = {name:empty() for name in ("all", *STATES)}
    classes = {name:empty() for name in ("free movement candidate","in cover","melee","after signed finisher","death","other or unknown")}
    coverage, jumps, gaps = [], [], []
    reasons = {"host":Counter(), "guest":Counter()}
    behavior_names = {int(sid(n)):label for n,label in (
        ("npc-patrol","idle or patrol"), ("npc-search-move-to","alert or search"),
        ("npc-search-move-to-post","alert or search"), ("npc-shoot","shooting"))}
    clocks = {room:motion.SharedClock(exchanges) for room,exchanges in cap.clocks.items()
              if all(len(cap.sources[room][seat]) == 1 for seat in (True,False))}
    glides = defaultdict(list)
    for g in cap.glide_starts:
        glides[g["target"]].append(g)
    for key in sorted(keys):
        references = {host:Reference(motion.latest(cap.draws[key][host])) for host in (True,False)}
        def shown(draw):
            return positions.get((key,draw.segment,draw.gen,draw.frame),draw.rig) if positions is not None else draw.rig
        # The handback uses player-stream frames. Enemy draws use their own frames.
        # Bound guest draw uptime between its cached sample and the next distinct
        # sample on the same continuous binding. Ambiguous edges remain unclassified.
        windows = (releases or {}).get(key, [])
        returns = set()
        next_draw = upper = None
        for d in reversed(references[False].rows) if windows else ():
            tick = d.human_state[0] if d.human_state else 0
            if not next_draw or not references[False].continuous(d,next_draw) or not next_draw.human_state:
                upper = None
            elif next_draw.human_state[0] != tick:
                upper = next_draw.human_state[0]
            observed = (d.presentation or {}).get("drawTick")
            low = observed or tick
            # The archived recorder expires cached human samples after 250 ms.
            high = observed or (min(tick+250,upper) if upper else tick+250)
            if low and any(start <= low <= high <= end for start,end in windows):
                returns.add((d.segment,d.gen,d.frame))
            next_draw = d
        clock = clocks.get(key[:4]) if all(key[6:]) else None
        counts = Counter()
        steps = defaultdict(list)
        for e in cap.relocations[key]:
            if e["cause"] in ("signed birth","confirmed host teleport"):
                steps[e["segment"],e["generation"],e["frame"]].append(e)
        glide_states = {}
        for host, local in references.items():
            peer = references[not host]
            fit = inverse(clock) if clock and host else clock
            seat = "host" if host else "guest"
            prev = last_match = None
            for d in local.rows:
                name = state(d, prev, local, behavior_names)
                selected = (rows["all"], rows[name])
                if not host:
                    selected += (classes[drift_class(d, name, returns)],)

                timing = fit.host_time(d.us,d.segment) if fit else None
                drawn = local.visible(d)
                match = peer.at(*timing) if drawn and timing else None
                if drawn:
                    counts[seat] += 1
                    for row in selected:
                        row[seat+"Draws"] += 1
                    if not match:
                        why = peer.missing(timing)
                        reasons[seat][why] += 1
                        if why in ("no peer observation for occurrence", "peer recorded hidden"):
                            for row in selected:
                                row[seat+"OnlyDraws"] += 1
                if host:
                    prev = d
                    continue
                glide_states[d.segment,d.gen,d.frame] = name
                if match:
                    pos = math.dist(shown(d),match[0])
                    yaw = peer.facing(timing[0])
                    for row in selected:
                        row["pairedDraws"] += 1
                        row["position"].append(pos)
                        if d.yaw is not None and yaw is not None:
                            row["yaw"].append(abs(angle(d.yaw-yaw)))
                    if pos > 2 and (len(gaps)<3 or pos>gaps[-1]["gapM"]):
                        gaps.append(dict(target=key, frame=d.frame, guestUs=d.us, state=name, gapM=pos))
                        gaps.sort(key=lambda r:-r["gapM"])
                        del gaps[3:]
                if prev is not None and local.continuous(prev,d):
                    for row in selected:
                        row["eligibleSteps"] += 1
                    step = math.dist(shown(prev),shown(d))
                    if step > 1:
                        signed = bool(match and math.dist(shown(d),match[0]) <= .30 and any(
                            prev.us <= e["us"] <= d.us and math.dist(shown(d),e["target"]) <= .30
                            for frame in (prev.frame,d.frame) for e in steps.get((d.segment,d.gen,frame), [])))
                        for row in selected:
                            row["signedStepsOver1m" if signed else "unsignedStepsOver1m"] += 1
                        jumps.append(dict(target=key,frame=d.frame,state=name,metres=step,signed=signed))
                    if match and last_match and match[1:] == last_match[1:]:
                        dt = (d.us-prev.us)/1000
                        a = [v-h for v,h in zip(shown(prev),last_match[0])]
                        b = [v-h for v,h in zip(shown(d),match[0])]
                        for row in selected:
                            row["pairedMs"] += dt
                            for threshold in (2,5):
                                row[f"over{threshold}Ms"] += dt*sum(y-x for x,y in motion.outside(a,b,threshold))
                prev, last_match = d, match
        for g in glides[key]:
            label = glide_states.get((g["segment"],g["generation"],g["frame"]), "unknown")
            rows["all"]["glideStarts"] += 1
            rows[label]["glideStarts"] += 1
        coverage.append(dict(target=key, hostDraws=counts["host"], guestDraws=counts["guest"]))
    for r in (*rows.values(), *classes.values()):
        for field in ("position","yaw"):
            v = r.pop(field)
            r[field + ("M" if field=="position" else "Deg")] = dict(samples=len(v),p50=quantile(v,.5),
                                                                    p90=quantile(v,.9),max=max(v,default=None))
        if not r["pairedMs"]:
            r["over2Ms"] = r["over5Ms"] = None
        if not r["eligibleSteps"]:
            r["unsignedStepsOver1m"] = r["signedStepsOver1m"] = None
        if not cap.has_glide_journal or not (r["guestDraws"] or r["glideStarts"]):
            r["glideStarts"] = None
    return dict(rows=rows, **({"driftClasses":classes} if rows["all"]["pairedDraws"] else {}),
                coverage=coverage, unpairedReasons=reasons, steps=jumps,
                largestDrawGaps=gaps)


def combat(statuses, keys, target):
    shots = {s:Counter() for s in ("host","guest")}
    received_inferred = set()
    hit_rows, fallback = {}, defaultdict(set)
    totals, dispatches, corpses, limitations = {}, [], [], []
    for s in statuses.values():
        seat = s.get("role")
        if seat not in shots:
            continue
        gun = s.get("enemyGunfire", {})
        totals[seat] = dict(gun=gun.get("total"),gunRetained=len(gun.get("events",[])))
        if "byTarget" in gun:
            for r in gun["byTarget"]:
                if r["targetPlayer"] == 1 and tuple(r["target"]) in keys:
                    shots[seat].update(r["events"])
            if gun.get("uncounted"):
                limitations.append(f"{seat} gunfire counter overflow {gun['uncounted']}")
        else:
            for r in gun.get("events",[]):
                key = target(r)
                if key not in keys or r.get("targetPlayer") != 1:
                    continue
                shots[seat][r["event"]] += 1
                if seat=="guest" and r["event"] in ("guest-emitted","multiple-emissions","binding-retired",
                                                     "commit-without-emission","stock-unavailable","shot-expired"):
                    received_inferred.add((key,r["shot"]))
        hits = s.get("guestEnemyHits",{})
        if "relayByTarget" in hits:
            for r in hits["relayByTarget"]["rows"]:
                if tuple(r["target"]) not in keys or bool(r["host"]) != (seat=="host"):
                    continue
                hit_rows.setdefault((seat,r["attack"]),Counter()).update(r["events"])
            if hits["relayByTarget"].get("uncounted"):
                limitations.append(f"{seat} guest-hit counter overflow")
        else:
            for field in ("bulletHistory","weaponMeleeHistory","measuredHitHistory"):
                for r in hits.get(field,[]):
                    key = target(r)
                    if key not in keys or bool(r.get("host")) != (seat=="host") or not r.get("serial"):
                        continue
                    kind = {"bulletHistory":"shot","weaponMeleeHistory":"melee"}.get(field,r.get("attack"))
                    kind = "shot" if kind=="bullet" else kind
                    if kind not in ("shot","melee"):
                        continue
                    identity = (key,r["serial"])
                    result = r.get("result")
                    # A returned ACK or a host service receipt proves transmission; a local expiry alone cannot.
                    if seat=="guest" and result in ("applied","refused"):
                        fallback["guest",kind,"sent"].add(identity)
                    if seat=="host":
                        fallback[seat,kind,"received"].add(identity)
                        if result=="applied":
                            fallback[seat,kind,"applied"].add(identity)
                        elif result in ("refused","expired"):
                            reason = r.get("firstRefusal") or (r.get("dispatch") or {}).get("waitReason") or result
                            fallback[seat,kind,reason].add(identity)
        lethal = s.get("infectedLethalBlows",{}).get("dispatches",{})
        totals[seat].update(dispatches=lethal.get("total"),dispatchesRetained=len(lethal.get("rows", [])))
        for r in lethal.get("rows",[]):
            if target(r) in keys:
                dispatches.append(dict(seat=seat,target=target(r),tick=r.get("tick"),generation=r.get("generation"),
                    zeroHp=bool(r.get("zeroHp")),physical=bool(r.get("physical")),joint=r.get("joint"),
                    headshot=r.get("cause")==2,detail=r.get("detail"),cause=r.get("cause"),
                    hpBefore=r.get("hpBefore"),hpAfter=r.get("hpAfter")))
        for r in s.get("enemyDeathDraws",{}).get("rows", []):
            if target(r) in keys and r.get("generation") and r.get("draws") and r.get("renderedXYZQuat"):
                corpses.append(dict(seat=seat,target=target(r),generation=r["generation"],firstTick=r.get("firstTick"),
                                    draws=r["draws"],clip=r.get("clip") or None))
    for (seat,kind,stage),ids in fallback.items():
        hit_rows.setdefault((seat,kind),Counter())[stage] = len(ids)
    host, guest = shots["host"], shots["guest"]
    roles = {s.get("role"):s for s in statuses.values()}
    gun_tables = {seat:roles.get(seat,{}).get("enemyGunfire",{}) for seat in ("host","guest")}
    available = {seat:"byTarget" in g or "events" in g for seat,g in gun_tables.items()}
    current = "byTarget" in gun_tables["guest"]
    hits = {}
    for kind in ("shot","melee"):
        h,g = hit_rows.get(("host",kind),{}),hit_rows.get(("guest",kind),{})
        full = all("relayByTarget" in roles.get(seat,{}).get("guestEnemyHits",{}) for seat in ("host","guest"))
        hits[kind] = dict(sent=g.get("sent",0 if full else None),received=h.get("received",0 if full else None),
                          applied=h.get("applied",0 if full else None),
                          refusedByReason={k:v for k,v in h.items() if k not in ("received","applied")},
                          population="occurrence counters" if full else "retained receipts, lower bounds")
    fired = sum(host[k] for k in ("host-emitted","host-unpublished","host-fired-without-relay"))
    service = gun_tables["guest"].get("shotService")
    evidence = {}
    if service is not None:
        evidence["shotService"] = [row for row in service["rows"] if tuple(row["target"]) in keys and row["targetPlayer"] == 1]
        evidence["serviceRowsDroppedAllTargets"] = service["dropped"]
    return dict(hostShotsAtGuest=dict(**evidence, fired=fired if available["host"] else None,
                received=guest["guest-received"] if current else None,
                receivedLowerBound=len(received_inferred) if available["guest"] and not current else None,
                presented=guest["guest-emitted"]+guest["multiple-emissions"] if available["guest"] else None,
                impactApplied=guest["projectile-hp-applied"] if current else None,
                rangedNoticeHpApplied=guest["ranged-notice-hp-applied"] if current else None,
                outcomes=shots,impactUnit="physical HP-decreasing contacts; projectile and ranged-notice serials are independent"),
                guestHits=hits, dispatches=dispatches, corpsePresentations=corpses, journalPopulation=totals, limitations=limitations)


def score(cap, statuses, births, target, sid, quantile):
    keys = {key for key in births.human_evidence if births.get(key)=="human"}
    if not keys:
        return None
    guest = next((s for s in statuses.values() if s.get("role")=="guest"),{})
    result = motion_rows(cap, keys, sid, quantile, finisher_returns(guest))
    result.update(identity=[dict(target=k,basis=births.human_evidence[k]) for k in sorted(keys)],
                  processes={k:[s.get("processId"),s.get("processCreationFiletime")] for k,s in statuses.items()},
                  combat=combat(statuses,keys,target), issues=cap.issues)
    journal = guest.get("enemyMotion",{})
    result["writerCalls"] = journal.get("writerCalls",{}).get("byArchetype",{}).get("human")
    corrections = guest.get("enemies",{}).get("motionCorrections",{}).get("byArchetype",{}).get("human",{})
    result["guestMotionCounters"] = corrections
    if "glides" in corrections:
        result["rows"]["all"]["glideStarts"] = max(corrections["glides"],result["rows"]["all"]["glideStarts"] or 0)
    placement = []
    for r in journal.get("relocations",[]):
        key = (*r["room"],r["spawner"],r["occurrence"],r["hostId"],r["guestId"])
        if key in keys and r.get("cause")=="signed birth":
            placement.append(dict(target=key,frame=r["frame"],generation=r["generation"],
                                  beforeM=r.get("bodyGapBeforeM"),afterM=r.get("bodyGapAfterM")))
    if any(d.presentation is not None for key in keys for side in cap.draws[key].values() for d in side):
        from human_presentation import score as presentation_score
        result["defaultPresentation"] = presentation_score(cap, keys, statuses)
    result["signedBirthBodyGaps"] = sorted(placement,key=lambda r:-r["beforeM"])
    return result


def markdown(result):
    def fmt(v):
        return "—" if v is None else f"{v:.3f}" if isinstance(v,float) else str(v)
    out = ["", "## Human enemies", "",
           "Proven measurements use completed visible rigs, full occurrence identity and bracketed peer clocks. "
           "Time and steps use the ending guest state. Host-only draws use the host state. "
           "One-seat coverage counts absent occurrence streams or explicitly hidden peer frames. Other unmatched draws are recorded separately.",
           "State names inferred from AI behavior, awareness or movement carry the last local script sample for up to 250 ms. "
           "Shooting can also be observed on the emission frame. A dash means the journal could not establish a value.", "",
           "| State | Host / guest draws | Host / guest only | Paired draws | Position p50 / p90 (m) | Yaw p50 / p90 (°) | Paired s | >2 m s | >5 m s | Unsigned >1 m | Glides |",
           "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for name,r in result["rows"].items():
        pair=lambda a,b: f"{fmt(a)} / {fmt(b)}"
        cells=[name,pair(r["hostDraws"],r["guestDraws"]),pair(r["hostOnlyDraws"],r["guestOnlyDraws"]),
               r["pairedDraws"],pair(r["positionM"]["p50"],r["positionM"]["p90"]),pair(r["yawDeg"]["p50"],r["yawDeg"]["p90"]),
               r["pairedMs"]/1000,*[None if r[f"over{t}Ms"] is None else r[f"over{t}Ms"]/1000 for t in (2,5)],
               r["unsignedStepsOver1m"],r["glideStarts"]]
        out.append("| "+" | ".join(map(fmt,cells))+" |")
    if "driftClasses" in result:
        out.extend(["", "### Human position gap by activity", "",
                    "| Guest activity | Paired s | p50 / p90 m | >2 m s | >5 m s | Unsigned steps >1 m |",
                    "|---|---:|---:|---:|---:|---:|"])
        for label, r in result["driftClasses"].items():
            p = r["positionM"]
            times = [None if r[k] is None else r[k]/1000 for k in ("over2Ms","over5Ms")]
            out.append("| " + " | ".join(map(fmt, [label,r["pairedMs"]/1000,pair(p["p50"],p["p90"]),*times,r["unsignedStepsOver1m"]])) + " |")
        out.append("After signed finisher covers the identified victim during the displayed player’s measured END blend.")
    writers=result["writerCalls"]
    if writers is None:
        out.extend(["", "The guest did not record human writer dispositions."])
    else:
        dispositions=defaultdict(Counter)
        for record in writers.get("occurrences",[]):
            for reason,counts in record["dispositions"].items():
                dispositions[reason].update(counts)
        out.extend(["", "| Guest writer disposition | Calls | Readbacks changed >1 mm |", "|---|---:|---:|"])
        for reason,counts in sorted(dispositions.items()):
            out.append(f"| {reason} | {counts['calls']} | {counts['changedOver1mm']} |")
        out.append(f"Writer observations dropped {writers.get('dropped',0)}.")
    c=result["combat"]
    gun=c["hostShotsAtGuest"]
    out.extend(["",f"Host human shots aimed at the guest, fired {fmt(gun['fired'])}, received {fmt(gun['received'])}, "
                f"presented {fmt(gun['presented'])}, physical projectile impacts with a measured HP drop {fmt(gun['impactApplied'])}."])
    if gun["receivedLowerBound"] is not None:
        out.append(f"At least {gun['receivedLowerBound']} distinct shots reached guest processing in the retained records.")
    for attack,r in c["guestHits"].items():
        reasons=", ".join(f"{k} ({v})" for k,v in r["refusedByReason"].items()) or "none observed"
        out.append(f"Guest {attack} ({r['population']}), sent {fmt(r['sent'])}, host received {fmt(r['received'])}, "
                   f"applied {fmt(r['applied'])}, refusals {reasons}.")
    zero=[r for r in c["dispatches"] if r["zeroHp"]]
    out.append(f"Retained dispatches {len(c['dispatches'])}, zero-HP readbacks {len(zero)}, "
               f"zero-HP headshot rows {sum(r['headshot'] for r in zero)}, retained completed corpse records {len(c['corpsePresentations'])}.")
    if "defaultPresentation" in result:
        out.extend(["", "### Completed human presentation", "",
                    "| Occurrence | Guest matching / different / native / missing / unavailable | Paired source matching / different / unavailable | Matched setter, matrix and draw |",
                    "|---|---:|---:|---:|"])
        for item in result["defaultPresentation"]["occurrences"]:
            if "historicalEvidence" in item:
                target=item["target"]
                out.append(f"| {target[2]}.{target[3]} / {target[4]}.{target[5]} | final clip unknown | unavailable | 0 |")
                continue
            a=item["evaluated"]["guest"];j=item["pairedSource"]
            counts=" / ".join(str(a[k]) for k in ("matching","different","native-owned","unresolved required layer","unavailable"))
            joined=" / ".join(str(j.get(k,0)) for k in ("matching","different","unavailable"))
            target=item["target"]
            out.append(f"| {target[2]}.{target[3]} / {target[4]}.{target[5]} | {counts} | {joined} | {item['root'].get('allThree',0)} |")
    if "defaultPresentation" in result:
        stance, anchors, jobs = Counter(), Counter(), Counter()
        for item in result["defaultPresentation"]["occurrences"]:
            stance.update(item.get("coverStance", {}))
            anchors.update(item.get("cover", {}))
            jobs.update(item.get("hostCoverGuestJobs", {}))
        if stance:
            out.extend(["", "### Cover on matched human draws", "",
                        "| Guest stance during host cover | Draws |", "|---|---:|"])
            for value in ("in", "out", "unknown"):
                out.append(f"| {value} | {stance[f'host in, guest {value}']} |")
            out.append(f"Matching anchor and facing on both seats: {anchors['matching anchor and facing']} draws.")
            out.append("Guest animation during host cover: " + ", ".join(f"{v} {k}" for k,v in sorted(jobs.items())) + ".")
        postures = [item for item in result["defaultPresentation"]["occurrences"] if item.get("coverPosture")]
        if postures:
            out.extend(["", "| Occurrence | Paired torso / host-cover draws | Larger joint error p90 (m) | Guest minus host neck height, median (m) |",
                        "|---|---:|---:|---:|"])
            for item in postures:
                p = item["coverPosture"]
                out.append(f"| {item['target'][4]}.{item['target'][5]} | {p['draws']} / {p['comparableCoverDraws']} | "
                           f"{fmt(p['maxJointErrorP90M'])} | {fmt(p['guestMinusHostNeckHeightMedianM'])} |")
    return out
