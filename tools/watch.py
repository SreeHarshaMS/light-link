"""Live view of what the ESP32-CAM receives through the light.
Usage: watch.py [PORT]     Press Ctrl+C to stop."""
import re, sys, time
import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM17"
s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 1
s.dtr = s.rts = False          # do not reset the board
try:
    s.open()
except serial.SerialException:
    sys.exit(f"Cannot open {port}. Is the ESP32-CAM plugged in, and is Serial Monitor closed?")

print(f"Listening to the camera on {port}. Press Ctrl+C to stop.\n", flush=True)
letters, words, last = {}, 0, time.time()
try:
    while True:
        line = s.readline().decode("ascii", "replace").strip()
        if not line:
            if time.time() - last > 8:
                print("  (no data from the camera - check its USB cable)", flush=True)
                last = time.time()
            continue
        last = time.time()
        m = re.match(r"RX letter (\d+) = '(.)' quality=([\d.]+)", line)
        if m:
            letters[int(m[1])] = m[2]
            shown = " ".join(letters.get(i, "_") for i in range(1, max(letters) + 1))
            print(f"  got {m[2]}   {shown}", flush=True)
        elif line.startswith("WORD"):
            words += 1
            m = re.match(r'WORD "(.*)" in ([\d.]+) s', line)
            print(f"\n  >>>  {m[1]}  <<<   received in {m[2]} s   (total: {words})\n" if m else line, flush=True)
            letters = {}
        elif line.startswith("STAT") and "with_packet=0 " in line:
            print("  (cannot read the LED - line up the camera, 1-2 cm above it)", flush=True)
        elif line.startswith("Camera"):
            print("  " + line, flush=True)
except KeyboardInterrupt:
    print(f"\nStopped. {words} words received.")
except serial.SerialException:
    print("\nThe camera was unplugged.")
finally:
    s.close()
