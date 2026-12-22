"""Check the emitted observer code against the original local manager fixture."""
from pathlib import Path
import sys
from test_encounter_buddy import Module
from test_encounter_scaling_vm import Vm, sid, program

routes = [
    ("select-spawn-regions", 1, {
        i: ("region-result", [6, 40], reason)
        for i, reason in zip((428, 449, 483, 509, 518, 527), (1, 2, 3, 4, 4, 5))}),
    ("select-spawn-positions", 3, {158: ("occupied-test", [6, 3, 10, 7], None)}),
    ("select-spawn-positions", 4, {112: ("together-test", [3, 6, 7, 4], None),
                                  372: ("available-test", [3, 8, 12, 9], None)}),
    ("raycast-check-spawn-positions", 3, {216: ("sight-result", [2, 3], None),
                                         526: ("retry-region", [], None),
                                         535: ("empty-group", [], None)}),
]


class Probe(Vm):
    def __init__(self, response):
        super().__init__()
        self.response = response
        self.observed = []
        self.rolled = 104

    def call(self, name, args):
        if name == sid("send-event") and args[0] in events:
            self.observed.append((args[0], args[1:]))
            return self.response
        if name == 0x4fc62cd876345934:
            assert args == [13]
            return self.rolled
        if name == 0xd5b3a3a4579cc8f5:
            assert args == []
            return 0
        return super().call(name, args)


events = {sid("nr-wave-"+name) for _, _, group in routes for name, _, _ in group.values()}
events.update(sid("nr-wave-"+name) for name in ("picked-marker", "door-check", "anchor-check", "missing-locator"))


def selectors(data, rewritten):
    module = Module(data / "ss-wave-manager.bin")
    cases = 0
    for index, (name, action, taps) in enumerate(routes):
        key = (sid("ss-wave-manager"), sid(name), 0, 0, sid("main"), action)
        original, values = module.get(key)
        ops, pool = program(rewritten / f"trace-{index}.bin")
        assert {i for i, word in enumerate(original) if word != ops[i]} == set(taps) | ({409} if index == 0 else set())
        relocated = {a for op, d, a, b, ext in original if op == 65}
        # Module.get sign-extends the signed 32-bit constants. The emitted pool keeps their raw bits.
        assert all(pool[i] == (word if word >= 0 else word + 2**32) for i, word in enumerate(values) if i not in relocated)
        for pc, (event, args, reason) in taps.items():
            op, lo, _, hi, _ = ops[pc]
            assert op == 45
            begin = lo+256*hi
            end = next(i for i in range(begin, len(ops)) if ops[i][0] == 28)+1
            assert ops[end] == original[pc]
            assert ops[end+1] == (45, (pc+1) % 256, 0, (pc+1)//256, 0)
            # Stop immediately before replay of the displaced instruction.
            # Verify its exact inputs and both possible native return values.
            for result in (0, 1):
                for response in (0, 2**64-1):
                    vm = Probe(response)
                    vm.reg = list(range(1000,1064))
                    if event.endswith("-test"):
                        vm.reg[args[-2]] = sid("player")
                    if event.endswith("-test") or event == "sight-result":
                        vm.reg[args[-1]] = result
                    saved = vm.reg.copy()
                    vm.run((ops, pool), pc, end)
                    expected = [reason if reg == 40 else saved[reg] for reg in args]
                    assert vm.observed == [(sid("nr-wave-"+event), expected)]
                    assert saved[:40] == vm.reg[:40] and saved[41:46] == vm.reg[41:46]
                    assert vm.reg[46] == response
                    cases += 1
    print("PASS stock selector instructions, arguments and branch preservation", cases)


def compare_regions(rewritten):
    class Regions(Probe):
        def call(self, name, args):
            if name == sid("send-event"):
                if args[0] == sid("nr-wave-root-frame"):
                    return 0 if self.inside[args[1]] == 2 else 900 + args[1]
                assert args[0] == sid("nr-wave-player-region")
                self.observed.append(args[1:])
                return self.response
            assert name == sid("locator-in-region?") and args[1:] == [456, sid("player")]
            assert args[0] in (900, 901)
            return self.inside[args[0]-900]

    code = program(rewritten / "trace-0.bin")
    cases = 0
    for stock in (0, 1):
        for response in (0, 2**64-1):
            for p1 in range(3):
                for p2 in range(3):
                    vm = Regions(response)
                    vm.reg[6], vm.reg[10] = 456, stock
                    vm.inside = [p1, p2]
                    saved = vm.reg[:40]
                    assert vm.run(code, 409, 410, 432) == (410 if stock else 432)
                    assert vm.reg[:40] == saved and vm.observed == [[456, stock, p1, p2]]
                    cases += 1
    print("PASS independent region observations leave the stock decision unchanged", cases)


def stock_calls(data):
    manager = Module(data / "ss-wave-manager.bin")
    impl = Module(data.parent / "encounter-starts" / "script-user-funcs-impl.bin")
    ray = 0x14c6fc79122f4a87
    ops, pool = manager.action("ss-wave-manager", "raycast-check-spawn-positions", 3)
    assert pool[ops[99][2]] == ray and ops[102] == (27, 1, 1, 1, 0)
    region, symbols = manager.action("ss-wave-manager", "select-spawn-regions", 1)
    assert symbols[region[403][2]] == sid("player-in-region?")
    assert region[405] == (12, 12, 2, 0, 0) and region[408] == (28, 10, 10, 2, 0)

    class Rays(Vm):
        def __init__(self, size):
            super().__init__()
            self.markers = list(range(600, 600+size))
            self.views, self.cast = [], []

        def call(self, name, args):
            if name == 0x25fbb3071b01296b:
                return len(self.markers)
            if name == 0xd3acc1aade537587:
                return 101
            if name == sid("ddict-key-at"):
                return self.markers[args[1]]
            if name == sid("get-spawner-position"):
                assert args[1] == 1
                return args[0]
            if name == sid("alloc-vector"):
                assert round(args[1], 4) == 1.4 and args[:1] + args[2:] == [0, 0, 1, 0]
                return 202
            if name == 0x8c21ad7554038eaa:
                assert args[1] == 202
                return args[0]
            if name == sid("alloc-bound-frame"):
                return args[0]
            if name == sid("camera-locator"):
                self.views.append(args)
                return 303
            if name == sid("kick-raycast"):
                self.cast.append(args)
                return 400 + len(self.cast)
            if name in (sid("ddict-set"), sid("darray-append"), sid("new-boxed-value"), sid("get-locator-position")):
                return 1
            raise AssertionError((hex(name), args))

    for count in range(33):
        vm = Rays(count)
        vm.reg[49] = 99
        vm.run(manager.get(ray), 0, 118)
        assert vm.views == [[0]] * count
        assert vm.cast == [[k, 303, sid("player"), 0x1803] for k in vm.markers]
    print("PASS saved stock visibility loop, exactly one camera-zero ray per marker, 0 through 32 markers")

    class Birth(Vm):
        def call(self, name, args):
            if name == sid("spawn-npc"):
                inner = Birth()
                inner.reg[49:52] = args
                inner.output = self.output
                inner.run(impl.get(name), 0, 20)
                return inner.reg[3]
            if name == sid("c-spawn-npc"):
                assert args == [14, 777, 0, 0, 1]
                return self.output
            if name == sid("get-process-user-id"):
                assert args == [self.output]
                return 17 if self.output else 0
            if name == sid("wait-one-frame"):
                return 0
            assert name == 0x051bdda3007fbd11 and args == ([17] if self.output else [0])
            return 0

    for result in (0, 9001):
        vm = Birth()
        vm.reg[49:52] = [14, 777, 1]
        vm.output = result
        vm.run(impl.get(sid("wait-spawn-npc")), 0, 19)
        assert vm.reg[3] == (17 if result else 0)
    print("PASS saved spawn wrappers with mocked null and valid process IDs")


def decisions(rewritten):
    code = program(rewritten / "roster.bin")
    cases = 0
    for response in (0, 2**64-1):
        for marker, group, scale, row, answer, tag in (
                (100, [100], 1, 0, 100, "stock marker"),
                (100, [], 1, 0, 14, "schema fallback"),
                (102, [102], 2, 3, 102, "inside"),
                (104, [102, 104], 2, 3, 102, "rotated"),
                (101, [101, 102], 2, 3, 102, "missing"),
                (104, [104], 2, 3, 100, "anchor"),
                (104, [104], 2, 3, None, "lost anchor")):
            vm = Probe(response)
            vm.reg[2:5] = [11, 12, 13]
            vm.arrays[13] = group
            vm.rolled = marker
            vm.reg[7] = row
            vm.reg[9:11] = [14, len(group)]
            vm.reg[23:29] = [3, 6, scale, 100 if row else 0, 13, 0]
            vm.reg[32:35] = vm.points[100]
            if tag == "lost anchor":
                del vm.points[100]
            stop = vm.run(code, 289, 306, 557)
            picks = [args for cmd, args in vm.observed if cmd == sid("nr-wave-picked-marker")]
            if answer is None:
                assert stop == 557 and not picks and not vm.spawned
            else:
                assert stop == 306 and vm.spawned == [(14, answer, 1)]
                assert picks == [[row, 3, 14, marker if group else 14, answer, len(group)]]
            if tag == "missing" or tag == "lost anchor":
                assert (sid("nr-wave-missing-locator"), [101 if tag == "missing" else 100, 100]) in vm.observed
            if tag == "anchor":
                assert (sid("nr-wave-anchor-check"), [100, 100, True, 10, 2, 0]) in vm.observed
            cases += 1
    print("PASS stock roll, fallback, doorway retry, missing locator and anchor", cases)
    for paired in (False, True):
        for actor in (0, 98765):
            vm = Probe(0)
            vm.reg[7] = 9
            vm.reg[10:12] = [100, actor]
            vm.reg[27] = 13 if paired else 0
            assert vm.run(code, 306, 312, 523) == (312 if actor else 523)
            if not actor:
                assert vm.reg[26] == 0
                assert vm.run(code, 557, 184) == 184 and vm.reg[7] == 10
    print("PASS null return skips registration and the stock loop advances")


if __name__ == "__main__":
    stock_calls(Path(sys.argv[1]))
    selectors(*map(Path, sys.argv[1:]))
    compare_regions(Path(sys.argv[2]))
    decisions(Path(sys.argv[2]))
