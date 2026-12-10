"""Join a closed run's human controller spans, signed stages, stock participants and physical contacts."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re

from human_melee_actions import save
from replication_scorecard import sid, target


def move_names(twelve_weeks):
    src = Path(__file__).resolve().parents[2] / "src"
    names = {}
    for folder in (src, src / "lib/method6/enemy", twelve_weeks / "tools/ext"):
        for path in folder.iterdir():
            if path.suffix not in {".hpp", ".inl", ".cpp", ".h", ".c"} or path.stat().st_size > 1_000_000:
                continue
            with path.open(encoding="utf-8-sig", errors="replace") as f:
                for line in f:
                    for name in re.findall(r"\b[a-z0-9_]+(?:-[a-z0-9_]+)+\b", line):
                        value = int(sid(name))
                        if names.setdefault(value, name) != name:
                            raise ValueError("ambiguous move spelling")
    return names


def merged(ranges):
    result = []
    for lo, hi in sorted(ranges):
        if not result or lo > result[-1][1]:
            result.append([lo, hi])
        else:
            result[-1][1] = max(hi, result[-1][1])
    return result


def overlap(a, b):
    return sum(max(0., min(y, v) - max(x, u)) for x, y in a for u, v in b)


def role_commits(actions, motion):
    commits = []
    for seat, data in actions["stockRoles"].items():
        players = {(s, h, g): ("physical" if ph else "copy") for s, h, g, ph in data["players"]}
        host = actions["roles"][seat] == "host"
        people = {"physical": "P1" if host else "P2", "copy": "P2 copy" if host else "P1 copy"}
        lives = defaultdict(set)
        for life in motion["lives"]:
            key = tuple(life["target"])
            if not all(key[6:]):
                continue
            for handle, gen, _, _ in life["seats"][seat]["handles"]:
                lives[key[:4], handle, gen].add(key)
        for c in data["accepted"]:
            room = tuple(c["room"] or ())
            roles, npcs = [], []
            for h, g in (c["attacker"], c["defender"]):
                actor = lives[room, h, g]
                if len(actor) == 1:
                    npcs.extend(actor)
                    roles.append("human")
                else:
                    player = players.get((c["scope"], h, g))
                    roles.append(people[player] if player else "unresolved" if h else "empty")
            wires = []
            for e in actions["episodes"]:
                for stage in e["seats"].get(seat, {}).get("binary", []):
                    if c["call"] in stage["commitCalls"]:
                        wires.append([e["owner"], e["episode"], stage["wire"], stage["move"]])
            commits.append(dict(seat=seat, target=npcs[0] if len(npcs) == 1 else None,
                                roles=roles, move=c["move"], call=c["call"], us=c["us"], wires=wires))
    return commits


def analyze(actions, motion):
    rows = []
    events = []
    episodes = []
    commits = role_commits(actions, motion)
    guest, = [s for s, role in actions["roles"].items() if role == "guest"]
    windows = defaultdict(list)
    role_hits = defaultdict(list)
    for seat, damage in actions["damage"].items():
        projectiles = {(target(r), r["physicalContact"]) for r in damage["projectiles"]}
        for hit in damage["playerHits"]:
            key = target(hit)
            confirmed = (key, hit["hit"]) in projectiles
            role_hits[seat, key].append(dict(id=hit["hit"], subject=hit["subject"], tick=hit["beginTick"],
                                              projectile=confirmed, hp=[hit.get("hpBefore"), hit.get("hpAfter")]))
    for e in actions["episodes"]:
        key = tuple(e["target"])
        owner = e["owner"]
        observer, = set(actions["roles"]) - {owner}
        src, obs = (e["seats"][s] for s in (owner, observer))
        def signature(z):
            return (z["wire"], z["phase"], z["root"], z["previous"], z["ended"], z["move"])
        a, b = ([signature(z) for z in v["binary"]] for v in (src, obs))
        if len(a) != len(set(a)) or len(b) != len(set(b)) or set(a) != set(b):
            raise ValueError("ambiguous, missing or unequal signed stage on the two seats")
        for seat, v in e["seats"].items():
            first = [z["us"] for z in v["binary"] if not z["ended"] and z["phase"] == 0]
            end = [z["us"] for z in v["binary"] if z["ended"]]
            if len(first) != 1 or len(end) != 1 or end[0] < first[0]:
                raise ValueError("signed window lacks one local QPC opening and END")
            windows[seat, key].append((first[0], end[0], owner, e["episode"]))
        events_seen = sorted({h for st in obs["stages"] for h in st["history"]})
        episodes.append(dict(target=key, owner=owner, observer=observer, episode=e["episode"],
                             first=src["stages"][0]["move"], moves=[s["move"] for s in src["stages"]],
                             observerHistory=events_seen, nativeStarts=obs["nativeStarts"]))
    overlap_us = Counter()
    for life in motion["lives"]:
        key = tuple(life["target"])
        for seat, local in life["seats"].items():
            seat_windows = windows[seat, key]
            offset_lo, offset_hi = actions["stockRoles"][seat]["tickToQpcUs"]
            # Tick-count-only records can sit anywhere within one coarse Windows tick.
            # Expand the measured anchor offsets at both ends; boundary witnesses stay unassigned.
            offset_lo -= 16000
            offset_hi += 16000
            for sp in local["spans"]:
                lo, hi = sp["firstUs"], sp["lastUs"]
                over = sp["over2Intervals"]
                if seat == guest:
                    over_in_windows = overlap(over, merged([(a, b) for a, b, _, _ in seat_windows]))
                    overlap_us["signedWindow"] += over_in_windows
                    for who in actions["roles"]:
                        overlap_us[who] += overlap(over, merged([(a, b) for a, b, owner, _ in seat_windows if owner == who]))
                prior = sp["priorSampleTick"]
                earliest = prior * 1000 + offset_hi if prior else lo
                order = [c for c in commits if c["target"] == key and c["seat"] == seat and c["move"] == sp["move"]
                         and c["us"] >= earliest and c["us"] <= hi]
                def inside(tick):
                    return lo <= tick * 1000 + offset_lo and tick * 1000 + offset_hi <= hi
                camera = [r for r in actions["camera"][seat]["events"]
                          if inside(r["tick"]) and key[7 if seat == guest else 6] in (r["attacker"], r["defender"])]
                hits = [h for h in role_hits[seat, key] if inside(h["tick"])]
                ids = [f"{own}/{ep}" for a, b, own, ep in seat_windows if max(lo, a) <= min(hi, b)]
                cross = []
                for interval in over:
                    cross.append([round(t / 1000, 3) for t in interval])
                rows.append(dict(target=key, seat=seat, generation=sp["generation"], localMove=sp["move"],
                                 frames=[sp["firstFrame"], sp["lastFrame"]], us=[lo, hi], peer=list(sp["peerActions"]),
                                 orders=[dict(call=c["call"], roles=c["roles"]) for c in order],
                                 camera=[[r["attacker"], r["defender"], r["role"], r["tick"]] for r in camera],
                                 signed=ids, hits=hits, gapIntervalsMs=cross, over2Ms=sp["over2Ms"],
                                 strictMs=sp["strictMs"], maxGap=sp.get("maxGapM"), writers=sp["writerMs"],
                                 entriesOver2=sp.get("entriesOver2", [])))
            for h in role_hits[seat, key]:
                events.append(dict(target=key, seat=seat, **h))
    return dict(roles=actions["roles"], spans=rows, episodes=episodes, stockCommits=commits, playerContacts=events,
                signedWindowOverlapMs={k: v/1000 for k, v in overlap_us.items()})


def appendix(result, names):
    def move(n):
        return names.get(n, f"0x{n:016x}")
    def life(k):
        return f"{k[4]}/{k[5]}"
    def row(fields):
        return "| " + " | ".join(str(v) for v in fields) + " |"
    lines = ["### Signed player episodes", "",
             "The opening and continuation names are the signed native move IDs. The observer column lists its local player-controller dispositions. A dodge or struggle break can occupy the first stock slot. A hit reaction can occupy a later phase.", "",
             row(("Life (spawner/occ.)", "Owner", "Episode", "Signed stages in order", "Observer dispositions")),
             "|---|---|---:|---|---|"]
    for e in sorted(result["episodes"], key=lambda e: (e["owner"], e["episode"])):
        lines.append(row((life(e["target"]), e["owner"], e["episode"], ", ".join(map(move, e["moves"])),
                          ", ".join(e["observerHistory"]) or "unobserved")))
    lines += ["", "### Human controller spans on both seats", "",
              "Each row is a continuous run of one nonzero human controller move on one actor generation. Times are local QPC milliseconds. The peer column covers the synchronized states and native moves across the span. A stock role match requires the same local handle, generation and move from the preceding controller sample through the last draw. The association with a polled span is inferred because the poll omits the action allocation. A camera or damage witness in parentheses establishes participants at that instant only. A signed episode denotes a same-life QPC overlap. Unresolved rows retain the measured actor and move.", "",
              row(("Life", "Seat", "Local ms", "Local human move", "Other seat during span", "Role evidence", "Signed owner/episode", "First >2 m (local ms)", ">2 m / strict writer (s)")),
              "|---|---|---|---|---|---|---|---:|---:|"]
    for s in sorted(result["spans"], key=lambda s: (s["seat"], s["us"][0], s["target"])):
        others = []
        for item in s["peer"]:
            label, n = item.rsplit(" / ", 1)
            others.append(move(int(n)) if int(n) else label)
        roles = sorted({" → ".join(c["roles"]) for c in s["orders"]})
        witnesses = set()
        local_id = s["target"][6 if result["roles"][s["seat"]] == "host" else 7]
        for a, d, role, _ in s["camera"]:
            if a == local_id:
                witnesses.add(f"camera human → {role}")
            if d == local_id:
                witnesses.add(f"camera {role} → human")
        for h in s["hits"]:
            witnesses.add(("projectile" if h["projectile"] else "hit") + " → " + h["subject"])
        evidence = ", ".join(roles) or "unresolved"
        if witnesses:
            evidence += " (" + ", ".join(sorted(witnesses)) + ")"
        interval = s["gapIntervalsMs"]
        lines.append(row((life(s["target"]), s["seat"], "–".join(f"{u/1000:.1f}" for u in s["us"]),
                          move(s["localMove"]), ", ".join(dict.fromkeys(others)) or "unmeasured", evidence,
                          ", ".join(s["signed"]) or "—", f"{interval[0][0]:.1f}" if interval else "—",
                          f"{s['over2Ms']/1000:.3f} / {s['strictMs']/1000:.3f}")))
    lines += ["", "### Accepted native commits with an identified human and player", "",
              "Commit time is the stock call's local QPC in milliseconds. The slots come from the selected descriptor on this seat. The signed-wire column lists traced call ancestry or an allocation join. A call associated with two wires, or a different move, cannot establish a unique signed start.", "",
              row(("Seat", "Life", "Local ms", "Move", "Ordered stock slots", "Signed owner/episode/wire")),
              "|---|---|---:|---|---|---|"]
    for c in result["stockCommits"]:
        if c["target"] and all(v not in ("unresolved", "empty") for v in c["roles"]):
            lines.append(row((c["seat"], life(c["target"]), f"{c['us']/1000:.1f}",
                              move(c["move"]), " → ".join(c["roles"]),
                              ", ".join(f"{s}/{e}/{w}" for s,e,w,_ in c["wires"]) or "unlinked")))
    return "\n".join(lines) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--evidence", type=Path, required=True)
    p.add_argument("--twelve-weeks", type=Path, required=True)
    a = p.parse_args()
    names = move_names(a.twelve_weeks)
    actions = json.loads((a.evidence / "actions.json").read_bytes())
    motion = json.loads((a.evidence / "motion.json").read_bytes())
    result = analyze(actions, motion)
    save(a.evidence / "census.json", result)
    (a.evidence / "census.md").write_text(appendix(result, names), encoding="utf-8")
    print(len(result["spans"]), "human spans;", len(result["episodes"]), "signed episodes;",
          result["signedWindowOverlapMs"])


if __name__ == "__main__":
    main()
