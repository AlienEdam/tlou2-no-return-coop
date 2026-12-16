"""Read a partner-input incident. Optionally print one joint throughout both draw histories."""
import argparse
import base64
import ctypes
import json
import struct
from pathlib import Path


def attachment(record, name):
    item = record[name]
    packed = base64.b64decode(item["base64"], validate=True)
    size = item["bytes"]
    if not 0 <= size <= 48 * 1024 * 1024:
        raise ValueError("attachment size")
    if item["encoding"] == "raw":
        if len(packed) != size:
            raise ValueError("raw attachment length")
        return packed
    if item["encoding"] != "xpress":
        raise ValueError("unknown attachment encoding")
    api = ctypes.WinDLL("cabinet", use_last_error=True)
    handle = ctypes.c_void_p()
    if not api.CreateDecompressor(3, None, ctypes.byref(handle)):
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        raw = ctypes.create_string_buffer(size)
        written = ctypes.c_size_t()
        if not api.Decompress(handle, packed, ctypes.c_size_t(len(packed)), raw, ctypes.c_size_t(size), ctypes.byref(written)):
            raise ctypes.WinError(ctypes.get_last_error())
        if written.value != size:
            raise ValueError("decompressed attachment length")
        return raw.raw
    finally:
        api.CloseDecompressor(handle)


def rows(record, name, header, stride):
    data = attachment(record, name)
    cursor = 0
    previous = None
    while cursor < len(data):
        fields = header.unpack_from(data, cursor)
        count = fields[4] if name == "animationPackets" else fields[-1]
        cursor += header.size
        end = cursor + count * stride
        if end > len(data) or not count:
            raise ValueError("incomplete history row")
        payload = memoryview(data)[cursor:end]
        if name == "poseBanks":
            if fields[-2] & 0x80000000:
                if previous is None or len(previous) != len(payload):
                    raise ValueError("missing reference pose")
                payload = bytes(a ^ b for a, b in zip(previous, payload))
                fields = (*fields[:-2], fields[-2] & 0x7fffffff, count)
            previous = payload
        yield fields, payload
        cursor = end


def read_triggers(path):
    """Recover committed pages even if no incident JSON finished writing."""
    with Path(path).open("rb") as journal:
        for _ in range(16):
            page = journal.read(4096)
            if len(page) < 4:
                break
            length, = struct.unpack_from("<I", page)
            if not 0 < length <= len(page) - 4:
                continue
            try:
                yield json.loads(page[4:4 + length])
            except (ValueError, UnicodeError):
                continue


def raw_item(data):
    return dict(bytes=len(data), encoding="raw", base64=base64.b64encode(data).decode("ascii"))


class IdentityMismatch(ValueError):
    pass


def read_incident(path, trigger_order=None):
    """Resolve the local snapshot, clipping every stream to this trigger."""
    path = Path(path)
    if path.suffix == ".triggers":
        record = next((r for r in read_triggers(path) if r["trigger"]["order"] == trigger_order), None)
        if record is None:
            raise ValueError("no committed trigger with that order")
        prefix = path.stem
    else:
        record = json.loads(path.read_bytes())
        prefix = path.stem.rsplit(".", 1)[0]
    hit = record["trigger"]
    order = record.get("historyOrder", hit["order"])
    if type(order) is not int or order <= 0:
        raise ValueError("invalid history order")
    start, end = max(0, hit["uptimeMs"] - 2000), hit["uptimeMs"]
    coverage = record["coverage"] = dict(startMs=start, endMs=end, throughOrder=hit["order"])

    def unavailable(reason):
        coverage["warning"] = f"history unavailable ({reason})"
        record.update(history=[], animationPackets=raw_item(b""), poseBanks=raw_item(b""))
        return record

    base = record
    if order != hit["order"] or path.suffix == ".triggers":
        try:
            base = json.loads(path.with_name(f"{prefix}.{order}.json").read_bytes())
        except (OSError, ValueError):
            return unavailable("missing or truncated file")
        if (base["trigger"]["order"] != order or base.get("historyOrder") != order
                or any(base[key] != record[key] for key in ("life", "generation", "handle", "room", "frame"))
                or base.get("requestedLook") != record.get("requestedLook")):
            raise IdentityMismatch("unrelated partner history")
    if not all(name in base for name in ("history", "animationPackets", "poseBanks")):
        return unavailable("snapshot omitted or incomplete")
    anchor = base["trigger"]
    coverage.update(snapshotMs=anchor["uptimeMs"], snapshotOrder=order)
    if order < hit["order"] or anchor["uptimeMs"] < end:
        coverage["missingTail"] = dict(afterOrder=order, afterMs=anchor["uptimeMs"],
                                       throughOrder=hit["order"], throughMs=end)
    if anchor["uptimeMs"] > end:
        coverage["missingHeadMs"] = min(2000, anchor["uptimeMs"] - end)
    observed = []
    # Addresses can change within a life. Do not mix operands from different
    # addresses, even when a same-frame companion arrived after relocation.
    relocated = {"samples": 0, "poseBanks": 0}
    if anchor["actor"] != hit["actor"]:
        if not (record["life"] and record["handle"] and record["generation"]):
            raise IdentityMismatch("unverified address change")
        coverage["snapshotActor"] = anchor["actor"]

    def include(tick, serial, other_address=None):
        if not (start <= tick <= end and 0 < serial <= hit["order"]):
            return False
        if other_address:
            relocated[other_address] += 1
            return False
        observed.append((tick, serial))
        return True

    samples = []
    for row in base["history"]:
        other = "samples" if row["actor"] not in (0, hit["actor"]) else None
        if include(row["uptimeMs"], row["order"], other):
            samples.append(row)
    record["history"] = samples
    for name, header, stride, index in (("animationPackets", struct.Struct("<4Q2I"), 1, 3),
                                        ("poseBanks", struct.Struct("<6Q2I"), 48, 5)):
        kept = bytearray()
        try:
            # Decode every delta against its original predecessor, then expose
            # only self-contained raw rows that belong to this trigger.
            for fields, payload in rows(base, name, header, stride):
                if fields[0] != record["life"]:
                    raise IdentityMismatch("unrelated attachment")
                other = name if name == "poseBanks" and fields[3] != hit["actor"] else None
                if include(fields[1], fields[index], other):
                    kept.extend(header.pack(*fields))
                    kept.extend(payload)
        except IdentityMismatch:
            raise
        except (ValueError, OSError, struct.error, KeyError):
            return unavailable("incomplete attachment")
        record[name] = raw_item(kept)
    if any(relocated.values()) or "snapshotActor" in coverage:
        coverage["excludedOtherAddresses"] = relocated
    if observed:
        coverage.update(firstSample=min(observed), lastSample=max(observed))
    return record


def describe(record, joint=None):
    trigger = record["trigger"]
    summary = {k: record[k] for k in ("first", "guard", "life", "generation", "character", "outfitName", "displayedOutfit")}
    summary["trigger"] = trigger
    summary["coverage"] = record.get("coverage", {})
    summary["historySamples"] = len(record["history"])
    summary["packetSequences"] = [h[2] for h, _ in rows(record, "animationPackets", struct.Struct("<4Q2I"), 1)]
    draws = []
    for header, data in rows(record, "poseBanks", struct.Struct("<6Q2I"), 48):
        epoch, tick, seq, actor, bank, order, stage, count = header
        sample = dict(uptimeMs=tick, life=epoch, sequence=seq, actor=actor, address=bank, order=order, stage=stage, joints=count)
        if joint is not None and 0 <= joint < count:
            sample["jointBits"] = [f"{v:08x}" for v in struct.unpack_from("<12I", data, joint * 48)]
        draws.append(sample)
    summary["draws"] = sorted(draws, key=lambda s: (s["uptimeMs"], s["stage"]))
    return summary


def describe_journal(path, joint=None):
    for trigger in read_triggers(path):
        try:
            record = read_incident(path, trigger["trigger"]["order"])
        except IdentityMismatch as error:
            # Reject this history without losing the independently committed
            # trigger or preventing recovery of subsequent journal entries.
            record = dict(trigger, history=[], animationPackets=raw_item(b""), poseBanks=raw_item(b""),
                          coverage={"warning": f"history rejected ({error})"})
        yield describe(record, joint)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("incident", type=Path)
    parser.add_argument("--joint", type=int)
    parser.add_argument("--order", type=int, help="select an event in a .triggers journal")
    args = parser.parse_args()
    if args.incident.suffix == ".triggers" and args.order is None:
        print(json.dumps(list(describe_journal(args.incident, args.joint)), indent=2))
    else:
        print(json.dumps(describe(read_incident(args.incident, args.order), args.joint), indent=2))
