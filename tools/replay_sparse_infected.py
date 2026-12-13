"""Replay witnessed wide command brackets through the compiled ordinary infected job."""
import argparse
import json
import subprocess
from pathlib import Path

from replay_infected_pose import timeline
from replay_infected_timing import delta


def run_case(exe, folder, name, span, rows):
    tape = folder / (name + ".in")
    result = folder / (name + ".out")
    tape.write_text(str(span) + "\n" + "".join(
        f"{frame} {elapsed} {target} {int(available)}\n"
        for frame, elapsed, target, available, _ in rows))
    subprocess.run([exe, "infected-sparse-bracket", tape, result], check=True)
    jobs = [list(map(int, line.split())) for line in result.read_text().splitlines()]
    if [r[0] for r in jobs] != [r[0] for r in rows]:
        raise ValueError("native replay dropped a draw")

    def score(stamps):
        steps = [b-a for a, b in zip(stamps, stamps[1:])]
        return dict(peakUs=max(steps), repeats=steps.count(0),
                    jumps=sum(step > row[1]+20000 for step, row in zip(steps, rows[1:])))
    return dict(spanUs=span, archive=score([r[-1] for r in rows]), fixture=score([j[1] for j in jobs]),
                bracketBlends=sum(j[3] for j in jobs), rows=rows, jobs=jobs)


def replay(path, audit, exe, out):
    lives = timeline(path)
    results = {}
    for event in audit["jumps"]:
        end = event["frame"]
        old, new = (row[4] for row in event["window"][-2:])
        if not old or not new:
            continue
        span = delta(new[1], old[1])
        if not 150000 < span <= 250000:
            continue
        frames = next(f for key, f in lives.items() if key[9] == event["kind"] and
                      key[5] == event["occurrence"] and end in f and f[end][2]["drawn"] == new)
        first = end-1
        while first-1 in frames and frames[first-1][2]["drawn"] == old and frames[first-1][1].get("owner") == "ordinary":
            first -= 1
        stores = [frame for frame in range(first,end) if frames[frame][2]["stored"] == new]
        if not stores:
            continue
        rows = []
        for frame in range(first, end+1):
            d, h, r = frames[frame]
            stamp = h.get("timing",{}).get("bodyCaptureUs")
            if stamp is None or h.get("owner") != "ordinary" or not r["clock"]:
                break
            elapsed = d[2]-frames[frame-1][0][2] if frame-1 in frames else 16000
            rows.append((frame, elapsed, min(span,max(0,delta(stamp,old[1]))),
                         frame > min(stores), delta(r["clock"],old[1])))
        if not rows or rows[-1][0] != end:
            continue
        result = run_case(exe, out, str(end), span, rows)
        result.update(occurrence=event["occurrence"], firstUpperStore=min(stores), sequence=[old[0],new[0]])
        results[str(end)] = result
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("journal","audit","exe","output"):
        parser.add_argument(field,type=Path)
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    results=replay(args.journal,json.loads(args.audit.read_bytes()),args.exe.resolve(),args.output)
    controls={}
    for span in (150000,250000,250001):
        rows=[(1000,16000,0,False,0),(1001,16000,16000,True,0),(1002,16000,32000,True,0)]
        result=run_case(args.exe.resolve(),args.output,"control-"+str(span),span,rows)
        if bool(result["bracketBlends"]) != (span<=250000):
            raise ValueError(f"unexpected masked bracket admission at {span} us")
        controls[span]=result
    (args.output/"result.json").write_text(json.dumps(dict(events=results,controls=controls),indent=2)+"\n")


if __name__ == "__main__":
    main()
