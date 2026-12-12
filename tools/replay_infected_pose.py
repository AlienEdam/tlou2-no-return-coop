"""Score consecutive ordinary guest runs and replay their observed animation job times."""
import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict, deque
import csv
import gzip
import json
import math
from pathlib import Path
import subprocess

from replay_infected_timing import batches, delta, file_sha256, quantiles


def timeline(path):
    lives = defaultdict(dict)
    for batch in batches(path):
        roots = {row["draw"]: row for row in batch.get("hostRootDraws", ())}
        for render in batch.get("infectedRenderDraws", ()):
            i = render["draw"]
            draw = batch["draws"][i]
            actor = batch["actors"][draw[0]]
            if actor[9] in ("human", "untyped") or actor[10]:
                continue
            # The renderer can rotate body and model buffers during ordinary play.
            # The signed identity, generation, live handle, rig and journal segment own the track.
            key = (*actor[:10], actor[12], actor[13], actor[15])
            frame = draw[1]
            old = lives[key].get(frame)
            if old is None or old[0][2] < draw[2]:
                lives[key][frame] = draw, roots.get(i, {}), render
    return lives


def job(render):
    sources = [kind for kind in ("host", "held", "stock") if render[kind + "Jobs"]]
    return "+".join(sources) if sources else "unknown"


def change(step, elapsed):
    if step < 0:
        return "backwards"
    if step == 0:
        return "repeat"
    return "jump" if step > elapsed + 20000 else "advance"


def score(path, exe, out):
    lives = timeline(path)
    counts, owners, routes, jobs, transitions = (Counter() for _ in range(5))
    sizes = defaultdict(list)
    tape, selected, audit = [], [], []
    for life, (key, frames) in enumerate(lives.items(), 1):
        anchor = next((r["clock"] for _, _, r in frames.values() if r["clock"]), 0)
        # Host IDs are multiplexed across bodies. Count only samples witnessed on this life.
        samples = sorted({delta(mark[1], anchor) for _, _, r in frames.values()
                          for mark in (r["stored"], r["drawn"]) if mark and mark[2]})
        last_mark = None
        window = deque(maxlen=5)
        previous_index = None
        for frame, (d, h, r) in sorted(frames.items()):
            now = d[2]
            if window and (frame != window[-1][0] + 1 or not 0 < now-window[-1][1] <= 125000):
                window.clear()
            visible = bool(d[3] and d[4] and d[5])
            owner = h.get("owner", "unobserved")
            owners[owner] += 1
            timing = h.get("timing", {})
            stamped = timing.get("bodyCaptureUs") is not None
            matched = owner == "ordinary" and timing.get("mode") == "matched"
            if matched:
                routes[h.get("pose", "unknown") + (" submitted" if stamped else " unconfirmed")] += 1
            if timing.get("handbackStepM") is not None:
                sizes["handbackM"].append(timing["handbackStepM"])
            eligible = visible and matched and not h.get("resetMask", 0)
            if not eligible:
                window.clear()
            source = job(r)
            mark = r["stored"]
            if mark and last_mark and mark[0] > last_mark[0] and eligible:
                interval = delta(mark[1], last_mark[1])
                if interval > 0:
                    sizes["observedStoreSpacingUs"].append(interval)
            if mark or not eligible:
                last_mark = mark if eligible else None
            index = None
            if eligible and stamped and r["clock"] and source in ("host", "held") and r["hostJobs"] + r["heldJobs"] == 1:
                index = len(tape)
                tape.append((life, frame, now, r["clock"]))
            if eligible:
                window.append((frame, now, d[5], r, index))
            if len(window) == 5:
                span = now - window[0][1]
                _, prev_us, prev_pos, prev, prev_index = window[-2]
                dt = now - prev_us
                if 0 < dt <= 125000 and 0 < span <= 250000 and math.dist(window[0][2], d[5])*1e6 >= 1.5*span:
                    counts["runningPairs"] += 1
                    counts["runningUs"] += dt
                    sizes["frameUs"].append(dt)
                    sizes["rootM"].append(math.dist(prev_pos, d[5]))
                    if r["yaw"] is not None and prev["yaw"] is not None:
                        sizes["yawDegrees"].append(abs((r["yaw"] - prev["yaw"] + 180) % 360 - 180))
                    jobs[source] += 1
                    transitions[job(prev) + " to " + source] += 1
                    a, b = prev["drawn"], r["drawn"]
                    if a and b and a[2] and b[2]:
                        counts["knownMarkedPairs"] += 1
                        counts["sameEndpoint"] += a[0] == b[0]
                        if b[0] > a[0]:
                            lo, hi = delta(a[1], anchor), delta(b[1], anchor)
                            omitted = max(0, bisect_left(samples, hi) - bisect_right(samples, lo))
                            counts["passedWitnessedEndpoints"] += omitted
                            counts["pairsPassingEndpoints"] += omitted > 0
                    if index is not None and prev_index is not None and previous_index == prev_index:
                        selected.append((prev_index, index, dt))
                    audit.append((life, key[9], frame, now, dt, sizes["rootM"][-1],
                                  None if r["yaw"] is None or prev["yaw"] is None else sizes["yawDegrees"][-1],
                                  job(prev), source, r["arrival"], r["arrivals"], a[0] if a else None,
                                  b[0] if b else None, r["clock"] or None, timing.get("bodyCaptureUs"),
                                  h.get("pose"), timing.get("handbackStepM"), prev_index, index))
            previous_index = index
    stem = path.name.split(".")[2]
    input_file, output_file = (out / (stem + suffix) for suffix in (".txt", ".out"))
    input_file.write_text("".join("%d %d %d %d\n" % row for row in tape))
    subprocess.run([exe, "locomotion-pose-replay", input_file, output_file], check=True)
    shown = [int(x) for x in output_file.read_text().splitlines()]
    if len(shown) != len(tape):
        raise ValueError("incomplete compiled pose replay")
    with gzip.open(out / (stem+"-running.csv.gz"), "wt", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(("life","kind","guestFrame","guestUs","elapsedUs","rootM","yawDegrees",
                         "previousJob","currentJob","arrival","arrivalCount","previousEndpoint","currentEndpoint",
                         "observedClock","bodyCaptureUs","rootMode","handbackStepM","observedAdvanceUs","replayedAdvanceUs"))
        for *fields, a, b in audit:
            comparable = a is not None and b is not None
            writer.writerow((*fields, tape[b][3]-tape[a][3] if comparable else None,
                             shown[b]-shown[a] if comparable else None))
    if not lives:
        return {"infectedLives": 0}
    phase = {}
    for name, times in (("observed", [row[3] for row in tape]), ("replayed", shown)):
        events = Counter()
        jumps = []
        total_us = 0
        for a, b, dt in selected:
            step = times[b] - times[a]
            label = change(step, dt)
            events[label] += 1
            if label == "jump":
                jumps.append(step)
            total_us += dt
        phase[name] = dict(events=events, seconds=total_us/1e6, jumpsUs=quantiles(jumps),
                           jumpsPerSecond=events["jump"]*1e6/total_us if total_us else None)
    errors = [tape[i][3]-shown[i] for _,i,_ in selected]
    return dict(extraPoseLagUs=quantiles(errors), yawOver20deg=sum(x>20 for x in sizes["yawDegrees"]),
                infectedTracks=len(lives), owners=owners, matchedDraws=routes, counts=counts,
                sizes={k:quantiles(v) for k,v in sizes.items()}, jobs=jobs, transitions=transitions,
                rootOver35cm=sum(x>.35 for x in sizes["rootM"]), phase=phase)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    manifest = json.loads((args.session/"manifest.json").read_bytes())
    results = {}
    for item in manifest["machines"]["PC1"]["files"]:
        if ".enemy-motion." not in item["path"]:
            continue
        path = args.session/"PC1"/item["path"]
        if file_sha256(path) != item["sha256"]:
            raise ValueError(f"archive hash mismatch for {path.name}")
        results[path.name] = score(path, args.fixture.resolve(), args.output)
    (args.output/"score.json").write_text(json.dumps(results, indent=2)+"\n")


if __name__ == "__main__":
    main()
