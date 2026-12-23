"""Join a pair of archived leg-IK freeze dumps to the recorded partner and motion timeline.

The saved JobContext layout is specific to the r478 plugin. The trace digest and
both saved return addresses guard its interpretation. All clocks remain seat-local.
"""
import argparse
from collections import Counter, deque
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from freeze_ring import decode
from melee_trace import Trace

PLUGIN = "3c1160d0de46c6dbde4ee10602df8cf10e60e24585ae91add57857ab6e1a5e8c"
RETAIL = "5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31"
EXPRESSION = b"IsFinite(m_pCharacter->GetBoundFrame())"


def saved_stack(data, tid):
    if data[:4] != b"MDMP":
        raise ValueError("invalid minidump signature")
    count, directory = struct.unpack_from("<II", data, 8)
    streams = {kind: (size, rva) for kind, size, rva in
               struct.iter_unpack("<III", data[directory:directory + 12 * count])}
    _, table = streams[3]
    for index in range(struct.unpack_from("<I", data, table)[0]):
        entry = table + 4 + 48 * index
        if struct.unpack_from("<I", data, entry)[0] == tid:
            base, length, offset = struct.unpack_from("<QII", data, entry + 24)
            stack = data[offset:offset + length]
            if len(stack) != length:
                raise ValueError("truncated thread stack")
            return base, stack, sorted(streams)
    raise ValueError("asserting thread missing")


def finite_world(bits):
    """The retail check tests translation XYZ and all four rotation exponents."""
    if len(bits) != 8:
        raise ValueError("expected two four-lane vectors")
    return all(bits[i] & 0x7f800000 != 0x7f800000 for i in (0, 1, 2, 4, 5, 6, 7))


def checked_world(base, stack, failure):
    # The exception dispatcher saved an AMD64 CONTEXT on the worker stack.
    # Pair its RIP and RSP with the unwound failure frame before trusting RBP.
    contexts = []
    for pos in range(248, len(stack) - 7, 8):
        origin = pos - 248
        if (struct.unpack_from("<Q", stack, pos)[0] == failure["pc"]
                and struct.unpack_from("<Q", stack, origin + 152)[0] == failure["sp"]
                and struct.unpack_from("<I", stack, origin + 48)[0] & 0x100000):
            contexts.append(struct.unpack_from("<Q", stack, origin + 160)[0])
    if len(contexts) != 1:
        raise ValueError("missing or ambiguous exception context")
    # In the pinned retail image the world locator writes these 32 bytes
    # into the leg-IK frame. The immediately following checks consume them.
    offset = contexts[0] + 0x1e0 - base
    if not 0 <= offset <= len(stack) - 32:
        raise ValueError("world locator output not captured")
    return struct.unpack_from("<8I", stack, offset)


def observation(path):
    data = path.read_bytes()
    snapshot = json.loads(path.with_suffix(".json").read_bytes())
    if not all(text in data for text in (EXPRESSION, b"CharacterLegIkController::Update",
                                          b"character-leg-ik-controller.cpp",
                                          b"assert-line\x03\xd2\x00\x00\x01\xc4")):
        raise ValueError("assert metadata mismatch")
    for thread in snapshot["threads"]:
        frames = thread["frames"]
        sites = [(f["module"].lower().replace("noreturnstandalone.asi", "noreturncoop.asi"), f["rva"]) for f in frames]
        chain = [("tlou-ii.exe", rva) for rva in (0x1f46315, 0xdbb27a, 0x17b9ad6)]
        chain += [("noreturncoop.asi", rva) for rva in (0x19cdef, 0x192f4b)]
        start = next((i for i in range(len(sites)) if sites[i:i+len(chain)] == chain), None)
        if start is None:
            continue
        base, stack, streams = saved_stack(data, thread["tid"])
        frame = frames[start + 3]["sp"] - base
        if not 0 <= frame <= len(stack) - 0x310:
            raise ValueError("wrapper frame missing")
        job_type = struct.unpack_from("<I", stack, frame + 0x1e8)[0]
        handle, generation = struct.unpack_from("<QI", stack, frame + 0x1f0)
        subject = struct.unpack_from("<QI", stack, frame + 0x20)
        if subject != (handle, generation):
            raise ValueError("independent subject copies disagree")
        bits = checked_world(base, stack, frames[start])
        return dict(dump=path.name, digest=sha256(data).hexdigest(), thread=thread["tid"],
                    finiteWorld=finite_world(bits), worldBits=[f"{v:08x}" for v in bits],
                    marker=snapshot["gameFrameTick"], sample=snapshot["sampleTick"],
                    jobType=job_type, handle=handle, generation=generation,
                    rig=struct.unpack_from("<Q", stack, frame)[0],
                    body=struct.unpack_from("<Q", stack, frame + 0x40)[0], streams=streams)
    raise ValueError("pinned asserting call chain missing")


def motion(path):
    recent = deque()
    latest = 0
    last_write = None
    count = 0
    last_batch = 0
    for line in path.open("rb"):
        batch = json.loads(line)
        count += len(batch["draws"])
        last_batch = batch["batch"]
        if batch["writes"]:
            row = batch["writes"][-1]
            last_write = dict(us=row[2], actor=batch["actors"][row[0]][4:11], operands=row[8:13])
        if batch["draws"]:
            rows = [
                (r[2], batch["actors"][r[0]][4:11], r[3], r[4], r[5],
                 batch["labels"][r[9]], r[10]) for r in batch["draws"]]
            newest = max(r[0] for r in rows)
            latest = max(latest, newest)
            recent.append((newest, rows))
            while recent and recent[0][0] < latest - 2_000_000:
                recent.popleft()
    tail = [row for _, rows in recent for row in rows]
    if not tail:
        return dict(draws=count, lastBatch=last_batch, lastWrite=last_write)
    end = max(x[0] for x in tail)
    last_two = [x for x in tail if x[0] >= end - 2_000_000]
    groups = Counter((r[1][4], r[1][5], r[2], r[3], r[4] is not None, r[5], r[6] >= 0) for r in last_two)
    return dict(draws=count, lastBatch=last_batch, lastWrite=last_write, lastDraw=tail[-1],
                lastTwoSeconds=[dict(state=list(key), draws=n) for key,n in groups.items()])


def analyze(archive):
    guest = archive / "PC1"
    observations = [observation(f) for f in sorted(guest.glob("*.dmp"))]
    if len(observations) != 2:
        raise ValueError("expected two independent freeze samples")
    result = dict(dumps=observations, seats={})
    for seat in ("PC1", "PC3"):
        folder = archive / seat
        status = json.loads(next(folder.glob("*.status.json")).read_bytes())
        trace = Trace(next(folder.glob("*.trace.*.bin")), seat)
        if (trace.plugin != PLUGIN or trace.image != RETAIL
                or trace.pid != status["processId"] or trace.birth != int(status["processCreationFiletime"])):
            raise ValueError("build or process mismatch")
        ring = decode(next(folder.glob("*.freeze.*.bin")))
        info = dict(pid=trace.pid, oneWayMs=status["movementOneWayMs"],
                    traceEdges=len(trace.edges), traceLoss=trace.loss[:8],
                    retainedProcessTail=ring["processActivity"]["rows"][-1:],
                    snapshotExports={key:value for key,value in status["enemies"]["nativeEnemyCommands"].items()
                                     if "snapshotExports" in key},
                    flameSubmits=status["guestEnemyHits"]["hostStockFlameSubmits"],
                    doors=status["doorSync"], lastWaveEvents=status["assaultWaves"]["history"][-2:],
                    lastDeath=status["enemies"]["roster"]["deathSettlements"]["rows"][-1],
                    motion=motion(next(folder.glob("*.enemy-motion.*.jsonl"))))
        result["seats"][seat] = info
        if seat == "PC3":
            continue
        receipts = [((r.get("last") or {}).get("partner") or {}) for r in status["enemies"]["renderedStageReceipts"]]
        for obs in observations:
            matches = [r for r in receipts if (r.get("handle"), r.get("generation"), r.get("rig"), r.get("resolvedBody"))
                       == (obs["handle"], obs["generation"], obs["rig"], obs["body"])]
            if not matches:
                raise ValueError("no matching partner with all four fields")
            obs["partner"] = max(matches, key=lambda r:r["renderFrame"])
        info["lastWriter"] = status["enemies"]["copyEvaluationPasses"]["nativeWriters"][-1]
        subject = observations[0]
        bodies = {(sample["tick"], part["resolvedBody"], part["renderFrame"])
                  for receipt in status["enemies"]["renderedStageReceipts"]
                  for sample in (receipt.get("first"), receipt.get("last")) if sample
                  for part in (sample.get("partner"),) if part
                  if (part["handle"], part["generation"]) == (subject["handle"], subject["generation"])}
        info["recentBodyObservations"] = sorted(bodies)[-6:]
        info["finiteWriterPose"] = all(math.isfinite(v) for key in ("writtenBeforeRefresh","target","afterRefresh")
                                       for v in info["lastWriter"][key])
        info["lastWorkerEvents"] = [r for r in ring["events"]["rows"]
                                    if r["threadId"]==observations[0]["thread"]][-3:]
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    print(json.dumps(analyze(args.archive), indent=2))
