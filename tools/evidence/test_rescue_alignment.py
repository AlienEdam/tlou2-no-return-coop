"""Synthetic paired recordings with delayed displays and a clock offset."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile
import rescue_alignment as ra


def generate(path, seat):
    rows = []
    for press, name in enumerate(ra.WRITERS, 1):
        victim = name in ("saved action", "script locator")
        role = 2 if name.startswith("infected") else 1 if victim else 0
        # Both directions, 137 ms skew. Receipt follows the send by 8 ms.
        def add(event, ms, frame, who=3, x=None, seq=0, detail=0, reason="", age=0, clip=0):
            utc = 134000000000000000+(10000*press+ms+137*seat)*10000
            flags = (4 if seat else 2) | int(x is not None)
            rows.append(ra.ROW.pack(utc, ms+50000, frame, 8+seat, 777, press, seq, clip,
                age, detail, who, flags, .2, x or 0., 0., 0., 0., 0., 0., 1.,
                event.encode(), reason.encode()))
        if not seat:
            add("press", 0, 100)
        add("receive" if seat else "send", 8*seat, 100, seq=13, detail=2, age=4)
        add("send" if seat else "receive", 16+8*(1-seat), 100, seq=41, detail=5)
        for i, gap in enumerate((0., .11, .21, .41)):
            frame = 101+i+seat*100
            ms = 32+i*16
            if not seat and i:
                add(name, ms-4, frame-1, role, gap, reason="accepted", clip=42, detail=42)
                add("ordinary locator", ms-2, frame, role, gap, reason="refused")
            for k in range(3):
                add("draw", ms, frame, k, gap if not seat and role == k else 0.)
        add("receive" if not seat else "publish", 96, 106, seq=45, detail=7)
    with path.open("wb") as f:
        f.write(ra.ROW.pack(0, 0, 0, 0, 0, 0, len(rows), 0, 0, 0, 3, 0, *([0.]*8), b"alignment-v1", b""))
        f.writelines(rows)


def test():
    with tempfile.TemporaryDirectory() as d:
        a, b, out = [Path(d)/n for n in ("a.bin", "b.bin", "out.json")]
        generate(a, 0)
        generate(b, 1)
        result = subprocess.run([sys.executable, "-B", ra.__file__, a, b, "--json", out],
                                capture_output=True, text=True, check=True)
        rescues = json.loads(out.read_text())["rescues"]
        assert len(rescues) == len(ra.WRITERS)
        for name, r in zip(ra.WRITERS, rescues):
            assert r["offsetMs"] == 137 and r["uncertaintyMs"] == 8
            for metric in ("world", "relative"):
                for frame, cm in enumerate(("10", "20", "40"), 102):
                    hit = r[metric][cm]
                    assert hit["frames"] == [frame, frame+100] and hit["writer"].endswith(" "+name), hit
            assert name in result.stdout
        a.write_bytes(a.read_bytes()[:-1])
        try:
            ra.read(a)
        except ValueError:
            pass
        else:
            raise AssertionError("accepted torn file")
        assert ra.starts([dict(event="signed intro", reason="distance or heading"),
                          dict(event="receive", detail=7)])["state"] == "never applied"
        assert ra.starts([dict(event="signed intro", reason="accepted", frame=10, clip=9, detail=8)])["state"] == "late"
        print(f"PASS r639 {len(ra.WRITERS)} planted writers on delayed draws, both gap measures, three thresholds, skew, late and missing start, torn file")


if __name__ == "__main__":
    test()
