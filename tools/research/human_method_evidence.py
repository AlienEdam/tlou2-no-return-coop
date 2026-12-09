"""Evaluate closed r356 and r348 human captures. Pass the pinned research readers and an offline selector fixture."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(TOOLS))
import enemy_motion
from human_animation_evidence import animation, binding, catalogue
from human_motion_method import prepare, production_positions, score_tracks


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def pinned(name, path, expected):
    data = path.read_bytes()
    if hashlib.sha256(data.replace(b"\r\n",b"\n")).hexdigest() != expected:
        raise ValueError(f"unexpected source for {name}")
    spec = importlib.util.spec_from_file_location(name,path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def save(path, obj):
    path.write_bytes((json.dumps(obj,sort_keys=True,indent=2,allow_nan=False)+"\n").encode("utf-8"))
    return digest(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("newer","earlier","owner-reader","human-reader","selector","out"):
        parser.add_argument("--"+arg,type=Path,required=True)
    opts = parser.parse_args()
    # Import the current role-aware scorer before loading either historical adapter.
    policy = pinned("owner_reader",opts.owner_reader,"7f86a56fac052d080ca2afe903454e0d4c36085a2f161c61f811c692bbfd66b2")
    helpers = pinned("human_reader",opts.human_reader,"d8aad9e4e3121803fa2e8ba140588e2ab3ac2b6d36b3ce445e450b381c3f7a67")
    if helpers.motion is not enemy_motion or policy.motion is not enemy_motion:
        raise ValueError("historical reader replaced the current scorer")
    clip_table = TOOLS.parent/"src/lib/method6/enemy/clip_packages.hpp"
    idx = catalogue(clip_table)
    for rev,folder,pids in (("r356",opts.newer,(6640,32540)),("r348",opts.earlier,(20092,50384))):
        out = opts.out/rev
        out.mkdir(parents=True,exist_ok=True)
        cap,statuses,trace,inputs = policy.read_run(folder,rev,pids)
        card = folder/"score/scorecard.json"
        base = json.loads(card.read_bytes())["summary"]["humanReplication"]
        keys = {tuple(r["target"]) for r in base["identity"]}
        if base["processes"] != {s:[v["processId"],v["processCreationFiletime"]] for s,v in statuses.items()}:
            raise ValueError("baseline and journals refer to different launches")
        files = {}
        if rev=="r356":
            a = animation(cap,keys,statuses,idx)
            files["animation"] = save(out/"animation.json",a)
            files["bindings"] = save(out/"bindings.json",binding(statuses))
        tracks = prepare(cap,keys,statuses["PC1"],trace,policy,helpers)
        poses = production_positions(tracks,opts.selector,out)
        result = score_tracks(tracks,poses,cap,base,helpers,rev=="r356")
        files["method"] = save(out/"method.json",result)
        print(rev, files)
        save(out/"receipt.json",dict(inputs=inputs,scorecardSHA256=digest(card),selectorSHA256=digest(opts.selector),
            catalogueSHA256=digest(clip_table),observationSHA256=digest(out/"source-positions.txt"),
            selectedSHA256=digest(out/"selected-positions.txt"),outputHashes=files,
            hostWriterRows=sum(cap.host_writer_rows.values()),
            guestWriterRows=sum(map(len,cap.writers.values())),gameplayIntervention=False))


if __name__=="__main__":
    main()
