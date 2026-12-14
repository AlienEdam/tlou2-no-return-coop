"""Check compiled parent and candidate readbacks against an archived infected draw tape."""
import argparse
from collections import Counter
import json
from pathlib import Path


def load(folder, name):
    return json.loads((folder / name).read_bytes())


def delta(a, b):
    return ((a - b + 2**31) % 2**32) - 2**31


def records(path, key_length):
    result = {}
    for line in path.read_text().splitlines():
        fields = list(map(int, line.split()))
        key = tuple(fields[:key_length])
        if key in result:
            raise ValueError(f'Duplicate {key} in {path}')
        result[key] = fields[key_length:]
    return result


def posture(folder, parent, candidate):
    cases = load(folder, 'posture-cases.json')
    if not cases:
        return
    expected = {(case['index'], mode): case for case in cases for mode in case['modes']}
    if not all(case['modes'] for case in cases):
        raise AssertionError('Posture observations without a control')
    for revision in (parent, candidate):
        readback = records(folder / f'posture-{revision}.out', 2)
        assert readback.keys() == expected.keys(), 'Incomplete native posture readback'
        for key, case in expected.items():
            peer, jobs, stock, sequence = readback[key]
            mode = key[1]
            host = mode == 0 or (mode in (1, 2) and revision == candidate)
            assert (peer, jobs) == (int(host), int(host)), (revision, key, case['frame'])
            if host:
                assert stock == 0 and sequence == case['signedReceipt'][1], (revision, key)
    print(f'PASS verified moved infected bodies, fixed host jobs and signed ownership ({len(expected)} trials per binary)')


def cadence(folder, parent, candidate):
    cases = {r['index']: r for r in load(folder, 'clock-cases.json')}
    gains = {}
    if cases:
        before = records(folder / f'clock-{parent}.out', 1)
        after = records(folder / f'clock-{candidate}.out', 1)
        assert before.keys() == after.keys() == {(i,) for i in cases}
        for i, case in cases.items():
            ok, clock, _ = before[i,]
            assert ok and clock == case['old'], (i, 'parent stale hold')
            ok, clock, _ = after[i,]
            step = clock - case['old']
            assert ok and step >= 0
            if step:
                assert 0 < step < case['gainUs'] and step <= 16667
                assert case['ageUs'] <= 250000 and 0 <= case['targetAfterLowerUs'] <= 400000
            gains[i] = step

    samples = load(folder, 'clock-stream.json')
    result = {}
    for mode in ('controlledGraph', 'journalGates'):
        old_previous = previous = used = 0
        totals = Counter()
        changes = []
        for same, frame, old, held, case_id, at in samples:
            case = cases.get(case_id)
            current = old
            if not same:
                used = 0
            step = gains.get(case_id, 0)
            if case and mode == 'journalGates':
                if case['displayedSequence'] == case['before'] or case['lastPath'] in (1, 4):
                    step = 0
            if step and used != case['before']:
                current += step
                used = case['before']
                totals['eligibleSelections'] += 1
            if same and held and old == old_previous and delta(previous, current) > 0:
                current = previous
            if not held:
                used = 0
            if same:
                elapsed = at - previous_us
                assert elapsed > 0
                a, b = delta(old, old_previous), delta(current, previous)
                totals['pairs'] += 1
                for name, initial, final in (
                    ('repeat', a == 0, b == 0), ('rewind', a < 0, b < 0),
                    ('jump', a > elapsed + 20000, b > elapsed + 20000)
                ):
                    totals[name + 'Parent'] += int(initial)
                    totals[name + 'Candidate'] += int(final)
                    if initial != final:
                        totals[name + ('Added' if final else 'Removed')] += 1
                        changes.append([frame, name, a, b, elapsed])
            old_previous, previous, previous_us = old, current, at
        recorded = load(folder, 'summary.json')['timing']
        assert totals['pairs'] == recorded['clockPairs']
        for stat, key in (('repeat', 'repeat'), ('rewind', 'rewind'), ('jump', 'clockJump')):
            assert totals[stat + 'Parent'] == recorded[key], (mode, stat, 'archive mismatch')
            assert not totals[stat + 'Added'], (mode, stat, 'new regression')
        result[mode] = {'totals': totals, 'changed': changes}
    (folder / 'replay-cadence.json').write_text(json.dumps(result, indent=2) + '\n')
    print(f'PASS stale infected phase and continuous repeat, rewind and jump controls ({len(cases)} selections)')


def verify_brackets(folder, parent, candidate):
    first = (folder / f'brackets-{parent}.out').read_bytes()
    second = (folder / f'brackets-{candidate}.out').read_bytes()
    count = sum(1 for _ in (folder / 'brackets.in').open())
    assert count and first == second and len(first.splitlines()) == count
    print(f'PASS qualified infected brackets preserve the submitted phase ({count} brackets)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('evidence', type=Path)
    parser.add_argument('parent')
    parser.add_argument('candidate')
    args = parser.parse_args()
    posture(args.evidence, args.parent, args.candidate)
    cadence(args.evidence, args.parent, args.candidate)
    verify_brackets(args.evidence, args.parent, args.candidate)
