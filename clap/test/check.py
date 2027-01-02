# Plays NOTES on each piano and holds how loud it is, tenth of a second by tenth and side by side, to levels.json, so a
# build that sounds different is caught. Another compiler or kind of machine comes within a hundredth of a dB.
#   make test
# It's given the tonreto to play them by. With --write after that, it takes the sound as it is now for what it should be.
import json, math, os, struct, subprocess, sys, tempfile, wave

HERE = os.path.dirname(os.path.abspath(__file__)); LEVELS = os.path.join(HERE, 'levels.json')
WAYS = {'German D Grand': [], 'Japanese CF Grand': ['--piano', 'japanese-cf-grand'], 'Japanese EX Grand': ['--piano', 'japanese-ex-grand'],
        'Lite mode': ['--lite-mode', 'on'], 'settings moved': ['--strike', 'off', '--sustain', '1.5', '--brightness', '4', '--reverb', 'off', '--high', '-6']}
# Both ends of the keyboard, soft and hard, a key struck again as it rings, and the pedal: ms from the start, ms held, key and velocity
NOTES = (0, 900, 60, 64), (300, 600, 64, 40), (600, 300, 67, 100), (1000, 500, 21, 90), (1200, 300, 108, 110), (1500, 200, 36, 50), (1700, 200, 43, 60), (1900, 200, 51, 70), \
        (2100, 200, 60, 80), (2300, 200, 68, 90), (2500, 200, 78, 100), (2700, 200, 86, 127), (2900, 100, 69, 30), (3000, 100, 69, 75), (3100, 300, 69, 120)
PEDAL = 1500, 2000
NEAR, QUIET = 0.02, -70.0   # dB a level may be off by, and dB under which one isn't asked


def midi():
    """NOTES as a MIDI file, whose ticks are each a ms. At one moment the pedal comes up, then keys do, the pedal goes down, and keys are struck"""
    events = [(sum(PEDAL), 0, (0xB0, 64, 0)), (PEDAL[0], 2, (0xB0, 64, 127))] + [(a + long, 1, (0x80, key, 0)) for a, long, key, _ in NOTES] + [(a, 3, (0x90, key, hard)) for a, _, key, hard in NOTES]
    track, last = b'\0\xff\x51\x03' + (500000).to_bytes(3, 'big'), 0
    for at, _, said in sorted(events, key=lambda e: e[:2]): gap = at - last; last = at; track += bytes([gap >> 7 | 0x80, gap & 0x7F] if gap > 127 else [gap]) + bytes(said)
    track += b'\0\xff\x2f\0'; return b'MThd' + struct.pack('>IHHH', 6, 0, 1, 500) + b'MTrk' + struct.pack('>I', len(track)) + track


def levels(tool, options):
    with tempfile.TemporaryDirectory() as at:
        out = os.path.join(at, 'out.wav'); subprocess.run([tool, '-', out, *options], input=midi(), check=True, stdout=subprocess.DEVNULL)
        with wave.open(out) as w: rate, sound = w.getframerate(), w.readframes(w.getnframes())
    step = rate // 10 * 6; both = []
    for side in (0, 3):
        for a in range(0, len(sound) - step + 1, step):
            power = sum(int.from_bytes(sound[i:i + 3], 'little', signed=True) ** 2 for i in range(a + side, a + step, 6)) / (step // 6) / 2 ** 46
            both.append(round(10 * math.log10(power + 1e-12), 3))
    return both


if __name__ == '__main__':
    now = {name: levels(sys.argv[1], options) for name, options in WAYS.items()}
    if '--write' in sys.argv: json.dump(now, open(LEVELS, 'w'), indent=0); print(f'written to {LEVELS}'); sys.exit()
    was = json.load(open(LEVELS)); wrong = 0
    for name, has in now.items():
        off = [abs(a - b) for a, b in zip(has, was[name]) if max(a, b) > QUIET]; good = len(has) == len(was[name]) and max(off) <= NEAR; wrong += not good
        print(f'{"ok  " if good else "FAIL"}  {name}: {max(off):.3f} dB off at the most, over {len(has) // 2 / 10} s' + ('' if len(has) == len(was[name]) else f', for {len(was[name]) // 2 / 10} s'))
    sys.exit(bool(wrong))
