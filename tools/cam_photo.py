"""Take photos from the ESP32-CAM (stripe_test or light_rx sketch).
Usage: cam_photo.py PORT OUTDIR name:exposure:gain [name:exposure:gain ...]"""
import sys, time, serial
from PIL import Image

port, outdir, shots = sys.argv[1], sys.argv[2], sys.argv[3:]
s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 2
s.dtr = s.rts = False
s.open()
restore = ("4", "10")           # stripe_test defaults

def wait_line(prefix, secs):
    end = time.time() + secs
    while time.time() < end:
        line = s.readline().decode("ascii", "replace").strip()
        if line.startswith(prefix):
            return line
    raise SystemExit(f"timed out waiting for {prefix!r}")

try:
    first = wait_line(("stripes=", "STAT", "RX"), 15)
    if not first.startswith("stripes="):
        restore = ("2", "30")   # light_rx receive settings
    for shot in shots:
        name, exposure, gain = shot.split(":")
        s.write(f"e{exposure}\n".encode()); wait_line("exposure=", 10)
        s.write(f"g{gain}\n".encode()); wait_line("gain=", 10)
        s.write(b"p")
        _, w, h, n = wait_line("IMG", 15).split()
        w, h, n = int(w), int(h), int(n)
        data = b""
        end = time.time() + 20
        while len(data) < n and time.time() < end:
            data += s.read(n - len(data))
        if len(data) != n:
            raise SystemExit(f"{name}: only {len(data)} of {n} bytes")
        ok = b"END" in s.read(6)
        path = f"{outdir}/{name}.png"
        Image.frombytes("L", (w, h), data).resize((w * 2, h * 2), Image.NEAREST).save(path)
        print(f"{path} {w}x{h} min={min(data)} max={max(data)} mean={sum(data)/n:.1f} complete={ok}")
finally:
    s.write(f"e{restore[0]}\n".encode()); time.sleep(1.5)
    s.write(f"g{restore[1]}\n".encode()); time.sleep(1.5)
    s.close()
