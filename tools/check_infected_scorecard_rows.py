"""Check the original serialized infected row bytes in two scorecards, including their Markdown rows."""
import argparse
import hashlib
import json
from pathlib import Path
import re


INFECTED = {"runner", "stalker", "clicker", "shambler", "other"}


def rows(folder):
    raw = (folder/"scorecard.json").read_bytes()
    parsed = json.loads(raw)
    start = re.search(rb'^  "rows": \[\r?$', raw, re.M)
    if start is None:
        raise ValueError("missing top-level scorecard rows")
    objects = re.findall(rb'^    \{\r?\n.*?^    \}', raw[start.end():], re.M | re.S)
    if [json.loads(o) for o in objects] != parsed["rows"]:
        raise ValueError("could not isolate the original serialized rows")
    result = {}
    for obj,r in zip(objects,parsed["rows"]):
        if r["archetype"] in INFECTED:
            key = (r["archetype"],r["family"])
            if key in result:
                raise ValueError("duplicate infected row")
            result[key] = obj
    lines = [line for line in (folder/"scorecard.md").read_bytes().splitlines(keepends=True)
             if any(line.startswith(b"| "+s.encode()+b" |") for s in INFECTED)]
    if not lines or not all(any(key[0]==kind for key in result) for kind in INFECTED):
        raise ValueError("incomplete infected row set")
    return result,lines


def compare(reference,candidate):
    old,old_md=rows(reference)
    new,new_md=rows(candidate)
    if old.keys()!=new.keys():
        raise ValueError("infected row set changed")
    for key in old:
        if old[key]!=new[key]:
            raise ValueError(f"infected JSON row changed: {key}")
    if old_md!=new_md:
        raise ValueError("infected Markdown rows changed")
    digest=lambda parts: hashlib.sha256(b"\n".join(parts)).hexdigest()
    return dict(jsonRows=len(old),markdownRows=len(old_md),jsonRowsSha256=digest(list(old.values())),
                markdownRowsSha256=digest(old_md))


if __name__ == "__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference",type=Path)
    cli.add_argument("candidate",type=Path)
    args=cli.parse_args()
    print(json.dumps(compare(args.reference,args.candidate),indent=2))
