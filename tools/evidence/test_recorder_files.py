"""Verify the binary files produced by tests/recorder_files.cpp."""
import contextlib
import io
import sys
from pathlib import Path

import rescue_alignment as alignment
import shield_timeline as shield


def check(folder):
    path, = folder.glob("*alignment*.bin")
    groups,info=alignment.read(path)
    rows=[r for group in groups.values() for r in group]
    assert info["closed"] and info["batches"]==3 and "warning" not in info
    assert info["rows"]==len(rows)==6146+23076+1
    assert [r["order"] for r in rows]==list(range(2,6148))+list(range(6161,6161+23076))+[6161+23077]
    assert rows[6144]["event"]=="body" and rows[6144]["tick"]==1802
    assert info["lostRows"]==info["lost"]==21
    assert info["lostByKind"]["body"]==13 and info["lostByKind"]["draw"]==1
    assert len(info["lostByKind"])==55
    assert [info["lostByKind"][k] for k in ("other","helper root","helper begin","helper dispatch")]==[1,1,2,3]
    with contextlib.redirect_stderr(io.StringIO()) as out:
        part,=shield.read(folder/"shield.bin")
    receipt,=part["rows"]
    assert receipt["kind"]=="confirmedDeath" and receipt["serial"]==7 and receipt["key"]==(8,1)
    for marker in ("'physical': 1","'victim': 2","'stage': 1","'lostRows': 4","'closed': True"):
        assert marker in out.getvalue()
    print("PASS r654 decoded logical order, both exact loss tables and following batch")


if __name__=="__main__":
    check(Path(sys.argv[1]))
