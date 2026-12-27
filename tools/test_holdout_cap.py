"""Replay the installed Holdout track at its own alive check: python test_holdout_cap.py <holdout-start output folder>."""
import sys
from pathlib import Path

from test_encounter_scaling_vm import Vm, program, sid

CHECK = 357  # stock: alive < limit, then the next group


class Track(Vm):
    def __init__(self, factor):
        super().__init__()
        self.factor, self.asked = factor, []

    def call(self, name, args):
        assert name == sid("send-event") and args[0] == sid("nr-holdout-alive-cap") and len(args) == 2, (hex(name), args)
        self.asked.append(args[1])
        return args[1] * self.factor if self.factor > 1 else 0


def main(folder):
    for name in ("track-stock.bin", "track.bin"):
        code = program(folder / name)
        for factor in (1, 2, 3):
            for limit in (2, 3, 4, 5, 7):
                for alive in range(limit * 3 + 2):
                    vm = Track(factor)
                    vm.reg[0], vm.reg[1], vm.reg[34] = alive, limit, 77
                    assert vm.run(code, CHECK, CHECK + 1) == CHECK + 1
                    assert vm.asked == [limit]
                    assert bool(vm.reg[0]) == (alive < limit * factor), (name, factor, limit, alive)
                    assert vm.reg[1] == limit * factor and vm.reg[34] == 77
    print("PASS r829 Holdout keeps spawning to twice the stock limit when paired, and to the stock limit alone")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
