"""Measure the emitted Hunted actions on both archived profiles with a simulated game clock."""
import json
import sys
from pathlib import Path
from test_encounter_scaling_vm import Vm, program, sid


class HuntedVm(Vm):
    def call(self, name, args):
        if name == self.logical_not:
            return not args[0]
        return super().call(name, args)


def measure(directory, factor, legacy):
    clock, spawn, full = (program(directory / f"ss-survival-manager-{i}.bin") for i in range(3))
    v = HuntedVm()
    v.logical_not = clock[1][6]
    v.settings[2:4] = [factor, factor]
    timer, left, interval, wave = map(sid, ("survival-time-countdown", "survival-time-to-next-spawn",
                                            "survival-time-to-next-spawn-start", "survival-spawn-next-enemy?"))
    v.fields.update({timer: 90, left: 3, interval: 3, sid("survival-wave-active?"): 1})
    spawned = []
    for frame in range(1, 12 * 32 + 1):
        v.time = frame / 32
        if frame % 32 == 0:
            v.run(clock, 143, 158)
            v.run(clock, 203, 290)
        # Tick eligibility is supplied by the native HuntedClock, separately tested with the same clock.
        v.tick_due = frame % (32 // factor) == 0
        v.reg[0:2] = [2, 4]
        v.run(spawn, 17, 18)
        if v.fields.pop(wave, 0):
            spawned.append(v.time)
    assert spawned == [3.0 * i / factor for i in range(1, 4 * factor + 1)]
    assert v.fields[timer] == 78
    admitted = []
    for n in range(10):
        v.reg[0:2] = [n, 4]
        v.run(full, 10, 11)
        if not v.reg[0]:
            admitted.append(n)
    assert admitted == list(range(4 * factor))
    reset_count = 0
    fields = [sid(name) for name in ("nr-coop-boss-health-factor-v1","nr-coop-attached-stock-max-v1","nr-coop-detached-stock-max-v1")]
    for i, start in ((3, 6), (4, 15)):
        v.fields.update(dict.fromkeys(fields, 9))
        v.run(program(directory / f"ss-encounter-manager-{i}.bin"), start)
        reset_count += 1
        assert v.commands[-1][0] == sid("nr-boss-reset")
        assert all(v.fields[k] == (0 if legacy else 9) for k in fields)
    return dict(reinforcements=spawned, intervalSeconds=3/factor, activeCap=len(admitted),
                survivalSecondsElapsed=90-v.fields[timer], resets=reset_count)


def main(retail, vestige, output):
    rows = []
    for host in ("retail", "vestige"):
        for factor in (1, 2):
            for profile, directory in (("retail", retail), ("vestige", vestige)):
                rows.append(dict(host=host, role="host" if host == profile else "guest", profile=profile, factor=factor,
                                 **measure(directory, factor, profile == "vestige")))
    output.write_text(json.dumps(rows, indent=2) + "\n", encoding="utf-8")
    print("PASS r279 retail and Vestige Hunted cadence, active cap, survival timer and resets in both roles")


if __name__ == "__main__":
    main(*(Path(arg) for arg in sys.argv[1:]))
