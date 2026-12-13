"""Join authenticated NRAC stamps. Each PC's clock is used only for intervals on that PC."""
import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path


def read(path, expected):
    stamps = defaultdict(list)
    loss = 0
    with path.open(encoding='utf8') as stream:
        for line in stream:
            batch = json.loads(line)
            loss += batch.get('animationCommandDrops', 0)
            for row in batch.get('animationCommands', ()):
                if row[6] in expected:
                    key = (*row[:6], row[8], row[9])
                    stamps[key].append((row[6], row[7], row[10]))
    return stamps, loss


def replay(host, guest, output):
    sent, host_loss = read(host, (0, 2))
    received, guest_loss = read(guest, (1,))
    previous = {}
    with output.open('w', newline='', encoding='utf8') as stream:
        w = csv.writer(stream)
        w.writerow(('hostBoot','guestBoot','run','encounter','spawner','occurrence','sequence','captureUs32',
                    'sendUs','receiveUs','bytes','sendGapUs','receiveGapUs','extraReceiveSpacingUs','evidence'))
        # Host send time remains ordered across 32-bit sequence and capture clock rollover.
        keys = sorted(sent.keys() | received.keys(), key=lambda k:(k[:6], min((a[1] for a in sent[k]), default=float('inf'))))
        for key in keys:
            outgoing, incoming = sent[key], received[key]
            tx = outgoing[0][1] if len(outgoing) == 1 and outgoing[0][0] == 0 else None
            rx = incoming[0][1] if len(incoming) == 1 else None
            size = (outgoing or incoming)[0][2]
            dt = dr = extra = None
            if len(outgoing) > 1 or len(incoming) > 1:
                state = 'duplicate stamp'
            elif outgoing and outgoing[0][0] == 2:
                state = 'send failed'
            elif tx is None or rx is None:
                state = 'missing send stamp' if tx is None else 'missing receive stamp'
            elif outgoing[0][2] != incoming[0][2]:
                state = 'size mismatch'
            else:
                state = 'paired'
                if key[:6] in previous:
                    last_tx, last_rx = previous[key[:6]]
                    dt, dr = tx-last_tx, rx-last_rx
                    extra = dr-dt
                    if dr < 0:
                        state = 'received out of send order'
            if state == 'paired':
                previous[key[:6]] = tx, rx
            else:
                previous.pop(key[:6], None)
            w.writerow((*key,tx,rx,size,dt,dr,extra,state))
    return dict(hostTraceDrops=host_loss,guestTraceDrops=guest_loss,commands=len(keys))


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('host','guest','output'):
        p.add_argument(name,type=Path)
    args=p.parse_args()
    print(json.dumps(replay(args.host,args.guest,args.output)))
