# SPDX-License-Identifier: GPL-3.0-only
"""Run on the JSONL written by standalone-tests camera-history FOLDER."""
import copy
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
