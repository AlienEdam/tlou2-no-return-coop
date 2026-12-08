"""Join locally measured body setters and matrix stores to consecutive guest draws."""
from bisect import bisect_left, bisect_right
from collections import defaultdict
from itertools import accumulate
from math import dist


def same(a, b):
    return a is not None and b is not None and dist(a, b) <= .001


class WriterIntervals:
    def __init__(self, calls, recorded_sources, state_sources=()):
        self.state_sources = state_sources
        self.recorded_sources = recorded_sources
        self.groups = {}
        groups = defaultdict(list)
        for call in calls:
            groups[call["segment"], call["generation"]].append(call)
        for key, entries in groups.items():
            entries.sort(key=lambda c: c["beginUs"])
            self.groups[key] = ([c["beginUs"] for c in entries],
                                list(accumulate((c["endUs"] for c in entries),max)),entries)

    def between(self, previous, current):
        out = {"result": "writer capture unavailable", "calls": []}
        if current.segment[:-1] not in self.recorded_sources:
            return out
        out["result"] = "no matching matrix store"
        if not all(current.binding[1:3]) or previous.binding[1:3] != current.binding[1:3]:
            out["result"] = "draw binding changed"
            return out
        starts, latest_end, entries = self.groups.get((current.segment, current.gen), ([], [], []))
        calls = out["calls"] = [c for c in entries[bisect_left(latest_end,previous.us):bisect_right(starts,current.us)]
            if c["endUs"] >= previous.us and c["binding"][1:3] == current.binding[1:3]]
        if any(c["beginUs"] <= previous.us or c["endUs"] >= current.us or
               not previous.frame <= c["firstFrame"] <= c["lastFrame"] <= current.frame for c in calls):
            out["result"] = "call crosses a draw boundary"
            return out
        matrices = [c for c in calls if c["matrix"]]
        if len(matrices) > 1:
            out["result"] = "multiple matrix stores"
            return out
        if not matrices:
            return out
        matrix = matrices[0]
        if not (matrix["submittedInWorld"] and same(matrix["before"], previous.rig) and same(matrix["after"], current.rig)
                and same(matrix["submitted"], current.rig)):
            return out
        out.update(result="matrix store matches drawn step", matrixSite=matrix["site"],
                   matrixCallerRva=matrix["callerRva"])
        bodies = [c for c in calls if not c["matrix"] and c["beginUs"] <= matrix["endUs"]
                  and ("setterState" not in c or not same(c["before"], c["after"]))]
        if len(bodies) == 1:
            body = bodies[0]
            if (body["submittedInWorld"] and same(body["submitted"], body["after"])
                    and body["endUs"] < matrix["beginUs"] and body["binding"] == matrix["binding"]
                    and same(body["before"], previous.rig) and same(body["otherAtEntry"], previous.rig)
                    and same(body["after"], matrix["otherAtEntry"]) and same(body["after"], current.rig)):
                out.update(result="body setter and matrix store match drawn step", bodySite=body["site"],
                           bodyCallerRva=body["callerRva"])
        return out

    def step_state(self, previous, current, path):
        if current.segment[:-1] not in self.state_sources:
            return {}
        result = dict(atSetter=None, atMatrix=None, atDraw=current.draw_state)
        calls = path["calls"]
        if previous.binding != current.binding or any(c["binding"] != current.binding for c in calls):
            result["coverage"] = "binding changed in draw interval"
        elif path["result"] == "call crosses a draw boundary":
            result["coverage"] = "call crosses a draw boundary"
        else:
            def sample(c):
                return dict(site=c["site"], callerRva=c["callerRva"], beginUs=c["beginUs"], endUs=c["endUs"],
                            firstFrame=c["firstFrame"], lastFrame=c["lastFrame"], state=c.get("setterState"))
            bodies = [c for c in calls if not c["matrix"]]
            matrices = [c for c in calls if c["matrix"]]
            if "matrixSite" in path:
                result["atMatrix"] = sample(matrices[0])
            if "bodySite" in path:
                body, = [c for c in bodies if c["beginUs"] <= matrices[0]["endUs"]
                         and ("setterState" not in c or not same(c["before"], c["after"]))]
                result["atSetter"] = sample(body)
                result["coverage"] = "body setter and matrix match"
            elif bodies:
                result["coverage"] = "body setter observed, causal chain unresolved"
            elif result["atMatrix"]:
                result["coverage"] = "matrix matched, no body setter observed"
            else:
                result["coverage"] = "multiple matrix stores" if len(matrices)>1 else "no matching setter"
        return {"setterAttribution": result}


def peer_step(previous, current, prior_match, match):
    if not prior_match or not match or prior_match[1:] != match[1:]:
        return {"direction": "host draw unavailable"}
    before, after = dist(previous.rig, prior_match[0]), dist(current.rig, match[0])
    held = dist(previous.rig, match[0])
    delta = after-before
    return dict(direction="farther" if delta > .30 else "closer" if delta < -.30 else "within 0.30 m change",
                hostGeneration=match[1], hostBefore=prior_match[0], hostAfter=match[0],
                gapBeforeM=before, gapAfterM=after, gapHoldingGuestStillM=held,
                guestStepContributionM=after-held)
