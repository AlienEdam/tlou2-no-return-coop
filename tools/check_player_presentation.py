"""Check that the linked playtest plugin includes the required presentation paths."""
import argparse
import hashlib
from pathlib import Path
from struct import pack


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('plugin', type=Path)
    args = cli.parse_args()
    data = args.plugin.read_bytes()
    fields = {
        'enemy-directed dodge placement': b'witnessedDodgeLocatorFrames',
        'idle facial track playback': b'playerFaceStreams',
        'Young Ellie gaze': b'mappedYoungGazeFrames',
        'signed and native ground contacts': b'estimatedOriginMs',
        'animation foot contacts': b'animationFootRecord',
        'single-track dodge target resolution': b'actionHandleFrames',
        'observed partner body at contact and release': b'partnerContactObservations',
        'hideout ground contact retention': b'hideoutRecent',
        'stationary partner gait filtering': b'stationaryGaitDirectVerified',
        'stationary additive foot contacts': b'stationaryGaitAdditiveVerified',
        'continued single-player dodge travel': b'independentSoloFrames',
        'signed player dodge world movement': b'ownerWorldDodgeLocatorFrames',
        'material-specific footstep playback': b'groundMaterialEmitterVerified',
        # Several individual IDs are also in the stock animation lookup. This
        # consecutive sequence identifies the separate compiled action table.
        'extended authored dodge catalogue': pack('<6Q', 0x069b02c0df00849c, 0x069b05c0df0089b5,
                                                 0x08867d31789fde23, 0x08868231789fe6a2,
                                                 0x0b08f3e35113abe7, 0x13ddb1e30858f5fc),
    }
    missing = [label for label, field in fields.items() if field not in data]
    if not data.startswith(b'MZ') or missing:
        cli.exit(1, 'Missing compiled player presentation fields: '+', '.join(missing)+'\n')
    print('PASS compiled player presentation fields SHA-256', hashlib.sha256(data).hexdigest())


if __name__ == '__main__':
    main()
