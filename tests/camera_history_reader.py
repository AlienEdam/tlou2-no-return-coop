# SPDX-License-Identifier: GPL-3.0-only
"""Run on the JSONL written by standalone-tests camera-history FOLDER."""
import copy
import sys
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
