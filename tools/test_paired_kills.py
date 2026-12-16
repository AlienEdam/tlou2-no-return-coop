# SPDX-License-Identifier: GPL-3.0-only
"""Deterministic, synthetic two-machine motion journal test."""
import json
import tempfile
from pathlib import Path

from paired_kills import analyze


def row(seq, host, kind, us, **values):
    def role(i):
        return dict(id=i, body=i+100, generation=31, pool=i+300, owner=i+5, slot=i+40, track=i+80,
                    sampler=i+90, instance=i+55, partner=25-i, lineage=32, step=7, context=22, storedMode=2, allocation=9, clip=i+50, controller=i+60,
                    remainingMs=450, phase=.55, seconds=1)
    data = dict(seq=seq, interval=1, requestPhase=[.55, .55], visual=1, scope=6, segment=1, registered=True, host=host, hostBoot=2, guestBoot=3, run=4, encounter=5, spawner=60,
                occurrence=1, hostId=70, guestId=71, victimSeat="guest", victimCopy=host,
                action=100, stage=112, move=550, enemyMove=551, sampleFrame=88, frame=89,
                event=kind, us=us, sampleUs=us-1000, subject=0, value=0, extra=0, playing=True, root=[1.,2.,3.],
                attacker=role(12), victim=role(13))
    data.update(values)
    return data


def emit(path, host, rows, busy=1):
    clocks = [[2,3,4,5,s,s+(9000 if host else 2000),int(host),1] for s in (100000,300000,600000)]
    numbered = [dict(r, pairSeq=r.get("pairSeq", r["seq"])) for r in rows]
    data = dict(batch=1, clocks=clocks, pairedKills=dict(version=3,hooks=15,busy=busy,full=0,rows=numbered))
    path.write_text(json.dumps(data)+"\n", encoding="utf8")


def test():
    with tempfile.TemporaryDirectory() as directory:
        h, g = (Path(directory)/s for s in ("host", "guest"))
        host = [row(1,True,"draw",210000,subject=112), row(2,True,"draw",211000,subject=113),
                row(3,True,"draw",211200,subject=113,frame=90,action=109),
                row(4,True,"die",215000), row(5,True,"draw",216000,subject=113,frame=91,occurrence=3)]
        guest = [row(1,False,"start",180000),row(2,False,"kill-player",201000),
                 row(3,False,"draw",207000,subject=113),row(4,False,"sample",251000),
                 row(5,False,"sample",301000),row(6,False,"attacker-exit",310000),
                 row(7,False,"primary-zero-request",700000)]
        guest[3]["victim"]["phase"]=guest[4]["victim"]["phase"]=1
        guest[4]["attacker"]["phase"]=1
        guest.insert(3, row(4, False, "sample", 222000))
        for seq, record in enumerate(guest, 1):
            record["seq"] = seq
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
        emit(h, True, [row(1, True, "draw", 209000, frame=71, subject=112),
                       row(2, True, "draw", 215000, frame=71, subject=112, stage=113, interval=2, root=[7, 8, 9])])
        assert kill()["otherScreen"]["attacker"] is None
        print("PASS r533 S5 frame 71 final stage 113 excludes stage 112 root")
        def timing(rows):
            emit(g, False, rows)
            return kill()["attacker"]["observedEndMinusEventMs"]
        a = row(1, False, "start", 110000)
        k = row(2, False, "kill-player", 130000)
        for code, label, sid in ((0, "unknown", 0), (0, "unknown", 6464), (4, "escape", 80), (5, "terminal move", 99)):
            emit(g, False, [a, k, row(3, False, "struggle-result", 150000, value=sid, extra=code)])
            result = analyze(h, g)["events"][-1]
            assert result["result"] == label and "extraName" not in result and result["value"] == sid
            assert result["stockSignals"] == [dict(event="kill-player", seq=2)]
        print("PASS r533 unknown and unnamed outcomes preserve move IDs and separate stock evidence from labels")
        def unknown(records, reason=None):
            emit(g, False, records)
            event = kill()
            assert event["timingUnknown"] and all(event[r]["observedEndMinusEventMs"] is None
                                                  for r in ("attacker", "victim"))
            if reason:
                assert event["timingUnknown"] == reason, (reason, event["timingUnknown"])
        def sequence():
            records = [row(i, False, kind, when) for i, (kind, when) in enumerate(
                (("start", 190000), ("kill-player", 201000), ("sample", 210000), ("sample", 231000)), 1)]
            for r in ("attacker", "victim"):
                records[2][r]["phase"] = .8
                records[3][r]["phase"] = 1
            return records
        def offsets(event):
            return tuple(event[role]["observedEndMinusEventMs"] for role in ("attacker", "victim"))

        emit(g, False, sequence())
        assert offsets(kill()) == (29, 29)
        for kind in ("gap", "lost", "attacker-exit", "visual-end", "start", "attacker-tail"):
            records = sequence()
            records.insert(2, row(3, False, kind, 205000))
            records[3]["seq"], records[4]["seq"] = 4, 5
            unknown(records, "new playback start" if kind == "start" else f"pair closed by {kind}")
        for role in ("victim", "attacker"):
            for field in ("instance", "allocation", "owner", "pool", "slot", "generation", "track",
                          "sampler", "controller", "clip", "body", "lineage", "step", "context", "partner"):
                for pos in (0, 2, 3):
                    records = sequence()
                    records[pos][role][field] += 1000
                    reason = ("no continuous mutually verified pair at request" if not pos else
                              "mutual registration lost" if field in ("lineage", "step", "context", "partner")
                              else "playback identity changed")
                    unknown(records, reason)
            records = sequence()
            records[2][role]["phase"] = .1
            unknown(records, f"{role} phase went backwards")
        print("PASS r533 N3 complete two-end controls, isolated replacements in both orders and explicit reasons")

        def review_rows():
            data = [row(i, False, kind, us, sampleUs=us) for i, (kind, us) in enumerate((
                ("start", 130000), ("kill-player", 131000), ("die", 131500),
                ("stored-mode-readback", 132000), ("sample", 132000),
                ("stored-mode-readback", 133000), ("sample", 133000)), 1)]
            data[1].update(requestPhase=[.6, .6], sampleUs=130000)
            data[2].update(requestPhase=[.7, .7], sampleUs=130000, subject=113)
            data[3].update(value=4, extra=2)
            data[5].update(value=2, extra=4)
            for record, phase in zip(data, (.35, .35, .35, .8, .8, 1, 1)):
                for role in ("attacker", "victim"):
                    record[role]["phase"] = phase
                if phase == .8:
                    record["attacker"]["storedMode"] = 4
            return data

        def requests(records):
            emit(g, False, records, busy=0)
            result = analyze(h, g)
            assert not result["guest"]["losses"]
            return [e for e in result["events"] if e["event"] in ("kill-player", "die")]

        for hole in (2, 4):
            interleaved = []
            for i, (left, right) in enumerate(zip(review_rows(), review_rows()), 1):
                left.update(seq=2*i-1, pairSeq=i)
                right.update(seq=2*i, pairSeq=i+int(i>=hole), interval=2, victimSeat="host", victimCopy=True)
                interleaved.extend((left, right))
            emit(g, False, interleaved, busy=0)
            kills = [e for e in analyze(h, g)["events"] if e["event"] == "kill-player"]
            assert len(kills) == 2 and offsets(kills[0]) == (2, 2)
            if hole == 4:
                assert offsets(kills[1]) == (None, None) and kills[1]["timingUnknown"] == "pair sequence gap"
            else:
                assert offsets(kills[1]) == (2, 2)
        print("PASS r536 alternating seats isolate a lost row through both ends")
        def overflow(carrier, role, phase, lost):
            records = review_rows()
            cached = records[2]
            cached.update(event=carrier, sampleUs=131250, sampleFrame=90, subject=112)
            for name in ("attacker", "victim"):
                cached[name]["phase"] = phase if name == role else .65
            for i, record in enumerate(records, 1):
                record.update(seq=2046+i, pairSeq=i+int(lost and i >= 3))
            # The first batch fills the ring at the boundary from the review.
            filler = row(1, False, "draw", 129000, interval=99, frame=71, subject=112, victimSeat="host")
            first = [dict(filler, seq=i, pairSeq=i) for i in range(1, 2047)] + records[:2]
            with g.open("w", encoding="utf8") as out:
                for batch, rows in enumerate((first, records[2:]), 1):
                    trace = dict(version=3, hooks=15, busy=0, full=int(lost and batch == 1), rows=rows)
                    out.write(json.dumps(dict(batch=batch, clocks=[], pairedKills=trace))+"\n")
            event = kill()
            if lost:
                assert offsets(event) == (None, None) and event["timingUnknown"] == "pair sequence gap"
            elif phase < .6:
                assert offsets(event) == (None, None) and event["timingUnknown"] == f"{role} phase went backwards"
            else:
                assert offsets(event) == (2, 2)

        for carrier in ("die", "draw"):
            for role in ("attacker", "victim"):
                for phase in (.50, .65):
                    for lost in (True, False):
                        overflow(carrier, role, phase, lost)
        records = review_rows()
        records[2]["event"] = "draw"  # repeated start snapshot, before kill
        assert offsets(requests(records)[0]) == (2, 2)
        records = review_rows()
        records[2]["pairSeq"] = 0
        unknown(records, "pair sequence gap")
        records = review_rows()
        records[1]["pairSeq"] = 0
        unknown(records, "pair sequence unavailable")
        print("PASS r533 B7 lost poll at 2048, request and draw snapshots, both roles, repeated snapshot and no-loss controls")
        records = review_rows()
        missing = row(2, False, "vulnerability-request", 130100, sampleUs=130000,
                      playbackCheck="clock-unavailable", requestPhase=[-1, -1])
        fresh = row(3, False, "sample", 130500, sampleUs=130500, sampleFrame=89)
        for role in ("attacker", "victim"):
            missing[role]["phase"] = .35
            fresh[role]["phase"] = .45
            for record in records[1:3]:
                record[role]["phase"] = .45
                record.update(sampleUs=130500, sampleFrame=89)
        records[1:1] = [missing, fresh]
        for i, record in enumerate(records, 1):
            record["seq"] = i
        first, second = requests(records)
        earlier = next(r for r in analyze(h, g)["events"] if r["event"] == "vulnerability-request")
        assert earlier["timingUnknown"] == "request clock unavailable" and offsets(earlier) == (None, None)
        assert offsets(first) == (2, 2) and offsets(second) == (1.5, 1.5)
        print("PASS r533 S12 earlier missing clock isolated from later verified requests")
        control, later = requests(review_rows())
        assert offsets(control) == (2, 2) and offsets(later) == (1.5, 1.5)
        for i, role in enumerate(("attacker", "victim")):
            for phase in (1, .95, .5):
                records = review_rows()
                records[2]["requestPhase"][i] = phase
                first, second = requests(records)
                assert offsets(first) == offsets(second) == (None, None)
                assert first["timingUnknown"] == f"{role} phase went backwards"
                assert second["timingUnknown"] == (f"{role} already complete or unreadable at request"
                                                   if phase == 1 else f"{role} phase went backwards")
        records = review_rows()
        records[4]["event"] = "draw"
        first, second = requests(records)
        assert offsets(first) == offsets(second) == (None, None)
        assert "lacks a post-request sample" in first["timingUnknown"]
        records = review_rows()
        records[3]["victim"]["phase"] = .92
        unknown(records, "victim phase went backwards")
        records = review_rows()
        records[2]["us"] = 130500
        unknown(records, "playback observation time went backwards")
        records = review_rows()
        records.append(row(8, False, "die", 134000, requestPhase=[.1, .1]))
        assert offsets(requests(records)[0]) == (2, 2)
        print("PASS r533 B6 both roles at 1.00, 0.95, 0.50 and monotonic 0.70, poll-only witnesses")
        for check, reason in (("track-changed", "track or sampler changed at request"),
                              ("phase-rewound", "phase went backwards at request"),
                              ("clock-unavailable", "request clock unavailable")):
            records = review_rows()
            records[2]["playbackCheck"] = check
            if check == "clock-unavailable":
                records[2]["requestPhase"] = [-1, -1]
            else:
                records[2].update(move=0, interval=0, previousInterval=1, registered=False)
            first, second = requests(records)
            assert offsets(first) == offsets(second) == (None, None)
            assert second["timingUnknown"] == reason
            assert second["attacker"]["id"] == 12 and second["victim"]["id"] == 13
            assert bool(second["move"]) == (check == "clock-unavailable")
        print("PASS r533 S11 raw cast, clock refusal and replacement evidence remain distinct")
        for role in ("victim", "attacker"):
            records = sequence()
            records[0][role]["phase"] = records[1][role]["phase"] = 1
            unknown(records, f"{role} missing or restarted playback")
            for pos in range(4):
                records = sequence()
                records[pos][role]["partner"] = 0
                unknown(records)
            records = sequence()
            records[2][role]["phase"] = 1
            unknown(records)
            records = sequence()
            records[-1][role]["phase"] = .99999994
            unknown(records)
        for when in (201000, 230000):
            records = sequence()
            records[2]["sampleUs"] = when
            unknown(records)
        records = sequence()
        records[1].pop("requestPhase")
        unknown(records)
        records = sequence()
        records[1]["requestPhase"][1] = 1
        unknown(records)
        records = sequence()
        for r in records:
            r["victim"].update(instance=r["attacker"]["instance"], controller=r["attacker"]["controller"])
        assert timing(records) == 29
        print("PASS r533 B4 B5 N4 completed cached phase refused explicitly, both witnesses and mutual playback")
        for sid, code in ((800, 4), (0, 0)):
            emit(g, False, [a, k, row(3, False, "gap", 140000),
                            row(4, False, "successor", 145000, value=sid),
                            row(5, False, "struggle-result", 150000, value=sid, extra=code)])
            events = analyze(h, g)["events"]
            assert events[-1]["result"] == "unknown" and not events[-1]["stockSignals"]
            assert events[-2]["causality"] == "unknown" and "valueName" not in events[-2]
        print("PASS r533 S6 gap severs escape and unnamed outcome")
        for whole, fraction, ref, expected in ((20, 0, 2, False), (0, .5, 2, False), (0, -1, 2, False),
                                                (0, 1, 2, False), (0, 0, 9, False), (0, 0, 2, True)):
            emit(g, False, [a, row(2, False, "primary-zero-request", 130000, subject=313,
                                    value=20, hpFraction=0, extra=1),
                            row(3, False, "primary-readback", 135000, subject=313, value=whole,
                                hpFraction=fraction, request=ref, extra=1),
                            row(4, False, "struggle-result", 150000)])
            signals = analyze(h, g)["events"][-1]["stockSignals"]
            assert signals == ([dict(event="primary HP observed zero", seq=3)] if expected else [])
        print("PASS r533 S7 held setter, positive and invalid fraction, missing request, exact zero")
        for replacement in (True, False):
            records = [a, row(2, False, "stored-mode-readback", 130000, value=4, extra=2),
                       row(3, False, "stored-mode-readback", 140000, value=2, extra=4)]
            records[1]["attacker"]["storedMode"] = 4
            records[2]["attacker"]["temporaryMode"] = 4
            if replacement:
                records[2]["attacker"]["pool"] += 1
            emit(g, False, records)
            mode = analyze(h, g)["events"][-1]
            assert mode["storedModeReturned"] is (None if replacement else True)
            assert mode["effectiveVulnerability"] == "unknown"
        print("PASS r533 S8 stored 2 to 4 to 2, replacement and concurrent temporary protection")
        for branch in ("attacker-tail", "attacker-exit"):
            for replacement in (None, "pool", "generation", "owner", "interval", "action"):
                records = review_rows()
                records = [records[0], records[3], row(3, False, branch, 140000), records[5]]
                records[1]["seq"] = 2
                records[3].update(seq=4, us=150000, registered=False)
                if branch == "attacker-tail":
                    records[2]["registered"] = False
                    records[2]["attacker"]["partner"] = 0
                else:
                    records[3]["attacker"].update(instance=0, allocation=0, controller=0)
                records[3]["attacker"]["partner"] = 0
                if replacement == "interval":
                    records[3]["interval"] += 1
                elif replacement == "action":
                    records[3]["attacker"]["instance"] += 1
                elif replacement:
                    records[3]["attacker"][replacement] += 1
                emit(g, False, records)
                mode = analyze(h, g)["events"][-1]
                assert mode["storedModeReturned"] is (None if replacement else True)
                assert mode["effectiveVulnerability"] == "unknown"
        print("PASS r533 S9 S10 stored-mode return after either performer leaves, replacement breaks history")
    print("PASS r533 paired reader checks both clock directions, distinct ends, losses, gaps, reuse and ordering")


if __name__=="__main__":
    test()
