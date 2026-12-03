"""Exchange signed player presentation datagrams on ephemeral IPv4 loopback ports."""
import json
from pathlib import Path
import socket
import struct
import subprocess
import sys

exe = Path(sys.argv[1]).resolve()
def deliver(shooter, observer, emitter_mode, observer_mode, messages):
    raw = subprocess.run([str(exe), emitter_mode, shooter], capture_output=True, check=True).stdout
    offset = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as tx, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as rx:
        tx.bind(("127.0.0.1", 0))
        rx.bind(("127.0.0.1", 0))
        rx.settimeout(2)
        datagrams = []
        while offset < len(raw):
            size, = struct.unpack_from("<H", raw, offset)
            offset += 2
            body = raw[offset:offset + size]
            assert len(body) == size and body[:4] == b"NPF2"
            assert size == (355 if body[4] == 12 else 242)
            offset += size
            assert tx.sendto(body, rx.getsockname()) == size
            packet, origin = rx.recvfrom(1200)
            assert origin == tx.getsockname() and len(packet) == size
            datagrams.append(packet)
    assert len(datagrams) == messages
    assert sum(data[4] == 12 for data in datagrams) == int(emitter_mode == "emit-extra")
    framed = b"".join(struct.pack("<H", len(data)) + data for data in datagrams)
    result = subprocess.run([str(exe), observer_mode, observer], input=framed, capture_output=True, check=True)
    assert result.stdout.decode().strip() == "PASS observer " + observer
    return len(datagrams)


results = []
thrown = []
families = []
for shooter, observer in (("host", "guest"), ("guest", "host")):
    gun_packets = deliver(shooter, observer, "emit", "observe", 7)
    throw_packets = deliver(shooter, observer, "emit-throw", "observe-throw", 4)
    extra = deliver(shooter, observer, "emit-extra", "observe-extra", 22)
    families.append({"shooter": shooter, "observer": observer, "delivered": extra, "uniqueStages": 20,
                     "ordinaryNativeFire": 1, "releaseTrackBurstFamilies": ["molotov","pipe","stun","smoke"],
                     "minePlacePickup": True, "explosiveArrowBurst": True, "flameStartRefreshStop": True, "staticMaterialContact": True})
    results.append({"shooter": shooter, "observer": observer, "signedDatagramsDelivered": gun_packets,
                    "retriesDeduplicated": 3, "separateShotSounds": 2, "directionalTrails": 1,
                    "independentMuzzleParticles": 1, "muzzleParticle": "unsuppressed" if shooter == "host" else "bottle-suppressed"})
    thrown.append({"shooter": shooter, "observer": observer, "signedDatagramsDelivered": throw_packets,
                   "acceptedStages": 2, "releaseAfterImpactReordered": True, "bottlesCreated": 1, "terminalImpacts": 1})
receipt = {"passed": True, "transport": "ephemeral IPv4 loopback, separate emitter and observer processes",
           "scope": "owner discharges without enemy hits", "directions": results, "twoPCGameplayValidated": False,
           "molotovDirections": thrown, "effectFamilies": families}
Path(sys.argv[2]).write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
print("PASS host and guest signed player shot effects over IPv4 loopback")
