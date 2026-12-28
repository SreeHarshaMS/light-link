"""Decode light_tx packets from ESP32-CAM photos.
Usage: decode_light.py photo.png [...]   or   decode_light.py --selftest"""
import random, sys

ROWS_PER_SLOT = 3.445   # measured: 500 Hz gave 6.89 rows per band
SLOTS = 38

def crc8(b):
    c = 0xFF ^ b
    for _ in range(8):
        c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c

def packet(b):
    v = (b << 8) | crc8(b)
    out = [1, 1, 1, 0, 0, 0]
    for i in range(15, -1, -1):
        bit = v >> i & 1
        out += [bit, 1 - bit]
    return out

def profile(path):
    """Average brightness of each row, using only the columns lit by the LED."""
    from PIL import Image
    im = Image.open(path).convert("L").resize((320, 240), Image.NEAREST)
    px = im.load()
    cols = [sum(px[x, y] for y in range(240)) for x in range(320)]
    use = [x for x in range(320) if cols[x] > 0.5 * max(cols)]
    return [sum(px[x, y] for x in use) / len(use) for y in range(240)]

def decode(rows):
    """Return (byte, quality, start row) for each distinct valid packet."""
    def at(y):
        i = int(y); f = y - i
        return rows[i] * (1 - f) + rows[min(i + 1, len(rows) - 1)] * f
    found, start = [], 0.5
    while start + SLOTS * ROWS_PER_SLOT < len(rows) - 1:
        c = [start + (i + 0.5) * ROWS_PER_SLOT for i in range(SLOTS)]
        v = [(at(y - 0.7) + at(y) + at(y + 0.7)) / 3 for y in c]
        hi, lo = v[0:3], v[3:6]
        sync = (sum(hi) - sum(lo)) / (sum(hi) + sum(lo) + 6)
        if min(hi) > max(lo) and sync > 0.15:
            diffs = [(v[i] - v[i + 1]) / (v[i] + v[i + 1] + 2) for i in range(6, SLOTS, 2)]
            q = min(abs(d) for d in diffs)
            word = 0
            for d in diffs:
                word = word << 1 | (d > 0)
            if q > 0.10 and crc8(word >> 8) == word & 0xFF:
                found.append((word >> 8, q, start))
        start += 0.25
    best = []
    for f in sorted(found, key=lambda f: -f[1]):
        if all(abs(f[2] - b[2]) > 2 * ROWS_PER_SLOT for b in best):
            best.append(f)
    return best

def selftest(trials=400):
    rnd = random.Random(1)
    ok = none = wrong = 0
    for _ in range(trials):
        b = rnd.randrange(256); p = packet(b); phase = rnd.random() * SLOTS
        rows = []
        for y in range(240):
            on = sum(p[int(phase + (y + k / 4) / ROWS_PER_SLOT) % SLOTS] for k in range(4)) / 4
            rows.append(max(0, 5 + on * (80 - 0.2 * y) + rnd.gauss(0, 4)))
        got = [d[0] for d in decode(rows)]
        if not got: none += 1
        elif all(g == b for g in got): ok += 1
        else: wrong += 1
    junk = sum(bool(decode([max(0, 40 + rnd.gauss(0, 15)) for _ in range(240)])) for _ in range(trials))
    print(f"simulated packets: {ok} correct, {none} not found, {wrong} wrong, of {trials}")
    print(f"pure noise: {junk} false packets of {trials}")

if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
    else:
        for path in sys.argv[1:]:
            res = decode(profile(path))
            name = path.replace("\\", "/").split("/")[-1]
            if not res: print(f"{name}: no valid packet")
            for b, q, s in res:
                print(f"{name}: byte 0x{b:02X} = {chr(b)!r}, CRC OK, weakest bit contrast {q:.2f}, starts at row {s:.0f}")
