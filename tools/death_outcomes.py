"""Compare peer deaths and witnessed stock effects on the two process-matched seats."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[0]))
import recording_names
from collections import Counter, defaultdict
import json

import enemy_motion


def roster(status):
    return status.get("enemies", {}).get("roster", {})


def read_motion(folder, seats, statuses):
    capture = enemy_motion.Capture()
    path = folder / "manifest.json"
    machines = json.loads(path.read_bytes()).get("machines", {}) if path.exists() else {}
    for seat, status in statuses.items():
        pid, birth = status.get("processId"), status.get("processCreationFiletime")
        if not pid or not birth or status.get("role") not in ("host", "guest"):
            continue
        name = seats[seat]
        member = recording_names.recorded(folder / name / f"NoReturnCoop.enemy-motion.{pid}.{birth}.jsonl")
        if not member.is_file():
            continue
        receipts = [f["sha256"] for f in machines.get(name, {}).get("files", [])
                    if isinstance(f, dict) and f.get("path") == member.name and f.get("sha256")]
        if path.exists() and len(receipts) != 1:
            capture.issues.append(f"{name}/{member.name} has no unique collector receipt")
            continue
        capture.read(member, (name, pid, birth), status["role"] == "host", receipts[0] if receipts else None)
    return capture


def indexed(rows, target):
    result = defaultdict(list)
    for row in rows:
        key = target(row)
        if key:
            result[key].append(row)
    return result


def side(status, target):
    book = roster(status)
    dispatch = status.get("infectedLethalBlows", {}).get("dispatches", {})
    # Host pages carry no guest actor ID. Only the other seat can supply that binding.
    pages = indexed(book.get("hostDeathPages", {}).get("rows", []),
                    lambda r: (target(dict(r, guestId=1)) or ())[:-1])
    return dict(hostPages=pages, events=indexed(book.get("deathHistory", []), target),
                settlements=indexed(book.get("deathSettlements", {}).get("rows", []), target),
                draws=indexed(status.get("enemyDeathDraws", {}).get("rows", []), target),
                blows=indexed(dispatch.get("rows", []), target),
                fullDispatch=dispatch.get("total") == len(dispatch.get("rows", [])),
                notices=indexed(book.get("guestDeathNotices", []), target),
                incomingHits=indexed(status.get("guestEnemyHits", {}).get("hostWoundHistory", []), target))


def specimen(data, key, actor, verified_pose):
    events = data["events"][key]
    deaths = [e for e in events if e["event"] == "dead"]
    rows = data["draws"][key]
    first = None
    if len(deaths) == 1:
        died = deaths[0]["tick"]
        gen = deaths[0].get("victimGeneration")
        candidates = [r for r in rows if verified_pose(r, actor) and r.get("draws", 0) > 0
                      and died <= r["firstTick"] <= r["lastTick"] and
                      (r["generation"] == gen if gen else
                       0 < r.get("precedingLiveTick", 0) <= died <= r["firstTick"] <= r["precedingLiveTick"] + 150)]
        first = min(candidates, key=lambda r: r["firstTick"], default=None)
    blows = data["blows"][key]
    return dict(nativeDeathTicks=[e["tick"] for e in deaths],
                physicalKills=[r for r in blows if r.get("physical") and r.get("hpBefore", 0) > 0 and r.get("hpAfter") == 0],
                mirrorBlows=[r for r in blows if r.get("physical") == 0], fullDispatch=data["fullDispatch"],
                firstCorpse=first, events=events, settlements=data["settlements"][key],
                hostDeathPages=[r for r in data["hostPages"][key[:-1]] if r.get("guestId") in (None,0,key[-1])],
                guestNotices=data["notices"][key],
                hostTerminalHits=[r for r in data["incomingHits"][key] if r.get("hostBeforeHp",0)>0 and
                                  r.get("hostAfterHp")==0 and r.get("receiverService",{}).get("receivedTick")])


def guest_kill_outcome(key, guest, host, host_blows, limit):
    result = dict(passed=None, guestCorpse=bool(guest["firstCorpse"]), hostCorpse=bool(host["firstCorpse"]))
    if len(guest["nativeDeathTicks"]) != 1 or len(guest["physicalKills"]) != 1:
        return result
    if len(host["nativeDeathTicks"]) == 1:
        return dict(result, passed=True, basis="both native deaths")
    if host["nativeDeathTicks"]:
        return result
    notices = [n for n in host["guestNotices"] if n.get("bulletSerial") and n.get("received") and n.get("firstTick")]
    if len(notices) != 1:
        return result
    notice, = notices
    bound = notice.get("first") or {}
    gen = bound.get("observedGeneration")
    if not (bound.get("authority") and bound.get("bound") and gen and gen == bound.get("registeredGeneration")
            and bound.get("registeredHostId") == key[-2] and bound.get("boundGuestId") == key[-1]):
        return result
    # Both timestamps are native host uptime. A missing death or a stale roster HP field cannot prove survival.
    living = [r for r in host_blows if r.get("generation") == gen and r.get("returned") and (r.get("hpBefore") or 0) > 0
              and (r.get("hpAfter") or 0) > 0 and r.get("tick",0) > notice["firstTick"] + limit]
    if living:
        last = max(living, key=lambda r:r["tick"])
        result.update(passed=False, basis="host native HP after guest death notice", shot=notice["bulletSerial"],
                      generation=gen, hp=last["hpAfter"], hostTick=last["tick"],
                      msAfterNotice=last["tick"] - notice["firstTick"])
    return result


def draw_us(clocks, seat, status, room, tick):
    stamp = clocks.from_tick(seat, room, tick) if tick else None
    if not stamp:
        return None
    trace, qpc = stamp
    if (trace.pid, trace.birth) != (status.get("processId"), status.get("processCreationFiletime")):
        return None
    return qpc * 1_000_000 / trace.freq


def compare_draws(key, host, guest, captures, clock, clocks, roles, statuses, limit):
    result = dict(lastGuestLive=None, guestLiveBeyondLimit=0, visibleDelayMs=None, passed=None)
    hs, gs = roles["host"], roles["guest"]
    hc, gc = host["firstCorpse"], guest["firstCorpse"]
    gens = {e["victimGeneration"] for e in guest["events"] if e.get("victimGeneration")}
    if gc:
        gens.add(gc["generation"])
    if not gens and guest["hostTerminalHits"]:
        # A signed terminal contact and a single uninterrupted actor identity
        # in this launch can identify a still-living victim without a corpse row.
        bindings = {(d.gen,d.binding[1]) for d in captures[False] if d.drawn() and d.binding[1]}
        if len(bindings) == 1:
            gens.add(next(iter(bindings))[0])
    if len(gens) != 1:
        return result
    draws = [d for d in captures[False] if d.gen in gens and d.drawn()]
    # The signed notice is already on this PC. Its local monotonic clock can still
    # prove a long living draw when the later cross-seat clock bracket is missing.
    notices = [r["noticeTick"] for r in guest["settlements"] if r.get("noticeTick")]
    if not notices:
        notices = [tick for e in guest["events"] for tick in e.get("hostDeathQueueTicks", [])]
    notice_us = draw_us(clocks, gs, statuses[gs], key[:4], min(notices)) if notices else None
    if notice_us is not None and draws:
        last = max(draws, key=lambda d:d.us)
        if last.us >= notice_us:
            result["lastLiveAfterLocalNoticeMs"] = round((last.us - notice_us)/1000, 3)
            result["lastLiveAfterLocalNoticeFrame"] = last.frame
    hits = guest["hostTerminalHits"]
    if hits and draws:
        first_hit = min(r["receiverService"]["receivedTick"] for r in hits)
        hit_us = draw_us(clocks, gs, statuses[gs], key[:4], first_hit)
        last = max(draws, key=lambda d:d.us)
        if hit_us is not None and last.us >= hit_us:
            result["lastLiveAfterHostHitMs"] = round((last.us-hit_us)/1000,3)
            result["lastLiveAfterHostHitFrame"] = last.frame
    if result.get("lastLiveAfterLocalNoticeMs", 0)-16 > limit:
        result["passed"] = False
    if not hc or not clock:
        return result
    hu = draw_us(clocks, hs, statuses[hs], key[:4], hc["firstTick"])
    if hu is None:
        return result
    # Clock segments and generations must belong to these exact process launches.
    host_draws = [d for d in captures[True] if d.gen == hc["generation"]]
    host_segments = {d.segment for d in host_draws if abs(d.us-hu) <= 150_000}
    if len(host_segments) != 1:
        return result
    def measured(us, segment):
        timing = clock.host_time(us, segment)
        if not timing or timing[2] not in host_segments:
            return None
        delta = (timing[0]-hu)/1000
        # Two local uptime-to-QPC conversions, each quantized to a Windows tick.
        error = 32 + timing[1]/1000
        return dict(ms=round(delta, 3), uncertaintyMs=round(error, 3))
    for d in draws:
        delay = measured(d.us, d.segment)
        if delay and delay["ms"]-delay["uncertaintyMs"] > 0:
            if not result["lastGuestLive"] or d.us > result["lastGuestLive"]["us"]:
                result["lastGuestLive"] = dict(**delay, us=d.us, frame=d.frame, generation=d.gen, rig=d.rig)
            if delay["ms"]-delay["uncertaintyMs"] > limit:
                result["guestLiveBeyondLimit"] += 1
    if gc:
        gu = draw_us(clocks, gs, statuses[gs], key[:4], gc["firstTick"])
        if gu is not None:
            periods = {d.segment for d in draws if abs(d.us-gu) <= 150_000}
            if len(periods) == 1:
                result["visibleDelayMs"] = measured(gu, next(iter(periods)))
    delta = result["visibleDelayMs"]
    if result["passed"] is False or result["guestLiveBeyondLimit"] or (delta and delta["ms"]-delta["uncertaintyMs"] > limit):
        result["passed"] = False
    elif delta and delta["ms"]+delta["uncertaintyMs"] <= limit:
        result["passed"] = True
    return result


def effects(owner, observer, target):
    """Join a physical output to the actual observer resource, generation and native return."""
    physical, remote = owner.get("enemyWoundEffects", {}), observer.get("enemyWoundEffects", {})
    host = owner.get("role") == "host"
    def history(wire):
        return indexed((dict(x, hostId=x.get("hostEnemy"), guestId=x.get("guestEnemy"))
                        for x in wire.get("history", []) if x.get("hostShot") == host), target)
    local_rows, remote_rows = history(physical), history(remote)
    visual_owner, visual_peer = (history(status.get("hitVisuals", {})) for status in (owner, observer))
    counts = {}
    for bucket in ("lethal", "nonlethal", "unknown"):
        counts[bucket] = dict(contacts=0, blood=Counter(), injury=Counter())
    trace = owner.get("gunshotTrace", {})
    by_id = defaultdict(list)
    for ev in trace.get("events", []):
        by_id[ev.get("id")].append(ev)
    details = []
    for hit in trace.get("contacts", []):
        key = target(hit)
        if not key or bool(hit.get("hostOrigin")) != host:
            continue
        before, after = hit.get("beforeHp"), hit.get("afterHp")
        bucket = "unknown" if before is None or after is None or before <= 0 else "lethal" if after == 0 else "nonlethal"
        counts[bucket]["contacts"] += 1
        contact = dict(target=key, id=hit["id"], hitSerial=hit.get("hitSerial"), tick=hit["tick"],
                       beforeHp=before, afterHp=after, bucket=bucket, outputs=[],
                       stages=[e["stage"] for e in by_id[hit["id"]]])
        measured = [r for r in visual_owner[key] if r.get("damageSerial") == hit.get("hitSerial")
                    and r.get("ownerGeneration") == hit.get("generation") and r["stage"] in ("captured", "requested")]
        for part in measured:
            def matches(r):
                return all(r.get(k) == part.get(k) for k in ("damageSerial", "ownerGeneration", "planHash", "componentHash", "ordinal", "child"))
            received = [r for r in visual_peer[key] if matches(r)]
            shown = [r for r in received if r["stage"] == "presented" and r.get("localGeneration")]
            sent = any(r["stage"] == "sent" and matches(r) for r in visual_owner[key])
            kind = part["componentKind"]
            totals = counts[bucket]["blood" if kind in (1, 2, 5, 6) else "injury"]
            totals[part["stage"]] += 1
            totals["sent"] += int(sent)
            totals["received"] += int(any(r["stage"] == "received" for r in received))
            totals["presented"] += len(shown)
            contact["outputs"].append(dict(kind=kind, origin=part["stage"], family=part["family"], ordinal=part["ordinal"],
                                           componentHash=part["componentHash"], sent=sent, presented=len(shown),
                                           observerHp=[[r["hpBefore"], r["hpAfter"]] for r in shown],
                                           refusals=[r["reason"] for r in received if r["stage"] == "refused"]))
        for e in by_id[hit["id"]]:
            if e["stage"] not in ("native blood emitter", "native world stamp", "native injury applied"):
                continue
            kind = int(e["stage"] != "native injury applied")
            serial = e.get("effectSerial", 0)
            n = counts[bucket]["blood" if kind else "injury"]
            n["captured"] += 1
            def same(x):
                return serial and x["serial"] == serial and x["kind"] == kind
            queued = [x for x in local_rows[key] if same(x) and x["stage"] == "queued" and
                      x.get("effect") == e.get("effect") and x.get("localGeneration") == hit.get("generation")]
            observed = dict(serial=serial, kind=kind, queued=bool(queued))
            if len(queued) == 1:
                receipt = queued[0]
                signed = [x for x in remote_rows[key] if same(x) and x.get("hash") == receipt.get("hash")]
                delivered = any(x["stage"] == "received" for x in signed)
                # A matching remote receipt proves a send even on older builds without first-send rows.
                sent = delivered or any(same(x) and x["stage"] == "first send" and x.get("hash") == receipt.get("hash")
                                        for x in local_rows[key])
                shown = [x for x in signed if x["stage"] == "presented" and x.get("localGeneration") and
                         x.get("effect") == receipt.get("effect")]
                acknowledged = any(same(x) and x["stage"] == "acknowledged" and x.get("hash") == receipt.get("hash")
                                   for x in local_rows[key])
                observed.update(sent=sent, received=delivered, presented=len(shown), acknowledged=acknowledged,
                                receivedTick=next((x["at"] for x in signed if x["stage"] == "received"), None))
                for label, value in (("sent", sent), ("received", delivered), ("presented", len(shown)), ("acknowledged", acknowledged)):
                    n[label] += int(value)
                if len(shown) == 1:
                    x = shown[0]
                    observed.update(presentedTick=x["at"], life=x.get("reason"), nativeResult=x.get("nativeResult"))
                    n[x.get("reason") or "HP unavailable"] += 1
                    n[x.get("nativeResult") or "native match unmeasured"] += 1
            contact["outputs"].append(observed)
        details.append(contact)
    return dict(byContact=counts, contacts=details,
                overwrittenContacts=trace.get("overwrittenContacts"), overwrittenEvents=trace.get("overwrittenEvents"),
                ownerTotals={k:physical.get(k) for k in ("blood","injury")},
                observerTotals={k:remote.get(k) for k in ("blood","injury")},
                nativeBloodMatches=observer.get("enemyWoundBlood", {}).get("nativeMatches"),
                nativeWoundMatches=observer.get("enemyWoundNative", {}).get("alreadyVerified"))


def score(folder, seats, statuses, clocks, target, verified_pose, limit, capture=None):
    roles = {s.get("role"):seat for seat,s in statuses.items()}
    result = dict(limitMs=limit, occurrences=[], effects={}, issues=[])
    if "host" not in roles or "guest" not in roles:
        result["issues"].append("Missing paired seat")
        return result
    cap = capture if capture is not None else read_motion(folder, seats, statuses)
    result["issues"] = cap.issues
    shared = {room:enemy_motion.SharedClock(exchanges) for room,exchanges in cap.clocks.items()}
    states = {role:side(statuses[roles[role]], target) for role in ("host","guest")}
    keys = set(states["host"]["events"]) | set(states["guest"]["events"]) | set(states["guest"]["settlements"])
    for key in sorted(keys):
        h = specimen(states["host"], key, key[-2], verified_pose)
        g = specimen(states["guest"], key, key[-1], verified_pose)
        if not h["nativeDeathTicks"] and not g["nativeDeathTicks"] and not g["settlements"]:
            continue
        killers = [seat for seat,s in (("host",h),("guest",g)) if s["physicalKills"]]
        source = killers[0] if len(killers) == 1 else "unresolved"
        timing = compare_draws(key,h,g,cap.draws[key],shared.get(key[:4]),clocks,roles,statuses,limit)
        occurrence = dict(target=key, physicalKiller=source, host=h, guest=g, timing=timing)
        if source == "guest":
            occurrence["guestKillOutcome"] = guest_kill_outcome(key, g, h, states["host"]["blows"][key], limit)
        result["occurrences"].append(occurrence)
    for a,b in (("host","guest"),("guest","host")):
        result["effects"][a+"To"+b.title()] = effects(statuses[roles[a]],statuses[roles[b]],target)
    return result


def markdown(result):
    out = ["", "## Peer death presentation", "",
           "| Run / encounter | Host actor | Host death to guest draw (ms) | Last living guest draw after host death (ms) | Last living draw after received lethal hit (ms) | Four-second limit |",
           "|---|---:|---:|---:|---:|---|"]
    for row in result["occurrences"]:
        if row["physicalKiller"] == "guest" and row["timing"]["passed"] is not False:
            continue
        k, timing = row["target"], row["timing"]
        def display(m):
            return f"{m['ms']:.0f} +/- {m['uncertaintyMs']:.0f}" if m else "unmeasured"
        local = timing.get("lastLiveAfterHostHitMs")
        verdict = {None:"unmeasured", True:"pass", False:"fail"}[timing["passed"]]
        out.append(f"| {k[2]} / {k[3]} | {k[-2]} | {display(timing['visibleDelayMs'])} | {display(timing['lastGuestLive'])} | {local if local is not None else 'unmeasured'} | {verdict} |")
    for row in result["occurrences"]:
        outcome = row.get("guestKillOutcome", {})
        if outcome.get("passed") is False:
            key = row["target"]
            out.append(f"\nGuest shot {outcome['shot']} killed spawner {key[4]}, occurrence {key[5]} "
                       f"(run {key[2]}, encounter {key[3]}). The host still measured {outcome['hp']} HP "
                       f"{outcome['msAfterNotice'] / 1000:.3f} s after receiving the guest's death notice.")
    out.extend(["", "| Physical shooter | Contact | Hits | Blood captured / sent / presented | Injury captured / sent / presented |",
                "|---|---|---:|---:|---:|"])
    for direction, rows in result["effects"].items():
        for bucket, c in rows["byContact"].items():
            def chain(kind):
                chain = " / ".join(str(c[kind].get(k, 0)) for k in ("captured","sent","presented"))
                return chain + (f" ({c[kind]['requested']} synthesized)" if c[kind].get("requested") else "")
            out.append(f"| {direction} | {bucket} | {c['contacts']} | {chain('blood')} | {chain('injury')} |")
    return out
