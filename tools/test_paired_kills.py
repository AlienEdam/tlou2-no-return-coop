# SPDX-License-Identifier: GPL-3.0-only
"""Deterministic, synthetic two-machine motion journal test."""
import json
import tempfile
from pathlib import Path

from paired_kills import analyze


def row(seq, host, kind, us, **values):
    def role(i):
        return dict(id=i, body=i+100, generation=31, pool=i+300, owner=i+5, slot=i+40, track=i+80,
                    sampler=i+90, instance=55, allocation=9, clip=i+50, controller=i+60,
                    remainingMs=450, phase=.55, seconds=1)
    data = dict(seq=seq, interval=1, visual=1, scope=6, segment=1, registered=True, host=host, hostBoot=2, guestBoot=3, run=4, encounter=5, spawner=60,
                occurrence=1, hostId=70, guestId=71, victimSeat="guest", victimCopy=host,
                action=100, stage=112, move=550, enemyMove=551, sampleFrame=88, frame=89,
                event=kind, us=us, sampleUs=us-1000, subject=0, value=0, extra=0, playing=True, root=[1.,2.,3.],
                attacker=role(12), victim=role(13))
    data.update(values)
    return data


def emit(path, host, rows):
    clocks = [[2,3,4,5,s,s+(9000 if host else 2000),int(host),1] for s in (100000,300000,600000)]
    data = dict(batch=1, clocks=clocks, pairedKills=dict(version=1,hooks=15,busy=1,full=0,rows=rows))
    path.write_text(json.dumps(data)+"\n", encoding="utf8")


def test():
    with tempfile.TemporaryDirectory() as directory:
        h, g = (Path(directory)/s for s in ("host", "guest"))
        host = [row(1,True,"draw",210000,subject=112), row(2,True,"draw",211000,subject=113),
                row(3,True,"draw",211200,subject=113,action=109),
                row(4,True,"die",215000), row(5,True,"draw",216000,subject=113,occurrence=3)]
        guest = [row(1,False,"start",180000),row(2,False,"kill-player",201000),
                 row(3,False,"draw",207000,subject=113),row(4,False,"sample",251000),
                 row(5,False,"sample",301000),row(6,False,"attacker-exit",310000),
                 row(7,False,"primary-zero-request",700000)]
        guest[3]["victim"]["phase"]=guest[4]["victim"]["phase"]=1
        guest[4]["attacker"]["phase"]=1
        emit(h,True,host);emit(g,False,guest)
        data = analyze(h,g)
        e = next(r for r in data["events"] if r["event"]=="kill-player")
        assert e["attacker"]["observedEndMinusEventMs"]==99 and e["victim"]["observedEndMinusEventMs"]==49
        assert e["otherScreen"]["victim"]["offsetUs"]==2000
        assert e["otherScreen"]["attacker"]["offsetUs"]==1000
        assert data["events"][0]["otherScreen"]["victim"]["offsetUs"]==0
        assert data["events"][-1]["otherScreen"].get("unknown")=="no clock bracket"
        assert data["guest"]["losses"][0]["busy"]==1
        for r in (host[0], host[1], guest[1]):
            r["action"]=r["stage"]=0
        emit(h,True,host)
        emit(g,False,guest)
        kill = lambda: next(r for r in analyze(h,g)["events"] if r["event"]=="kill-player")
        # Refuse a join where the same mapped pair has two peer instances.
        assert "ambiguous" in kill()["otherScreen"]["unknown"]
        host[2]["segment"]=2
        emit(h,True,host)
        assert kill()["otherScreen"]["victim"]["signed"] is False
        guest[1]["segment"]=2
        emit(g,False,guest)
        assert kill()["otherScreen"]["unknown"]=="no clock bracket"
        guest[1]["segment"]=1
        emit(g,False,guest)
        host[-1]["action"]=host[-1]["stage"]=0
        host[-1]["occurrence"]=1
        host[-1]["victim"]["generation"]+=1
        emit(h,True,host)
        data = analyze(h,g)
        assert next(r for r in data["events"] if r["event"]=="kill-player")["otherScreen"]["unknown"]
        host[-1]["seq"]=1
        emit(h,True,host)
        try:
            analyze(h,g)
        except ValueError as failure:
            assert "out-of-order" in str(failure)
        else:
            raise AssertionError("reordered trace was accepted")
        emit(h, True, [row(1, True, "draw", 209000, frame=71, subject=112),
                       row(2, True, "draw", 215000, frame=71, subject=112, root=[7, 8, 9]),
                       row(3, True, "draw", 212000, frame=72, subject=113)])
        emit(g, False, [row(1, False, "start", 190000), row(2, False, "kill-player", 201000)])
        view = kill()["otherScreen"]
        assert view["attacker"]["root"] == [7, 8, 9] and view["attacker"]["frame"] == 71
        assert view["victim"]["frame"] == 72
        print("PASS r533 final post-pose publication precedes clock matching, distinct performer frames")
        def timing(rows):
            emit(g, False, rows)
            return kill()["attacker"]["observedEndMinusEventMs"]
        for field in ("instance", "allocation", "owner", "pool", "slot", "generation", "track", "sampler"):
            a = row(1, False, "start", 110000)
            k = row(2, False, "kill-player", 130000)
            b = row(3, False, "sample", 150000)
            b["attacker"][field] += 1
            b["attacker"]["phase"] = 1
            assert timing([a, k, b]) is None, field
            a["attacker"]["phase"] = 1
            b["attacker"]["phase"] = .8
            b["seq"], k["seq"] = 2, 3
            k["attacker"] = dict(b["attacker"])
            k["us"] = 160000
            assert timing([a, b, k]) is None, field
        for kind in ("gap", "lost", "attacker-exit", "visual-end", "start", "sample"):
            a = row(1, False, "start", 110000)
            k = row(2, False, "kill-player", 130000)
            mid = row(3, False, kind, 140000)
            mid["attacker"]["phase"] = .1
            end = row(4, False, "sample", 150000)
            end["attacker"]["phase"] = 1
            assert timing([a, k, mid, end]) is None, kind
        end.update(seq=3, event="attacker-tail")
        end["victim"]["phase"] = -1
        assert timing([a, k, end]) == 19
        print("PASS r533 both replacement orders, loss, exit, restart, and verified longer attacker tail")
        for code, label, sid in ((0, "unknown", 0), (0, "unknown", 6464), (4, "escape", 80), (5, "terminal move", 99)):
            emit(g, False, [a, k, row(3, False, "struggle-result", 150000, value=sid, extra=code)])
            result = analyze(h, g)["events"][-1]
            assert result["result"] == label and "extraName" not in result and result["value"] == sid
            assert result["stockSignals"] == [dict(event="kill-player", seq=2)]
        print("PASS r533 unknown and unnamed outcomes preserve move IDs and separate stock evidence from labels")
    print("PASS r533 paired reader checks both clock directions, distinct ends, losses, gaps, reuse and ordering")


if __name__=="__main__":
    test()
