"""Check that the binary trace and its CSV reader preserve ordered selection evidence."""
import csv
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import melee_trace as trace
from melee_trace_fixture import Mapping, words


def check(folder):
    for host, seat in ((True, 'LAN'), (False, 'PC1')):
        mapping = Mapping(host)
        mapping.stage(11, 13, 0)
        call = 13 * 500 + mapping.scope + 3
        mapping.edge(23, 0, call, 0, [38, 94, 7, 218, words(-174, 6)], lane=1)
        mapping.edge(23, 1, call, 0, [39, 95, 8, 0, words(float('nan'), 0)], lane=1)
        mapping.save(folder / seat)
    trace.analyze(folder)
    with (folder / 'trace-edges.csv').open(encoding='utf-8', newline='') as source:
        records = [r for r in csv.DictReader(source) if r['event'] == 'selected facing']
    assert len(records) == 4
    for r in records:
        if r['ordered_role'] == '0':
            assert (r['actor_id'], r['definition_clip'], r['rig_yaw_deg'], r['descriptor_input_yaw_deg']) == ('38', '218', '-174.0', '6.0')
        else:
            assert (r['ordered_role'], r['generation'], r['definition_clip'], r['rig_yaw_deg'], r['descriptor_input_yaw_deg']) == ('1', '8', '', '', '0.0')
    print('PASS ordered facing edges round-trip with distinct roles, clips and missing readings')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as scratch:
        check(Path(scratch))
