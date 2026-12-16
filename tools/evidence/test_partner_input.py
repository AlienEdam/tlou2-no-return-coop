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


def test_exclusion_window():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        hit = dict(order=100, uptimeMs=3000, actor=889)
        later = dict(hit, order=102, actor=890)
        common = dict(life=2, generation=9, handle=77, room=[1, 2, 3], frame=4, historyOrder=102)
        companion = folder / "incident.100.json"
        companion.write_text(json.dumps(dict(common, trigger=hit)))

        def bank(tick, order):
            return struct.pack("<6Q2I", 2, tick, 1, 890, 9, order, 2, 1) + bytes(48)

        for tick, order, count in ((3000, 101, 0), (999, 99, 0), (3001, 99, 0), (1000, 99, 1)):
            other = dict(later, uptimeMs=tick, order=order)
            base = dict(common, trigger=later, history=[hit, later] if order == 101 else [hit, other, later],
                        animationPackets=reader.raw_item(b""), poseBanks=reader.raw_item(bank(tick, order)))
            (folder / "incident.102.json").write_text(json.dumps(base))
            result = reader.read_incident(companion)
            coverage = result["coverage"]
            assert verify(result) == [(3000, 100)] and result["history"] == [hit]
            assert coverage["firstSample"] == coverage["lastSample"] == (3000, 100)
            assert coverage["excludedOtherAddresses"] == {"samples": count, "poseBanks": count}, coverage
    print("PASS other addresses count only inside the trigger time and order window")


def test_relocation():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        anchor, companion = (folder / f"incident.{i}.json" for i in (100, 101))
        first = dict(order=100, uptimeMs=3000, actor=889)
        second = dict(first, order=101, actor=890)
        common = dict(life=2, generation=9, handle=77, room=[1, 2, 3], frame=4, historyOrder=100,
                      first=True, guard=False, character="test", outfitName="test", displayedOutfit=1)
        bank = struct.pack("<6Q2I", 2, 2990, 1, 888, 9, 99, 2, 1) + bytes(48)
        base = dict(common, trigger=first, history=[dict(first, actor=888, order=99), first],
                    animationPackets=reader.raw_item(b""), poseBanks=reader.raw_item(bank))
        anchor.write_text(json.dumps(base))
        companion.write_text(json.dumps(dict(common, trigger=second)))
        result = reader.read_incident(anchor)
        assert result["trigger"] == first and result["history"] == [first]
        assert result["coverage"]["excludedOtherAddresses"] == {"samples": 1, "poseBanks": 1}
        assert not reader.describe(result)["draws"]
        moved = reader.read_incident(companion)
        assert moved["trigger"] == second and moved["coverage"]["snapshotActor"] == 889
        assert moved["coverage"]["excludedOtherAddresses"] == {"samples": 2, "poseBanks": 1}
        journal = folder / "incident.triggers"
        with journal.open("wb") as stream:
            for item in (dict(common, trigger=second, generation=10), dict(common, trigger=first)):
                data = json.dumps(item).encode()
                stream.write(struct.pack("<I4092s", len(data), data))
        rejected, valid = list(reader.describe_journal(journal))
        assert "rejected" in rejected["coverage"]["warning"] and rejected["trigger"] == second
        assert valid["trigger"] == first and valid["historySamples"] == 1
        base["poseBanks"] = reader.raw_item(struct.pack("<Q", 3) + bank[8:])
        anchor.write_text(json.dumps(base))
        try:
            reader.read_incident(anchor)
        except reader.IdentityMismatch:
            pass
        else:
            raise AssertionError("foreign bank life accepted")
    print("PASS relocated sample, bank and companion exclusions preserve the trigger and later journal entries")


if __name__ == "__main__":
    test_companions()
    test_relocation()
    test_exclusion_window()
    if len(sys.argv) > 1:
        replay(Path(sys.argv[1]))
