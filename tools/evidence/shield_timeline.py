"""Join two private shield.v1 files. Prints JSON lines, grouped by physical grab.

Use only local clocks for exact ordering. Cross-seat bounds assume a stable clock
offset within the window and allow a timer quantum at each endpoint.
"""
import argparse
import collections
import json
import struct
import sys

HEADER = struct.Struct("<10Q")
ROW = struct.Struct("<12Q4I12f32s96s")
Event = collections.namedtuple("Event", "tick scope frame actor peer a b c d e f g kind gen flags valid points label reason")
KINDS = "invalid room physical victim player writer gun stage owner received request hostWrite failure".split()
TRI = ["unknown", "no", "yes"]
def sid(name):
    value = 14695981039346656037
    for byte in name.encode():
        value = ((value ^ byte) * 1099511628211) & ((1 << 64)-1)
    return value

MOVES = {sid(name): name for name in (
    ["meatshield-" + family + "-grab" + direction + ending
     for family in ("knee", "stealth-attack") for direction in ("", "-left", "-right", "-forward", "-back", "-front")
     for ending in ("", "-intro")] +
    ["meatshield-abort", "meatshield-player-abort", "ellie-meatshield-escape-human",
     "abby-meatshield-escape-human", "meatshield-death", "meatshield-ellie-neck-slit-finisher", "meatshield-ellie-back-stab-finisher", "meatshield-abby-pistol-whip-finisher",
     "meatshield-switchblade-human-stealth-neck-jab-finisher", "meatshield-abby-neck-break-quick-kill"])}

def events(path, kinds=None):
    with open(path, "rb") as f:
        h = HEADER.unpack(f.read(HEADER.size))
        if h[:2] != (0x31444c45494853, ROW.size):
            raise ValueError("unsupported shield file")
        if kinds is None:
            print(path, dict(zip("submitted written queueLost diskLost truncated unreadable missedTicks ioError".split(), h[2:])), file=sys.stderr)
        n = 0
        while data := f.read(ROW.size):
            if len(data) != ROW.size:
                if kinds is None:
                    print("partial final row", file=sys.stderr)
                break
            n += 1
            if kinds and data[96] not in kinds:
                continue
            v = ROW.unpack(data)
            xyz = [v[16+i*3:19+i*3] if v[15] & (1 << i) else None for i in range(4)]
            yield Event(*v[:16], xyz, *(s.split(b"\0")[0].decode(errors="replace") for s in v[-2:]))
        if kinds is None and (h[3] != n or h[2] != n+h[4]+h[5]):
            print("incomplete counter snapshot, readable rows", n, file=sys.stderr)

def index(path):
    rooms, signed = {}, []
    grabs, active = [], None
    for r in events(path, {1, 2, 7}):
        if r.kind == 1:
            key = (r.a, r.b, r.c, r.d, bool(r.flags))
            if rooms.setdefault(r.scope, key) != key:
                raise ValueError("ambiguous local scope")
        elif r.kind == 7 and r.label == "published" and "-grab" in MOVES.get(r.d, "") and not r.flags:
            signed.append(r)
        elif r.kind == 2:
            if active and active["scope"] != r.scope:
                active = None
            if r.flags == 0:
                continue
            if active and (r.flags == 1 or (r.actor, r.gen, r.a) != active["life"]):
                active["end"] = r.tick
                active = None
            if r.flags == 2 and not active:
                active = dict(scope=r.scope, start=r.tick, signal=r.tick, life=(r.actor, r.gen, r.a), end=None)
                grabs.append(active)
    # Include a missed stock transition as stage-only evidence. A signed END
    # never supplies the end of a stock hold.
    episodes = {}
    for r in signed:
        room = rooms.get(r.scope)
        if not room:
            continue
        actor = r.actor if room[4] else r.peer
        if (r.scope, actor, r.b) in episodes:
            continue
        episodes[r.scope, actor, r.b] = True
        matches = [g for g in grabs if g["scope"] == r.scope and g["life"][0] == actor
                   and r.tick <= (g["end"] or float("inf")) and r.tick >= g["start"]-2500]
        if matches:
            g = min(matches, key=lambda x: abs(x["start"]-r.tick))
            g["start"] = min(g["start"], r.tick)
        else:
            grabs.append(dict(scope=r.scope, start=r.tick, signal=None, life=(actor, 0, 0), end=None))
    return rooms, sorted(grabs, key=lambda g: g["start"])

def describe(r):
    out = dict(tick=r.tick, frame=r.frame, kind=KINDS[r.kind], actor=r.actor, generation=r.gen)
    if r.label:
        out["label"] = r.label
    if r.reason:
        out["detail"] = r.reason
    if r.kind == 2:
        out.update(shield=TRI[r.flags], holderGeneration=r.a, linkGeneration=r.b)
    if r.kind == 3:
        out["actionFlags"] = dict(active=bool(r.flags & 256), first=bool(r.flags & 512),
                                  second=bool(r.flags & 1024), localSecondRole=bool(r.flags & 2048))
        out.update(peer=r.peer, flag=TRI[r.flags & 3], npc=TRI[(r.flags >> 2) & 3],
                   alive=bool(r.flags & 16), visible=bool(r.flags & 32), behavior=r.a if r.flags & 64 else None,
                   melee=MOVES.get(r.b, r.b or None), body=r.points[0], rig=r.points[1], drawUs=r.c,
                   received=r.points[2], wireAgeMs=r.d if r.points[2] else None, sourceGeneration=r.e,
                   **{"submitted" if r.flags & 128 else "proposal": r.points[3]})
    if r.kind == 4:
        out.update(body=r.points[0], rig=r.points[1], visible=bool(r.flags & 4) if r.flags & 2 else None)
    if r.kind == 5:
        out.update(before=r.points[0], after=r.points[1], requested=r.points[2], callerRva=r.c,
                   matrix=bool(r.flags & 1), replaced=bool(r.flags & 2), world=bool(r.flags & 4),
                   beginUs=r.a, endUs=r.b, firstFrame=r.d, **{"navigation" if r.flags & 16 else "input":r.points[3]})
    if r.kind == 6:
        out.update(flags=r.flags)
    if r.kind == 7:
        move = MOVES.get(r.d, "")
        if "escape" in move or "abort" in move:
            out["boundary"] = "break stage"
        elif "finisher" in move or "kill" in move or "death" in move:
            out["boundary"] = "kill stage"
        elif r.flags:
            out["boundary"] = "stage end only"
        out.update(guestId=r.peer, wire=r.a, episode=r.b, phase=r.c, move=MOVES.get(r.d,r.d), ended=bool(r.flags), arrival=r.e)
    if r.kind in (8, 9, 10):
        out.update(position=r.points[0], sequence=r.a, stream=r.c, cached=bool(r.flags),
                   ageSinceReceiptMs=r.tick-r.b if r.kind == 9 and 0 < r.b <= r.tick else None)
    if r.kind == 11:
        out.update(position=r.points[0], sequence=r.a, ageUs=r.b, hostGeneration=r.c)
    return out

def bounds(local, remote, start, end):
    def differences(a, b, owner):
        sent = {(r.c,r.a):r.tick for r in a if r.kind == 8}
        for r in b:
            if r.kind != 9 or not r.b:
                continue
            t = sent.get((r.c,r.a))
            if t and start <= (t if owner else r.b) <= end:
                yield t-r.b-32
    lo = max(differences(local,remote,True),default=None)
    hi = max(differences(remote,local,False),default=None)
    return (lo,-hi) if lo is not None and hi is not None and lo <= -hi else (None,None)

def timeline(paths, indexes, side, grab):
    scope, start = grab["scope"], grab["start"]
    room = indexes[side][0][scope]
    actor, generation, holder = grab["life"]
    reverse = [s for s,k in indexes[1-side][0].items() if k == room[:4]+(not room[4],)]
    other = reverse[0] if len(reverse) == 1 else None
    def select(seat, version, target):
        for r in events(paths[seat]):
            if r.scope != version or r.kind == 1:
                continue
            if r.kind in (3,5,6,11,12) and r.actor != target:
                continue
            if r.kind == 4 and bool(r.flags & 1) != (side == seat):
                continue
            if r.kind in (8,9,10,7,2,3,4,5,6,11,12):
                yield r
    local = list(select(side,scope,actor))
    pairs = {(r.peer,r.f,r.g) for r in local if r.kind == 3 and (not generation or generation == r.gen)
             and r.peer and start-1000 <= r.tick <= (grab["end"] or start)+8000}
    if not generation:
        candidates = {r.gen for r in local if r.kind == 3 and start-1000 <= r.tick <= start+2000}
        if len(candidates) != 1:
            raise ValueError("stage-only grab has no unique local generation")
        generation = candidates.pop()
    if len(pairs) != 1:
        yield dict(grab=grab, room=room[:4], refused="no unique human roster pair, physical evidence only")
        for r in local:
            if r.kind==2 and start-1500 <= r.tick <= (grab["end"] or local[-1].tick)+8000:
                yield describe(r)
        return
    peer,spawner,occurrence = pairs.pop()
    ids = (actor,peer) if room[4] else (peer,actor)
    remote = list(select(1-side,other,peer)) if other is not None else []
    # Limit a missing end only by the observed end of this room.
    end = grab["end"]
    until = end+8000 if end else max(r.tick for r in local)
    lo,hi = bounds(local,remote,start-1500,until)
    lives = {r.gen for r in remote if r.kind == 3 and r.peer == actor and (r.f,r.g)==(spawner,occurrence)
             and (lo is None or start-1000-hi <= r.tick <= until-lo)}
    remoteGen = next(iter(lives)) if len(lives)==1 else None
    yield dict(grab=grab, room=room[:4], holder="host" if room[4] else "guest", hostGuestIds=ids,
               remoteGeneration=remoteGen, offsetMs=[lo,hi], otherScope=other)
    output = []
    for own,rows,gen in [(True,local,generation),(False,remote,remoteGen)]:
        # Avoid assigning an unbounded fallback to an actor on another life.
        if not own and (not gen or lo is None):
            yield dict(refused="other life or clock unresolved", otherGeneration=gen)
            continue
        host = room[4] == own
        first = False
        previous = None
        for r in sorted(rows,key=lambda x:x.tick):
            lower,upper=(r.tick,r.tick) if own else (r.tick+lo,r.tick+hi)
            if upper < start-1500 or lower > until:
                continue
            if r.kind in (3,5,6,11,12):
                if (gen and r.gen != gen) or (not own and not gen):
                    continue
                if r.kind not in (6,12) and (r.f,r.g)!=(spawner,occurrence):
                    continue
                if r.peer and r.peer != (peer if own else actor):
                    continue
            if r.kind == 7 and ((r.actor,r.peer)!=ids or (r.f,r.g)!=(spawner,occurrence)):
                continue
            if r.kind == 2 and not own:
                continue
            if r.kind == 4 and own and holder and holder != r.gen:
                continue
            if (r.kind == 8 and not own) or (r.kind in (9,10) and own):
                continue
            data = describe(r)
            if r.kind==2:
                if end and r.tick==end and r.flags==1:
                    data["boundary"]="first stock no"
                state=(r.flags,r.actor,r.gen,r.a,r.b)
                data["change"]=state!=previous
                previous=state
            if r.kind==3:
                if end and lower < end <= upper:
                    data["overlapsRelease"]=True
                if not data["alive"]:
                    data["boundary"]="dead"
                elif end and lower is not None and lower>=end and not first and r.points[0]:
                    if host and r.flags & 4096:
                        data["boundary"]="first free host sample"
                        first=True
                    if not host and r.label=="ordinary" and r.flags & 128 and r.points[1]:
                        data["boundary"]="first ordinary guest sample"
                        first=True
            output.append(dict(seat="host" if host else "guest", holderClockMs=[lower,upper], **data))
        if end:
            through = max((r.tick for r in rows if r.kind in (2,4,8,9)), default=0)
            earliest = through if own else through+lo
            if earliest < until:
                yield dict(seat="host" if host else "guest", incompleteTail=True, throughTick=through)
    # Sort only for presentation. Overlapping intervals do not determine order.
    yield from sorted(output,key=lambda item:sum(item["holderClockMs"]))

def main(paths):
    indexes = [index(path) for path in paths]
    for side,(_,grabs) in enumerate(indexes):
        for grab in grabs:
            try:
                for row in timeline(paths,indexes,side,grab):
                    print(json.dumps(row,separators=(",",":"),allow_nan=False))
            except (ValueError,KeyError) as exc:
                print(json.dumps(dict(grab=grab,refused=str(exc))))

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs=2)
    main(parser.parse_args().files)
