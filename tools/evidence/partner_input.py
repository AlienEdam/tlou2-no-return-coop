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


def read_incident(path):
    """Follow only a same-process, same-frame history reference beside this file."""
    path = Path(path)
    record = json.loads(path.read_bytes())
    order = record.get("historyOrder", record["trigger"]["order"])
    if order == record["trigger"]["order"]:
        return record
    if type(order) is not int or order <= 0:
        raise ValueError("invalid history order")
    source = path.with_name(path.stem.rsplit(".", 1)[0] + f".{order}.json")
    base = json.loads(source.read_bytes())
    if (base["trigger"]["order"] != order or base.get("historyOrder") != order
            or any(base[key] != record[key] for key in ("life", "generation", "handle", "room", "frame"))):
        raise ValueError("unrelated partner history")
    for key in ("history", "animationPackets", "poseBanks"):
        record[key] = base[key]
    return record


def describe(record, joint=None):
    trigger = record["trigger"]
    summary = {k: record[k] for k in ("first", "guard", "life", "generation", "character", "outfitName", "displayedOutfit")}
    summary["trigger"] = trigger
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("incident", type=Path)
    parser.add_argument("--joint", type=int)
    args = parser.parse_args()
    print(json.dumps(describe(read_incident(args.incident), args.joint), indent=2))
