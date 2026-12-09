"""Round-trip a C++ fit entry with ordinary and partner-velocity captures."""
from pathlib import Path
from tempfile import TemporaryDirectory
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
    print("PASS r347 worker fit journal round trips with both diagnostic prefixes")
if __name__ == "__main__":
    main()
