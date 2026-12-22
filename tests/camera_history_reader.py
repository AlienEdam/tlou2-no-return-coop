# SPDX-License-Identifier: GPL-3.0-only
"""Run on the JSONL written by standalone-tests camera-history FOLDER."""
import copy
import itertools
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import camera_history as history

path = Path(sys.argv[1])
summary = history.index(path)
assert summary["fileClosed"] and not summary["incomplete"]
assert len(summary["windows"]) == 4 and all(window["closed"] for window in summary["windows"])
rows={e['at']:e for e in history.decode(path) if 'order' in e}
def run(*items):
    machine=history.Screen()
    answers=[]
    for i,item in enumerate(items,1):
        t,fields=item if isinstance(item,tuple) else (item,{})
        event=copy.deepcopy(rows[t])
        event.update(fields)
        event['order']=i
        frame=machine.observe(event)
        if frame:answers.append(frame)
    return answers
assert run(1050,1100,1204)[0]['winner']==1
assert run(1100,1204)[0]['winner'] is None
assert run(1050,(1204,dict(known=0)))[0]['winner'] is None
assert run(1050,(1204,dict(matches=0)))[0]['winner'] is None
assert run(1050,(1204,dict(dropped=1)))[0]['winner'] is None
assert run(1050,1204,(1204,dict(controllerLife=102)))[-1]['winner'] is None
assert run(1050,(1204,dict(scope=55)))[0]['winner'] is None
assert run(1050,(1204,dict(seats=[3,4])))[0]['winner'] is None
assert run(1050,1300)[0]['source']=='shared-death'
assert run(1050,1300)[0]['winner'] is None
assert run(1050,1170,1204)[0]['effectiveLookMask']=={'123':1}
assert run(1050,(1170,dict(flags=0)),1204)[0]['effectiveLookMask']=={}
assert run(1050,(1170,dict(result=0)),1204)[0]['effectiveLookMask']=={'123':0}
assert run(1200,1200,1202,1203,1204)[0]['mix']['contributions'][0]['candidate'] is None
assert run((1200,dict(skipped=1)),1202,1203,1204)[0]['mix']['contributions'][0]['candidate'] is None
assert run((1200,dict(destination=1)),1202,1203,1204)[0]['mix']['contributions'][0]['candidate'] is None
assert run((1200,dict(anchor=0)),1202,1203,1204)[0]['mix']['contributions'][0]['candidate'] is None
control=[[4,5,6],[1,2,3,4],0]
frame=run(1050,(1203,dict(beforeBits=control)),(1204,dict(matches=0,beforeBits=control)))[0]
assert frame['source']=='controller-through-mixer' and frame['winner']==1
assert run(1050,(1203,dict(beforeBits=control)),(1204,dict(matches=0,beforeBits=control,afterBits=control)))[0]['winner'] is None
assert run(1200,1204)[0]["requests"][0]["cue"] == 96
assert run(1200,1204)[0]["requests"][0]["camera"] == 0
request = (1050, dict(source=77, line=14, selector=333, returned=0))
pending = (1204, dict(sourceFunction=77, sourceLine=14, pending=333, selector=101))
selected = (1204, dict(sourceFunction=77, sourceLine=14, pending=333, selector=333, controller=72))
assert run(request, pending, selected)[-1]["winner"] == 1
assert run(request, pending, (1204, dict(selected[1], managerLife=88)))[-1]["winner"] is None
assert run(request, pending, (1204, dict(selected[1], sourceLine=15)))[-1]["winner"] is None
print("PASS ownership conflict, life reuse, ambiguous slot, alternate destination, effective mask, pending selector, controller through mixer and final override")

# Replay the four wrapper rows verbatim. Only the subsequent projections
# are simulated. In particular the test never fills in the request selector.
with tempfile.TemporaryDirectory(dir=path.parent) as scratch:
    raw = Path(scratch) / "requests.jsonl"
    with path.open("rb") as stream:
        raw.write_bytes(stream.readline() + path.with_name("selections.txt").read_bytes())
    wrappers = list(history.decode(raw))
for event, wanted in zip(wrappers, (0x358bd20, 0x358cda0, 0x358bd20, 0x358bd20), strict=True):
    rows[0] = event
    source = dict(scope=event["scope"] or 21, sourceFunction=77, sourceLine=14, pending=wanted)
    waiting = (1204, dict(source, selector=0x358bdd0, controller=44))
    ready = (1204, dict(source, selector=wanted, controller=55, controllerLife=100))
    assert run(0, ready)[0]["winner"] == 1
    observed = run(0, waiting, waiting, ready)
    assert [f["winner"] for f in observed] == [None, None, 1]
    assert observed[0]["requests"][0]["selector"] == wanted
    for change in (dict(managerLife=88), dict(sourceFunction=99), dict(sourceLine=15), dict(pending=111),
                   dict(controller=88), dict(known=0), dict(stack=0), dict(dropped=1), dict(controllerLife=0)):
        assert run(0, waiting, (1204, {**ready[1], **change}))[-1]["winner"] is None
    assert run(0, waiting, 0, ready)[-1]["winner"] == 3
    assert run(0, waiting, (1204, dict(waiting[1], pending=111)), ready)[-1]["winner"] is None
print("PASS wrapper set, reset, direct and general setter, immediate and delayed, superseded and invalidated")

# Replay both directions of the handover with an already visible owner.
# The subsequent controller identities, projection timing and poses are simulated.
melee, strafe = 0x358bd20, 0x358cda0
selectors = (melee, strafe, melee, melee)
for i, event in enumerate(wrappers):
    rows[-i-1] = event

def winners(*events):
    return [frame["winner"] for frame in run(*events)]

for i, current in enumerate(selectors):
    for j, replacement in enumerate(selectors):
        if current == replacement:
            continue
        first = (-i-1, dict(scope=21, returned=44, result=44))
        second = (-j-1, dict(scope=21))
        view = dict(sourceFunction=77, sourceLine=14, pending=current, selector=current, controller=44)
        initial = (1204, view)
        starting = (1204, dict(view, matches=0))
        wait = (1204, dict(view, pending=replacement))
        still_blending = (1204, dict(wait[1], matches=0))
        ready = (1204, dict(wait[1], selector=replacement, controller=55, controllerLife=100))
        assert winners(first, initial, second, ready) == [1, 3]
        for delay in (1, 2, 4, 8):
            waiting = [wait] * delay
            expected = [1] * (delay + 1)
            assert winners(first, initial, *waiting, ready) == expected + [None]
            for returned in (55, 0):
                request = (-j-1, dict(scope=21, returned=returned, result=returned))
                frames = run(first, initial, request, *waiting, ready)
                assert [f["winner"] for f in frames] == expected + [3]
                for frame in frames[1:-1]:
                    assert all(frame[k] == frames[0][k] for k in ("subject", "seat", "target", "source"))
                delayed = run(first, starting, request, *waiting, ready)
                assert [f["winner"] for f in delayed] == [None] + [1] * delay + [3]
                for frame in delayed[1:-1]:
                    assert all(frame[k] == frames[0][k] for k in ("subject", "seat", "target", "source"))
                assert winners(first, starting, request, still_blending, *waiting, ready) == [
                    None, None, *([1] * delay), 3]
                blend = (1204, dict(ready[1], matches=0))
                assert winners(first, initial, request, *waiting, blend, blend, ready) == expected + [None, None, 3]
                for change in (dict(controllerLife=200), dict(selector=0), dict(dropped=1), dict(flags=1)):
                    broken = (1204, {**blend[1], **change})
                    assert winners(first, initial, request, *waiting, blend, broken, ready) == expected + [None] * 3
        assert winners(first, initial, second, wait, first, initial, ready) == [1, 1, 5, None]
        assert winners(first, initial, second, wait, second, wait, ready) == [1, 1, 1, 5]
        blocked = (-j-1, dict(scope=21, skipped=1, known=0, returned=0, result=0))
        assert winners(first, initial, second, wait, blocked, wait, ready) == [1, 1, 1, 3]
        conflict = (-j-1, dict(scope=21, returned=66, result=66))
        assert winners(first, initial, conflict, wait, ready) == [1, 1, None]
        for change in (dict(dropped=1), dict(scope=55), dict(lives=[808, 909]),
                       dict(seats=[3, 4]), dict(managerLife=901), dict(stack=0), dict(known=0)):
            interrupted = (1204, {**wait[1], **change})
            assert winners(first, initial, second, wait, interrupted, ready) == [1, 1, None, None]
        for change in (dict(matches=0), dict(flags=1), dict(selector=0), dict(selector=101),
                       dict(controllerLife=501), dict(controller=66)):
            interrupted = (1204, {**wait[1], **change})
            assert winners(first, initial, second, interrupted, wait, ready) == [1, None, None, 3]
        for change in (dict(sourceFunction=0), dict(sourceLine=15), dict(pending=101)):
            interrupted = (1204, {**wait[1], **change})
            assert winners(first, initial, second, wait, interrupted, ready) == [1, 1, 1, None]
        via_mix = (1204, dict(wait[1], beforeBits=control, matches=0))
        assert winners(first, initial, second, (1203, dict(beforeBits=control)), via_mix, ready) == [1, 1, 3]
        assert winners(first, starting, second, (1203, dict(beforeBits=control)), via_mix, ready) == [None, 1, 3]
        other = (1204, dict(view, manager=987))
        for opening in (initial, starting):
            assert winners(first, opening, other, initial)[-2:] == [None, None]
            assert winners(first, opening, second, wait, other, ready)[-2:] == [None, None]
        # A request may itself have waited before its first blend. The next
        # request changes the manager's source without changing that head.
        new_call = (-j-1, dict(scope=21, source=88, line=31))
        assert winners(first, (1204, dict(ready[1], pending=current)), starting, new_call,
                       (1204, dict(wait[1], sourceFunction=88, sourceLine=31)),
                       (1204, dict(ready[1], sourceFunction=88, sourceLine=31))) == [None, None, 1, 4]
        for change in (dict(controllerLife=200), dict(controller=66), dict(managerLife=901),
                       dict(selector=0), dict(selector=101), dict(flags=1), dict(known=0), dict(stack=0),
                       dict(dropped=1), dict(scope=55), dict(lives=[808, 909]), dict(seats=[3, 4])):
            broken = (1204, {**still_blending[1], **change})
            assert winners(first, starting, second, broken, wait) == [None] * 3
print("PASS verified owners through 24 delayed handovers, null returns, replacement, interruption and mixer controls")
print("PASS 48 delayed poses after stack selection and 192 interruptions without stale attribution")
print("PASS 48 first-blend handovers, 180 matching frames, continued blend, mixer and broken identity")


def check_owner_sequences():
    # Two stable controllers. A request updates the manager's pending selector
    # immediately. The stack and displayed pose can follow in either order.
    requests = {"set": melee, "reset": strafe, "null-set": melee, "null-reset": strafe}
    views = {"melee": melee, "strafe": strafe, "blend-melee": melee, "blend-strafe": strafe}
    alphabet = (*requests, "blocked", "loss", *views)
    addresses = {melee: 44, strafe: 55}

    def reference(events):
        # Search backwards for the newest request with a complete witness.
        # No reader state or inferred fields are used to compute the answer.
        if events[-1].startswith("blend"):
            return None
        target = views[events[-1]]
        for i in reversed(range(len(events))):
            if events[i] == "loss":
                break
            if requests.get(events[i]) != target:
                continue
            # It must have reached its own stack head before supersession.
            for j in range(i + 1, len(events)):
                if events[j] in requests:
                    break
                if views.get(events[j]) != target:
                    continue
                if events[i].startswith("null"):
                    prior = next((e for e in reversed(events[:j]) if e in views or e == "loss"), None)
                    if prior not in views or views[prior] == target:
                        break
                # The witness must have one continuous identity and a prefix
                # of zero or more blends followed only by matching poses.
                poses = [e for e in events[j:] if e in views]
                if any(views[e] != target for e in poses):
                    return None
                if any(e != events[-1] for e in poses[poses.index(events[-1]):]):
                    return None
                return i + 1
        return None

    def replay(events):
        screen = history.Screen()
        pending = dropped = 0
        for order, event in enumerate(events, 1):
            if event in requests:
                pending = requests[event]
                result = 0 if event.startswith("null") else addresses[pending]
                row = dict(wrappers[int(pending == strafe)], returned=result, result=result)
            elif event in views:
                head = views[event]
                row = dict(rows[1204], sourceFunction=77, sourceLine=14, pending=pending,
                           selector=head, controller=addresses[head], matches=not event.startswith("blend"))
            else:
                if event == "loss":
                    dropped += 1
                    pending = 0
                row = dict(wrappers[0], skipped=1, known=0, returned=0, result=0)
            row.update(order=order, dropped=dropped, scope=21)
            frame = screen.observe(row)
        return frame["winner"]

    # Every projection of every word through length six occurs as one of
    # these prefixes. A trailing request alone cannot produce a frame.
    comparisons = 0
    for length in range(6):
        for prefix in itertools.product(alphabet, repeat=length):
            for view in views:
                events = (*prefix, view)
                actual, expected = replay(events), reference(events)
                assert actual == expected, (events, actual, expected)
                comparisons += 1
    assert comparisons == 444444
    print("PASS camera owner reference model, 10 events through length 6,", comparisons, "projection sequences")


check_owner_sequences()

# Both saved seats repeated this camera-0 cue with no anchor. The earlier
# slot stays live while a second slot opens after the second request.
cue = 10575636714751099343
shake = (1200, dict(anchor=0, cue=cue))
def item(slot, **extra):
    return 1202, dict(dict(slot=slot, anchor=0, cue=cue, target=9000+slot), **extra)

def opened(slot, **extra):
    return item(slot, kind="slot", **dict(dict(revision=1, source=0, start=0), **extra))

def links(*events):
    parts = run(*events, 1204)[-1]["mix"]["contributions"]
    return {x["slot"]: (x["candidate"], x["revision"]) for x in parts}

prior = [shake, item(1), 1203, opened(1), 1204]
for first, second in ((1, 2), (2, 1)):
    parts = [item(first), item(second), 1203]
    assert links(*prior, shake, *parts, opened(2)) == {1: (1, 1), 2: (6, 1)}
    assert links(shake, *parts, opened(second), opened(first)) == {1: (None, 1), 2: (None, 1)}
    assert links(*prior, shake, shake, *parts, opened(2)) == {1: (1, 1), 2: (None, 1)}
assert links(*prior, shake, item(1), 1203) == {1: (None, 1)}
assert links(shake, item(1), 1203, opened(1, cue=97)) == {1: (None, None)}
assert links(shake, item(1), 1203, opened(1), opened(2)) == {1: (None, 1)}
assert links(item(1), shake, 1203, opened(1)) == {1: (None, 1)}
assert links(*prior, shake, item(1), 1203, opened(1, revision=3, source=cue)) == {1: (None, 3)}
assert links(*prior, opened(1, cue=0, revision=2, source=cue), 1204,
             shake, item(1), 1203, opened(1, revision=3)) == {1: (8, 3)}
print("PASS overlapping shake identities, both orders, ambiguous openings, reuse, missing revision, release and reopen")
