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
        self.shown = {}
        self.shakes = {}
        self.slots = {}
        self.parts = {}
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

    def resolve_slots(self):
        """Apply one projection's slot evidence before attributing any request."""
        changes = {}
        for change in self.changes:
            changes.setdefault(change["slot"], []).append(change)
        openings = {}
        uncertain = set()
        for slot in self.parts.keys() | changes.keys():
            parts = self.parts.get(slot, [])
            updates = changes.get(slot, [])
            old, revision, request = self.slots.get(slot, (None, 0, None))
            seen = {part["identity"] for part in parts}
            if updates:
                update = updates[-1]
                key = (update["camera"], update["cue"], update["anchor"], update["target"])
                revision = update["revision"]
                conflict = (len(updates) != 1 or not revision or
                            old and (old[1:3] != (update["priorCue"], update["priorAnchor"]) or
                                     old[3] != key[3] or revision != self.slots[slot][1] + 1))
            elif len(seen) == 1:
                key, = seen
                revision += key != old
                conflict = False
            else:
                key, conflict = None, True
            if conflict or seen - {key}:
                # The final snapshot need not describe the earlier Apply.
                # Do not give its request to another slot by elimination.
                uncertain.update(k[:3] for k in seen)
                if key:
                    uncertain.add(key[:3])
                request = None
            elif updates or old != key:
                request = None
                if key[1] and key[3]:
                    openings.setdefault(key[:3], []).append(slot)
            self.slots[slot] = key, revision, request

        for match, orders in self.shakes.items():
            candidates = openings.get(match, [])
            if len(candidates) == len(orders) == 1 and match not in uncertain:
                slot, = candidates
                parts = self.parts.get(slot, [])
                key, revision, _ = self.slots[slot]
                if all(orders[0] < part["order"] for part in parts) and all(
                        orders[0] < change["order"] for change in changes.get(slot, [])):
                    self.slots[slot] = key, revision, orders[0]
            elif not candidates:
                # Identical reuse with no visible change cannot be distinguished
                # from continuation. Do not invent a new slot revision.
                for slot, (key, revision, _) in self.slots.items():
                    if key and key[:3] == match:
                        self.slots[slot] = key, revision, None
        for slot, parts in self.parts.items():
            key, revision, request = self.slots[slot]
            for part in parts:
                same = part.pop("identity") == key
                part.update(revision=revision if same else None, candidate=request if same else None)
        self.parts.clear()
        self.shakes.clear()
        self.contributions.clear()

    def resolve_owner(self, r, req, origin, via_mix, frame):
        """Keep the displayed request separate from the manager's next choice."""
        manager = r["manager"]
        token = (r["managerLife"], r["controller"], r["controllerLife"])
        prior_token = self.selections.get(manager)
        self.selections[manager] = token
        identity = token, r["selector"]
        stack = all(token) and r["known"] and r["stack"] and not (r["flags"] & 1)
        visible = stack and (r["matches"] or via_mix)
        previous = self.shown.pop(manager, None)
        if visible and r["selector"] and previous and previous[0] == identity:
            self.shown[manager] = previous
        if not req:
            return

        if "selected" not in req and origin and req["selector"] == r["pending"] != r["selector"]:
            # The manager accepted the request but the old camera can still be visible.
            req["waitingLife"] = r["managerLife"]
            self.requests[manager] = req
            return
        if not stack or not req["known"] or (req["selector"] and req["selector"] != r["selector"]):
            return
        if "selected" in req:
            if req["selected"] != identity:
                return
        elif req["returned"]:
            # An address reused with a different lifetime is ambiguous.
            if req["returned"] != r["controller"] or (
                    prior_token and prior_token[1] == token[1] and prior_token != token):
                return
        else:
            # Without a return address require a change of controller on the
            # same manager and an independently matching source and selector.
            if not origin or r["pending"] != r["selector"]:
                return
            frame["sourceCandidate"] = req["order"]
            if (not prior_token or not all(prior_token) or prior_token[0] != token[0] or
                    prior_token[1] == token[1] or req["selector"] != r["selector"]):
                return
            req["waitingLife"] = r["managerLife"]
        if visible:
            self.shown[manager] = identity, req
        elif r["selector"]:
            # A newly selected controller can precede its first matching pose.
            # Keep this proof only until that exact stack entry changes.
            req["selected"] = identity
            self.requests[manager] = req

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
                                     cue=r["cue"],anchor=r["anchor"],target=r["target"],
                                     priorCue=r["source"],priorAnchor=r["start"]))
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
        if site in ("set", "reset", "direct"):
            r = r.copy()  # Keep inferred selectors and lifetime state out of the raw evidence.
        if site in ("set", "reset", "direct", "animated", "lock", "shake", "controller-before", "controller-after", "script"):
            self.calls.append(r)
        if kind in ("setter", "impact") and site in ("set", "reset", "direct") and not r["skipped"] and r["manager"]:
            self.requests[r["manager"]] = r
        if site == "shake" and not r["skipped"] and r["known"]:
            match = r["destination"], r["cue"], r["anchor"]
            self.shakes.setdefault(match, []).append(order)
        if site == "contribution" and r["slot"]:
            part = dict(order=order, slot=r["slot"], cue=r["cue"], anchor=r["anchor"], scaleBits=r["scaleBits"],
                        before=r["beforeBits"], after=r["afterBits"],
                        identity=(r["destination"], r["cue"], r["anchor"], r["target"]))
            self.parts.setdefault(r["slot"], []).append(part)
            self.contributions.setdefault(r["parent"], []).append(part)
        if site == "post-mix":
            self.mixes[r["manager"]] = r, self.contributions.pop(r["parent"], [])
        if kind != "shown":
            return None
        self.resolve_slots()
        manager = r["manager"]
        req = self.requests.pop(manager, None)
        origin = False
        if req:
            # Manager() already double-checked the retained source, line and
            # pending selector on the completed projection. Never dereference
            # a caller's descriptor here or during the gameplay decision.
            origin = (req["source"] and req["source"] == r["sourceFunction"] and
                      req["line"] == r["sourceLine"] and r["managerLife"] and r["pending"] and
                      r["known"] and r["stack"] and req["known"])
            if "waitingLife" in req and (not origin or req["waitingLife"] != r["managerLife"] or
                                         req["selector"] != r["pending"]):
                req = None
            elif not req["selector"] and req["descriptor"] and origin:
                req["selector"] = r["pending"]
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
        self.resolve_owner(r, req, origin, via_mix, frame)
        if r["flags"] & 1:
            frame["source"] = "shared-death"
        elif manager in self.shown:
            owner = self.shown[manager][1]
            frame.update(source="controller" if r["matches"] else "controller-through-mixer",
                         winner=owner["order"], subject=owner["subject"] or None, seat=owner["seat"], target=owner["target"])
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
