"""Round-trip a C++ fit entry with ordinary and partner-velocity captures."""
from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import sys
from freeze_ring import PREFIX_WORDS, decode

def main():
    prefix, journal = (Path(p).read_bytes() for p in sys.argv[1:])
    ordinary_size = (PREFIX_WORDS + 9 + 256*17 + 2 + 128*14)*8
    with TemporaryDirectory() as directory:
        path = Path(directory)/"private.bin"
        for first in (prefix[:ordinary_size], prefix):
            path.write_bytes(first)
            standard = decode(path)
            assert "workerFit" not in standard
            path.write_bytes(first+journal)
            complete = decode(path)
            observed = complete.pop("workerFit")
            assert complete == standard and observed["total"] == 2 and observed["overflow"] == 0
            assert [row["event"] for row in observed["rows"]] == [1,1,2,3]
            assert len(observed["outstanding"]) == 1
            row = observed["outstanding"][0]
            assert (row["job"],row["counter"],row["move"],row["predicate"]) == (93,94,302,501)
        # The origin tail can follow velocity directly or the optional fit journal.
        words = [0x314e47524f505247, 3] + [0]*(8*24)
        def bits(x):
            return struct.unpack("<I",struct.pack("<f",x))[0]
        words[2:26] = [1,123,7,111,222,333,1]+[bits(x) for x in range(17)]
        words[26:50] = [2,124,8,112,223,334,2]+[bits(x) for x in range(17)]
        tail = struct.pack("<194Q",*words)
        # A guarded read can also have a named SEH site in the historical prefix.
        historical = bytearray(prefix)
        exception_counter = (268+1+512*17)*8
        struct.pack_into("<9Q",historical,exception_counter,1,2,100,42,87,0xc0000005,0,0,0)
        for first in (historical, historical+journal):
            path.write_bytes(first)
            older = decode(path)
            assert "groundProbeOrigins" not in older and older["exceptions"]["rows"][0]["site"] == 87
            path.write_bytes(first+tail)
            result = decode(path)
            observed = result.pop("groundProbeOrigins")
            assert result == older and observed["observed"] == 3
            component, fallback = observed["rows"]
            assert component["source"] == "component" and component["position"] == [0,1,2]
            assert component["componentRotation"] == [3,4,5,6] and component["start"] == [13,14,15]
            assert fallback["source"] == "fallback" and fallback["componentRotation"] is None
    print("PASS r347 worker fit journal round trips with both diagnostic prefixes")
if __name__ == "__main__":
    main()
