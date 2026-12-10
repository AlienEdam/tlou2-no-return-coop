"""Round-trip the bytes produced by the C++ recorder through the closed-capture reader."""
from pathlib import Path
import json
from tempfile import TemporaryDirectory
import sys

from freeze_ring import PREFIX_WORDS, decode


def verify_retail(path):
    import struct
    from retail import image, fnv
    read = image(path)
    methods = ((0xdade90,133,0x64c173d76e8e074d),(0x1d36370,794,0x0d1408d1e536e2e5),
               (0x1d379f0,13,0xe752ce1d5036305f),(0x1d37a00,104,0x8e71a9867cec9455),
               (0x1b0a000,1224,0xd6577ca421145fd9),(0x1643230,587,0xbf16c4c93ce64145))
    assert all(fnv(read(rva,size))==digest for rva,size,digest in methods)
    assert struct.unpack("<Q",read(0x2cfc988+0x6a8,8))[0]==0x140000000+0xdade90
    for site,destination in ((0x1b0a471,0x1643230),(0x1d37a10,0x156f490)):
        assert read(site,1)==b"\xe8" and site+5+struct.unpack("<i",read(site+1,4))[0]==destination
    assert read(0x2affde4,4)==struct.pack("<f",.0001)
    # The process-clock result (or its fallback) supplies the velocity lookahead.
    clock_spans = ((0x1b0a075,38,0x767daba1f158557b), (0x1b0a2a1,61,0x30a1e01b53d8632b))
    assert all(fnv(read(rva,size))==digest for rva,size,digest in clock_spans)
    assert read(0x1b0a0a9,6)==bytes.fromhex("ff90a8060000")
    stores = (0x1d36386,0x1d379f4,0x1d37a3e,0x1d37a55)
    for rva in stores:
        assert struct.pack("<I",0x5a0) in read(rva,12)
    return dict(retailSha256="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31",
                controllerField="0x5a0",getter="0xdade90",writers=[hex(x) for x in stores],
                probeSubmission="0x1b0a471",fingerprintedMethods=len(methods),gameProcessAccessed=False)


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
    assert before["writer"] == after["writer"] == "velocity assignment"
    assert after["event"] == "writer-after" and after["velocity"][0] is None
    assert probe["callerModule"]=="mapped image" and probe["callerModuleBase"]>2 and probe["callerRva"]==probe["caller"]
    assert probe["event"] == "probe" and probe["rayStart"] == [-9717402624.0,3.0541675090789795,3493376000.0]
    assert probe["squared"] >= probe["limit"] and probe["generation"] == before["generation"] == 155461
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
    capture = Path(sys.argv[1])
    metadata = verify_retail(Path(sys.argv[2]))
    (capture.parent/"velocity-retail.json").write_text(json.dumps(metadata,indent=2)+"\n",encoding="utf-8")
    print("PASS r342 four normal controller stores and the consumed player probe verified in the pinned retail image")
    check(capture)
