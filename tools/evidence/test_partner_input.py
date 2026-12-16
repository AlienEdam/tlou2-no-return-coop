"""Offline reader regressions. Pass the review burst directory to replay both reported incidents."""
import json
from pathlib import Path
import struct
import sys
import tempfile

import partner_input as reader


def verify(record):
    hit = record["trigger"]
    points = [(r["uptimeMs"], r["order"]) for r in record["history"]]
    for name, header, stride, index in (("animationPackets", "<4Q2I", 1, 3), ("poseBanks", "<6Q2I", 48, 5)):
        for h, _ in reader.rows(record, name, struct.Struct(header), stride):
            assert h[0] == record["life"]
            points.append((h[1], h[index]))
    assert points and all(0 <= hit["uptimeMs"] - tick <= 2000 and order <= hit["order"] for tick, order in points)
    return points


def replay(folder):
    leg = reader.read_incident(folder / "incident.74113.json")
    assert leg["historyOrder"] == 74116
    assert all(order <= 74113 for _, order in verify(leg))
    guard = reader.read_incident(folder / "incident.37059.json")
    assert guard["historyOrder"] == 37054
    assert guard["trigger"]["uptimeMs"] - guard["coverage"]["missingTail"]["afterMs"] == 610
    verify(guard)
    print("PASS 74113 excludes later same-millisecond events and 37059 reports its 610 ms gap", leg["coverage"], guard["coverage"])


def test_companions():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        source, companion = (folder / f"incident.{i}.json" for i in (8, 6))
        hit = dict(order=6, uptimeMs=3000, actor=42)
        common = dict(life=2, generation=5, handle=10, room=[1, 2, 3], frame=4, historyOrder=8)
        companion.write_text(json.dumps(dict(common, trigger=hit)))
        for data in (None, b'{"history":'):
            if data:
                source.write_bytes(data)
            saved = reader.read_incident(companion)
            assert saved["trigger"] == hit and "unavailable" in saved["coverage"]["warning"] and not saved["history"]
        packets, banks, samples = bytearray(), bytearray(), []
        for i, (tick, order) in enumerate(((999, 1), (1000, 2), (3000, 6), (3000, 7), (3001, 5))):
            samples.append(dict(actor=42, uptimeMs=tick, order=order))
            packets.extend(struct.pack("<4Q2IB", 2, tick, 0, order, 1, 0, i))
            banks.extend(struct.pack("<6Q2I", 2, tick, 0, 42, 9, order, 0x80000002 if i else 2, 1))
            banks.extend(bytes([i ^ (i - 1) if i else 0]) * 48)
        base = dict(common, trigger=dict(hit, order=8), history=samples,
                    animationPackets=reader.raw_item(packets), poseBanks=reader.raw_item(banks))
        source.write_text(json.dumps(base))
        result = reader.read_incident(companion)
        assert verify(result) == [(1000, 2), (3000, 6)] * 3
        assert [b[0] for _, b in reader.rows(result, "poseBanks", struct.Struct("<6Q2I"), 48)] == [1, 2]
        for key in ("life", "frame", "generation", "handle", "room", "historyOrder"):
            source.write_text(json.dumps(dict(base, **{key: 999})))
            try:
                reader.read_incident(companion)
            except ValueError:
                continue
            raise AssertionError(key)
    print("PASS bounded samples, packets and delta banks, missing and truncated histories, mismatched identities")


if __name__ == "__main__":
    test_companions()
    if len(sys.argv) > 1:
        replay(Path(sys.argv[1]))
