"""Score r342 B with the release selector and r345's preregistered independent clock and owner masks."""
import argparse
import importlib.util
import json
import subprocess
from pathlib import Path

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("research", "session", "exe", "out"):
        parser.add_argument("--"+arg, type=Path, required=True)
    args = parser.parse_args()
    spec = importlib.util.spec_from_file_location("archived_r345_scorer", args.research)
    research = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(research)
    rev, session, guest, host = research.RUNS["B"]
    if args.session.name != session:
        raise ValueError("r342 run B archive required")
    cap, statuses, trace, sources = research.read_run(args.session, rev, (guest,host))
    args.out.mkdir(parents=True, exist_ok=True)
    obs = args.out / "received-draws.tsv"
    poses = args.out / "production-poses.tsv"
    class Observations:
        def __init__(self):
            self.reset = True
            self.pos = self.age = self.at = None
        def sample(self, d):
            stale = d.wire is not None and d.age > 150
            expired = self.at is not None and self.age*1000 + d.us-self.at > 150000
            if stale or expired:
                self.reset = True
                self.pos = self.at = self.age = None
            observe = False
            if d.wire is not None and 0 <= d.age <= 150:
                renewed = self.age is not None and (d.age < self.age or d.age*1000+16000 < self.age*1000+d.us-self.at)
                observe = self.pos != d.wire or renewed
                self.pos, self.age, self.at = d.wire, d.age, d.us
            print(int(self.reset), int(observe), int(d.us), max(0,int(d.age))*1000, *(d.wire or (0,0,0)), file=stream)
            self.reset = False
            return self.pos, self.pos
    research.ReceivedRoot = Observations
    with obs.open("w", encoding="ascii") as stream:
        research.actor_rows("B",cap,statuses,trace)
    subprocess.run([str(args.exe), "host-motion-replay", str(obs), str(poses)], check=True)
    class Production:
        def sample(self, draw):
            line = next(results).split()
            if line == ["missing"]:
                return None, None
            if len(line) != 6:
                raise ValueError("incomplete production readback")
            return tuple(map(float,line[:3])), tuple(map(float,line[3:]))
    research.ReceivedRoot = Production
    with poses.open(encoding="ascii") as results:
        rows, *_ = research.actor_rows("B",cap,statuses,trace)
        if next(results,None) is not None:
            raise ValueError("surplus readbacks")
    totals = {}
    for kind, minimum, actual in (("runner",225000,226256),("stalker",60000,60111)):
        selected = [r for r in rows if r["kind"] == kind]
        totals[kind] = t = {k:sum(r[k] for r in selected) for k in ("actualMs","actualOver5Ms","modelMs","modelOver2Ms","modelOver5Ms","unknownMs","protectedMs")}
        if not (abs(t["actualMs"]-actual)<20 and t["modelMs"]>minimum and t["modelOver5Ms"]==0 and t["actualOver5Ms"]>20000):
            raise ValueError(f"{kind} failed preregistered replay: {t}")
    receipt = dict(build=(Path(__file__).resolve().parents[1]/"VERSION").read_text().strip(),inputs=sources,executableSha256=research.digest(args.exe),researchSha256=research.digest(args.research),
                   observationSha256=research.digest(obs),outputSha256=research.digest(poses),totals=totals,occurrences=rows,
                   protected="archived native/signed pose",gameplayMeasured=False)
    (args.out/"run-b-replay.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print("PASS r347 archived run B production host trajectory, both archetypes at zero over five metres")
    print(json.dumps(totals))
if __name__ == "__main__":
    main()
