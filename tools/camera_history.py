"""Index camera-history.v1 JSONL. Keep observations separate from possible causes."""
import argparse
import json
import struct
from pathlib import Path


def floats(values):
    return list(struct.unpack('<%df' % len(values), struct.pack('<%dI' % len(values), *values)))


def decode(path):
    with open(path, encoding="utf8") as f:
        header = json.loads(next(f))
        if header["schema"] != 1:
            raise ValueError("unknown camera history")
        keys = {k: header[k].split() for k in ("row", "impact", "detail")}
        previous = 0
        for line in f:
            if not line.endswith("\n"):
                yield {"incomplete": 1, "torn": True}
                break
            row = json.loads(line)
            if isinstance(row, dict):
                yield row
                continue
            e = dict(zip(keys["row"], row, strict=True))
            for k in ("impact", "detail"):
                e.update(zip(keys[k], e.pop(k), strict=True))
            if e["order"] <= previous:
                raise ValueError("camera orders repeated or reversed")
            previous = e["order"]
            yield e


class Screen:
    """All links are invalidated at loss, seat/room changes or ambiguous reuse."""
    def __init__(self):
        self.requests = {}
        self.bound = {}
        self.shakes = {}
        self.slots = {}
        self.contributions = {}
        self.mixes = {}
        self.inputs = []
        self.changes = []
        self.calls = []
        self.contacts = []
        self.selections = {}
        self.actions = {}
        self.scope = 0
        self.last = 0
        self.lost = 0
        self.seats = None

    def observe(self, r):
        order, site, kind = r["order"], r["site"], r["kind"]
        seats = tuple(r["seats"] + r["lives"])
        if (self.last and order != self.last + 1 or r["dropped"] != self.lost or
                self.scope and r["scope"] and self.scope != r["scope"] or
                all(seats) and self.seats and seats != self.seats):
            self.__init__()
        self.scope = r["scope"] or self.scope
        self.last, self.lost = order, r["dropped"]
        if all(seats):
            self.seats = seats
        if kind == "slot":
            self.changes.append(dict(order=order,slot=r["slot"],revision=r["revision"],camera=r["destination"],
                                     cue=r["cue"],anchor=r["anchor"],priorCue=r["source"],priorAnchor=r["start"]))
            prior = self.slots.get(r["slot"])
            key = (r["destination"], r["cue"], r["anchor"])
            if prior and prior[0] != key:
                self.slots[r["slot"]] = (key,prior[1]+1,None)
            return None
        if kind == "impact" and site == "binding":
            self.actions[(r["action"], r["generation"], r["move"])] = (r["episode"], r["wire"])
        key = r["action"], r["generation"], r["move"]
        if all(key) and key in self.actions:
            r["binding"] = self.actions[key]
            if site == "release":
                del self.actions[key]
        if kind in ("look", "block", "steer", "mouse", "assist") or site == "input":
            self.inputs.append(r)
        if r["contact"]:
            self.contacts.append(order)
        if site in ("set", "reset", "direct", "animated", "lock", "shake", "controller-before", "controller-after", "script"):
            self.calls.append(r)
        if kind in ("setter", "impact") and site in ("set", "reset", "direct") and not r["skipped"] and r["manager"]:
            self.requests[r["manager"]] = r
        if site == "shake" and not r["skipped"] and r["known"]:
            match = r["destination"], r["cue"], r["anchor"]
            self.shakes.setdefault(match, []).append(order)
        if site == "contribution" and r["slot"]:
            # A slot address is reusable. A unique compatible request is a
            # candidate, never proof from timing or identical cue alone.
            slot = r["slot"]
            match = r["destination"], r["cue"], r["anchor"]
            old, revision, request = self.slots.get(slot, (None, 0, None))
            pending = self.shakes.pop(match, [])
            if match != old or pending:
                revision += 1
                request = pending[0] if len(pending) == 1 else None
            self.slots[slot] = match, revision, request
            self.contributions.setdefault(r["parent"], []).append(
                dict(order=order, slot=slot, revision=revision, candidate=request, cue=r["cue"],
                     anchor=r["anchor"], scaleBits=r["scaleBits"], before=r["beforeBits"], after=r["afterBits"]))
        if site == "post-mix":
            self.mixes[r["manager"]] = r, self.contributions.pop(r["parent"], [])
        if kind != "shown":
            return None
        frame = dict(order=order, at=r["at"], frame=r["frame"], render=r["render"], manager=r["manager"],
                     camera=r["destination"], controller=r["controller"], generation=r["controllerLife"],
                     selector=r["selector"], next=r["next"], blend=floats([r["blendBits"], r["phaseBits"]]),
                     pose=r["afterBits"], forward=floats(r["forwardBits"]) if r["known"] else None,
                     local=floats(r["localBits"]) if r["flags"] & 2 else None,
                     partner=floats(r["partnerBits"]) if r["flags"] & 4 else None,
                     sticks=[floats(r["axesBits"][2*i:2*i+2]) if r["flags"] & (8 << i) else None for i in range(2)],
                     mouseObserved=bool(r["flags"] & 64), inputOrders=[x["order"] for x in self.inputs],
                     rawMouse=[floats(x["axesBits"][:2]) for x in self.inputs if x["kind"] == "mouse" and x["flags"] == 1],
                     look=[dict(pad=x["pad"], locked=x["result"], order=x["order"]) for x in self.inputs
                           if x["kind"] == "look" and x["flags"] & 1],
                     steering=[dict(index=x["destination"], turn=floats([x["scaleBits"]])[0]) for x in self.inputs
                               if x["kind"] == "steer" and x["flags"] & 1],
                     blocked=[dict(controller=x["controller"], blocked=x["result"]) for x in self.inputs if x["kind"] == "block"],
                     source="unknown", winner=None, subject=None)
        # The look-command result is the effective camera bit, not an
        # inference from a script request. A missing query is unknown.
        frame["effectiveLookMask"] = {str(x["pad"]): x["locked"] for x in frame["look"]}
        frame.update(scope=r["scope"], host=r["host"], run=r["run"], room=r["encounter"],
                     seats=r["seats"], lives=r["lives"], managerLife=r["managerLife"],
                     inputPad=r["pad"], controllerPose=r["beforeBits"], directors=[r["context"], r["director"]],
                     overrideView=r["overrideView"], shownValid=bool(r["known"]))
        frame["slotChanges"] = self.changes
        frame["contacts"] = self.contacts
        frame["requests"] = []
        for x in self.calls:
            seat = x["seat"]
            if x["site"] == "animated" and not seat and x["target"]:
                if x["target"] == r["context"] and r["context"] != r["director"]:
                    seat = 1
                elif x["target"] == r["director"] and r["context"] != r["director"]:
                    seat = 2
            explicit = x["site"] in ("shake", "set", "reset", "direct")
            target_camera = x["destination"] if explicit and x["destination"] < 2 else None
            if x["site"] in ("set","direct","reset") and x["manager"] == r["manager"]:
                target_camera = r["destination"]
            frame["requests"].append(dict(order=x["order"], site=x["site"], caller=x["caller"], seat=seat,
                actor=x["subject"], target=x["target"], camera=target_camera, manager=x["manager"],
                selector=x["selector"], descriptor=x["descriptor"], director=x["target"] if x["site"] == "animated" else None,
                cue=x["cue"], anchor=x["anchor"], scaleBits=x["scaleBits"], controller=x["controller"],
                action=x["action"], generation=x["generation"], move=x["move"], roles=x["roles"],
                episode=x["episode"], wire=x["wire"], thread=x["thread"],
                binding=x.get("binding"), hit=x["hit"], role=x["tested"], event=x["eventRow"],
                reason=x["reason"], blocked=bool(x["skipped"]), result=x["result"] if x["known"] else None))
        self.inputs.clear()
        self.changes, self.calls, self.contacts = [], [], []
        manager = r["manager"]
        token = (r["managerLife"], r["controller"], r["controllerLife"])
        req = self.requests.pop(manager, None)
        prior_token = self.selections.get(manager)
        self.selections[manager] = token
        if req and req.get("waitingLife", r["managerLife"]) != r["managerLife"]:
            req = None
        if req:
            self.bound.pop(manager, None)
            # A retained source and the top controller must corroborate the
            # exact returned object or the pending selector/source tuple.
            same_source = (req["source"] and req["source"] == r["sourceFunction"] and
                           req["line"] == r["sourceLine"] and r["pending"] and r["pending"] == r["selector"])
            exact = req["returned"] and req["returned"] == r["controller"]
            if all(token) and r["stack"] and req["known"] and (not req["selector"] or req["selector"] == r["selector"]):
                if exact and (not prior_token or prior_token == token or prior_token[1] != token[1]):
                    self.bound[manager] = (token, req)
                elif same_source:
                    frame["sourceCandidate"] = req["order"]
                    if prior_token and prior_token != token and all(prior_token) and req["selector"] == r["selector"]:
                        self.bound[manager] = (token, req)
            # A deferred selector can reach the stack on a later projection.
            # Only follow it while the manager still reports the same origin,
            # pending selector and lifetime. A later request supersedes it.
            waiting = (manager not in self.bound and req["source"] and req["source"] == r["sourceFunction"]
                       and req["line"] == r["sourceLine"] and req["selector"]
                       and req["selector"] == r["pending"] and r["pending"] != r["selector"]
                       and r["managerLife"] and r["known"] and r["stack"] and req["known"])
            if waiting and req.get("waitingLife", r["managerLife"]) == r["managerLife"]:
                req["waitingLife"] = r["managerLife"]
                self.requests[manager] = req
        if manager in self.bound and self.bound[manager][0] != token:
            del self.bound[manager]
        mixed = self.mixes.get(manager)
        self.mixes.clear()
        if mixed:
            mix, parts = mixed
            frame["mix"] = dict(order=mix["order"], camera=mix["destination"], before=mix["beforeBits"],
                                after=mix["afterBits"], contributions=parts,
                                matchesProjection=bool(r["known"] and mix["afterBits"] and r["afterBits"] and
                                                       mix["afterBits"][:2] == r["afterBits"][:2]))
        via_mix = bool(mixed and frame["mix"]["matchesProjection"] and r["beforeBits"] and
                       mixed[0]["beforeBits"] and mixed[0]["beforeBits"][:2] == r["beforeBits"][:2])
        if r["flags"] & 1:
            frame["source"] = "shared-death"
        elif r["known"] and r["stack"] and (r["matches"] or via_mix) and manager in self.bound:
            req = self.bound[manager][1]
            frame.update(source="controller" if r["matches"] else "controller-through-mixer",
                         winner=req["order"], subject=req["subject"] or None, seat=req["seat"], target=req["target"])
        elif r["stack"] and r["known"]:
            frame["source"] = "stack" if r["matches"] else "blended-or-unresolved"
        return frame


def index(path, frames=None):
    screen = Screen()
    footer = {}
    windows, bindings = {}, {}
    last = first = previous = lost = 0
    transitions = []
    gaps, losses = [], []
    for row in decode(path):
        if "order" not in row:
            footer = row
            continue
        footer = {}
        at = row["at"]
        first = first or at
        if previous and previous + 1 != row["order"]:
            gaps.append((last, at, row["order"] - previous - 1))
        if row["dropped"] > lost:
            losses.append((last, at, row["dropped"] - lost))
        previous, last, lost = row["order"], max(last, at), max(lost, row["dropped"])
        if row["trigger"] and row["kind"] == "impact" and row["site"] not in ("swing","release","binding"):
            transitions.append((row["scope"],at,previous))
        frame = screen.observe(row)
        if frame and frames:
            frames.write(json.dumps(frame, separators=(",", ":")) + "\n")
        scope, kind, site = row["scope"], row["kind"], row["site"]
        act = (scope, row["action"], row["generation"], row["move"])
        route = "poll" if kind == "poll" else "wire"
        episode = row["episode"]
        key = (scope, route, episode)
        if kind == "impact" and row["seat"] == 2 and site == "binding" and row["direction"] == 1:
            bindings[act] = key
        if kind == "impact" and row["seat"] == 2 and site in ("swing", "release", "binding"):
            if act in bindings:
                key = bindings[act]
            elif not episode or row["direction"] != 1:
                key = (scope, "native", act[1:])
        elif kind not in ("wire", "poll", "handback"):
            continue
        if key not in windows:
            windows[key] = dict(scope=scope, run=row["run"], room=row["encounter"], host=row["host"],
                                route=key[1], episode=key[2], start=at, firstOrder=previous,
                                release=None, messages=[], transitions=[], last=at)
        w = windows[key]
        w["last"] = max(at, w["last"])
        if not row["release"] and site in ("swing", "binding"):
            w["release"] = None
        if row["move"] and row["move"] not in w.setdefault("moves", []):
            w["moves"].append(row["move"])
        if row["action"] and row["generation"]:
            identity = [row["action"], row["generation"], row["move"]]
            if identity not in w.setdefault("actions", []):
                w["actions"].append(identity)
        if row["wire"] and row["wire"] not in w["messages"]:
            w["messages"].append(row["wire"])
        if site != "swing" or kind != "impact":
            w["transitions"].append(previous)
        if row["release"]:
            w["release"] = at
            if act in bindings:
                del bindings[act]
    if footer.get("lost", 0) > lost:
        losses.append((last, footer.get("at", last), footer["lost"] - lost))
    through = max(last, footer.get("at", 0))
    # Keep orphan contacts/requests even if the original wire or cast was unavailable.
    spans = list(windows.values())
    orphan = {}
    for scope,at,order in transitions:
        if any(w["scope"] == scope and w["start"]-500 <= at <= w["last"]+1500 for w in spans):
            continue
        if scope not in orphan or orphan[scope]["last"] + 1500 < at:
            w = dict(scope=scope,route="unbound",episode=None,start=at,firstOrder=order,
                     release=None,messages=[],transitions=[],last=at)
            orphan[scope] = w
            windows[scope,"unbound",order] = w
        orphan[scope]["last"] = at
        orphan[scope]["transitions"].append(order)
    for w in windows.values():
        a, b = max(0, w["start"] - 500), w["last"] + 1500
        w["fromMs"], w["throughMs"] = a, b
        w["sequenceGaps"] = sum(n for lo, hi, n in gaps if lo >= a and hi <= b)
        w["writerDrops"] = sum(n for lo, hi, n in losses if lo <= b and hi >= a)
        w["overwrites"] = footer.get("overwritten", 0)
        w["leadTruncated"] = first > a and w["firstOrder"] == 1
        w["tailCovered"] = through >= b
        w["closed"] = bool(w["release"] and not w["leadTruncated"] and w["tailCovered"] and not w["sequenceGaps"] and
                           not w["writerDrops"] and not w["overwrites"] and not footer.get("errors"))
    return dict(windows=list(windows.values()), lastOrder=previous, fileClosed=bool(footer.get("ending")),
                incomplete=not footer.get("ending") or bool(footer.get("incomplete")), footer=footer)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("history", type=Path)
    ap.add_argument("output", type=Path)
    args = ap.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with (args.output / "frames.jsonl").open("w", encoding="utf8") as out:
        result = index(args.history, out)
    (args.output / "windows.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
