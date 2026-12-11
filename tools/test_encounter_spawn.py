"""Replay the installed encounter entry lambdas with locally owned stock spawn frames."""
from pathlib import Path
import re
import sys

from retail import fnv, image
from test_encounter_buddy import Module
from test_encounter_scaling_vm import Vm, program, sid


PLAYER = sid("player")
FIELD = sid("player-spawn-point")
SELF = sid("self")
HOST_POINT = sid("rogue-player-spawner-4")
GUEST_POINT = sid("rogue-player-spawner-2")
LOCAL_FRAME = 0x40000
TOKEN = 9


class Entry(Vm):
    def __init__(self, group, host, anchor, landing, stock):
        super().__init__()
        self.group, self.host = sid(group), host
        self.boss = group == "ss-boss-manager"
        self.marker = HOST_POINT if host else GUEST_POINT
        self.anchor = iter(anchor)
        self.landing = iter(landing)
        self.frames = 0
        self.moves = []
        self.intros = []
        self.negotiated = True
        self.selecting = False
        self.stock = stock
        self.deliveries = []
        self.kill_targets = []
        self.goal = 12

    def stock_call(self, name, args):
        saved = self.reg
        self.reg = [0] * 64
        self.reg[49:49+len(args)] = args
        try:
            self.run(self.stock.get(name), 0)
        finally:
            self.reg = saved

    def call(self, name, args):
        if name == sid("get-int32"):
            assert self.group == sid("player-spawn-points-defense")
            assert args == [sid("defense-target-kills-for-complete"), SELF]
            return self.goal
        if name == sid("set-int32"):
            assert args == [sid("defense-target-kills-for-complete"), 24, SELF]
            self.goal = args[1]
            return 0
        if name == sid("get-symbol"):
            assert args == [FIELD, SELF]
            return self.marker
        if name == sid("set-symbol"):
            expected = self.marker if self.selecting else HOST_POINT
            assert args == [FIELD, expected, SELF] and (self.selecting or not self.host) and not self.boss
            self.marker = args[1]
        elif name == sid("group-random"):
            assert self.selecting and args == [self.group]
            return HOST_POINT if self.host else GUEST_POINT
        elif name == sid("stop-animating"):
            assert args == [PLAYER, 2, 0, 0, 0]
        elif name == sid("set-object-teleport"):
            assert args == [PLAYER]
        elif name == sid("get-spawner-locator"):
            assert args == [self.marker, 1]
            return 0x50000
        elif name == sid("new-boxed-value"):
            assert len(args) == 2 and args[0] == 18
            return tuple(args)
        elif name == sid("send-event"):
            cmd, *values = args
            if cmd == sid("nr-holdout-stock-target"):
                self.kill_targets.append(values)
                return values[0] * 2 if self.negotiated else 0
            if cmd == sid("teleport-player"):
                assert values[0] == PLAYER and values[1][0] == 18
                self.deliveries.append(values[1][1])
                return 0
            if cmd == sid("nr-encounter-spawn-begin"):
                assert values == [self.group, 0 if self.boss else self.marker]
                return 0 if self.host or not self.negotiated else TOKEN
            assert values == [TOKEN] and not self.host
            if cmd == sid("nr-encounter-spawn-anchor"):
                return next(self.anchor)
            assert cmd == sid("nr-encounter-spawn-landing")
            return next(self.landing)
        elif name == sid("wait-one-frame"):
            assert not args and not self.host
            self.frames += 1
        elif name == sid("player-teleport-to"):
            assert args == [PLAYER, LOCAL_FRAME] and not self.host
            self.moves.append(("floor", args[1]))
            self.stock_call(name, args)
        elif name == sid("player-teleport"):
            assert args == [PLAYER, self.marker] and not self.boss
            self.moves.append(("stock", args[1]))
            self.stock_call(name, args)
        elif name == sid("broadcast-event"):
            assert args == [sid("boss-intro-done")] and self.boss
            self.intros.append(args[0])
        else:
            raise AssertionError(("unexpected entry call", name, args))
        return 0


def main(output, fixtures, retail):
    header = (Path(__file__).resolve().parents[1] / "src" / "retail_pins.hpp").read_text(encoding="utf8")
    pins = re.findall(r'\bspawn[A-Z]\w*\{"([^"]+)",(0x\w+),(0x\w+),(0x[0-9a-f]+)ULL\}', header)
    assert len(pins) == 8
    read = image(retail)
    for name, address, size, fingerprint in pins:
        assert fnv(read(int(address, 16), int(size, 16))) == int(fingerprint, 16), name
    stock = Module(fixtures / "script-user-funcs-impl.bin")
    modules = {
        "ss-assault-manager": "player-assault-spawn-points",
        "ss-hard-assault-manager": "player-hard-assault-spawn-points",
        "ss-siege-manager": "player-siege-spawn-points",
        "ss-capture-manager": "player-spawn-points-capture",
        "ss-survival-manager": "player-spawn-points-survival",
        "ss-prep-defense-manager": "player-spawn-points-defense",
        "ss-boss-manager": "ss-boss-manager",
    }
    for name, group in modules.items():
        entry = program(output / (name + ".bin"))
        boss = group == "ss-boss-manager"
        matched = sid(group) if boss else HOST_POINT
        manager = Module(fixtures / (name + ".bin"))
        if not boss:
            selections = [key for key in manager.actions if isinstance(key, tuple) and
                          all(symbol in manager.get(key)[1] for symbol in (sid(group), FIELD, sid("group-random")))]
            assert len(selections) == 1
            selector = manager.get(selections[0])

        def run(host, anchor=(), landing=(), negotiated=True):
            vm = Entry(group, host, anchor, landing, stock)
            vm.negotiated = negotiated
            if not boss:
                vm.selecting = True
                vm.run(selector, 0)
                vm.selecting = False
            vm.run(entry, 0)
            assert vm.kill_targets == ([[12]] if name == "ss-prep-defense-manager" else [])
            assert vm.goal == (24 if negotiated and name == "ss-prep-defense-manager" else 12)
            assert len(vm.intros) == int(boss)
            assert vm.deliveries == [LOCAL_FRAME if path == "floor" else 0x50000 for path, _ in vm.moves]
            return vm

        host = run(True)
        assert host.moves == ([] if boss else [("stock", HOST_POINT)]) and host.frames == 0
        for guest in (run(False, [1, matched], [1, 1, LOCAL_FRAME]), run(False, [matched], [LOCAL_FRAME])):
            assert guest.moves == [("floor", LOCAL_FRAME)] and (boss or guest.marker == HOST_POINT)
        waiting = run(False, [1, 1, matched], [1, LOCAL_FRAME])
        assert waiting.frames == 3 and waiting.moves == [("floor", LOCAL_FRAME)]
        for fallback in (run(False, [0]), run(False, [matched], [1, 0]), run(False, negotiated=False)):
            assert fallback.moves == ([] if boss else [("stock", GUEST_POINT)])
            assert fallback.marker == GUEST_POINT
    print("PASS r294 seven retail entry actions replay both seats, blocked points and stock fallback")


if __name__ == "__main__":
    main(*(Path(arg) for arg in sys.argv[1:]))
