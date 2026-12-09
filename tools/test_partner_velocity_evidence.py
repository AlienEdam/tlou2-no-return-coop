"""Round-trip the bytes produced by the C++ recorder through the closed-capture reader."""
from pathlib import Path
from tempfile import TemporaryDirectory
import sys

from freeze_ring import PREFIX_WORDS, decode


def check(path):
    result = decode(path)
    trace = result["partnerVelocity"]
    assert trace["capacity"] == trace["retained"] == 256
    assert (trace["latchedSerial"],trace["consumedSerial"],trace["rolled"]) == (261,262,6)
    rows = trace["rows"]
    assert [row["serial"] for row in rows] == list(range(7,263))
    before,after,probe = rows[-3:]
    assert before["velocityBits"] == [0x3f800000,0x40000000,0x40400000]
    assert before["siteRva"] == 0x1d379f4 and before["siteModule"] == before["callerModule"] == "retail"
    assert after["event"] == "writer-after" and after["velocity"][0] is None
    assert probe["event"] == "probe" and probe["rayStart"] == [-9717402624.0,3.0541675090789795,3493376000.0]
    assert probe["squared"] >= probe["limit"] and probe["generation"] == before["generation"] == 17974
    assert all(row["qpc"] and row["threadId"] for row in rows)
    original_size = (PREFIX_WORDS+9+256*17+2+128*14)*8
    with TemporaryDirectory(dir=path.parent) as temp:
        older = Path(temp)/"r340.bin"
        older.write_bytes(path.read_bytes()[:original_size])
        previous = decode(older)
        del result["partnerVelocity"]
        assert previous == result
    print("PASS r342 closed crash and freeze journal decodes retained producer and consumer and preserves the r340 prefix")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
