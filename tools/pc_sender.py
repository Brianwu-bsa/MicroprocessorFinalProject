# GenAI declaration: written with Claude (Anthropic) for the SEH500 project.
"""PC side of the heat-island node: sends Pearson weather to the board, shows its results.

Needs pyserial:  pip install pyserial

Usage (from the repo root):
  python tools/pc_sender.py                       list serial ports
  python tools/pc_sender.py COM5                  demo: Pearson = 21.0 C now, sent every 10 s
  python tools/pc_sender.py COM5 --temp 18.5 --rh 60 --wind 15
  python tools/pc_sender.py COM5 --replay         replay the 22 real hours in model/test_vectors.csv

On start it sends model/weights.bin once ('W' packet; --no-weights to skip), then
an 'S' packet every --period seconds. Everything the board sends is shown: 'R'
result packets are decoded, any other bytes are PRINTF text.

Packet format (README "Serial protocol"):
  0xAA | type | len lo | len hi | payload | XOR of type, both len bytes and payload
"""
import argparse
import csv
import datetime
import os
import struct
import sys
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
START = 0xAA
MAX_PAYLOAD = 556
KNOWN_TYPES = b"WSR"
FLAGS = {0: "normal", 1: "HOT SPOT", 2: "SENSOR ERROR"}


def encode(ptype, payload=b""):
    """One packet as bytes."""
    t = ord(ptype) if isinstance(ptype, str) else ptype
    n = len(payload)
    s = t ^ (n & 0xFF) ^ (n >> 8)
    for b in payload:
        s ^= b
    return bytes([START, t, n & 0xFF, n >> 8]) + bytes(payload) + bytes([s])


def sample_packet(temp10, rh10, wind10, hour, doy):
    return encode("S", struct.pack("<5h", temp10, rh10, wind10, hour, doy))


class StreamDecoder:
    """Splits the board's byte stream into packets and PRINTF text."""

    def __init__(self):
        self.buf = bytearray()

    def feed(self, data):
        """Returns a list of ("text", str) and ("packet", type_char, payload) items."""
        self.buf += data
        out = []
        while self.buf:
            if self.buf[0] != START:
                end = self.buf.find(bytes([START]))
                end = len(self.buf) if end < 0 else end
                out.append(("text", self.buf[:end].decode("ascii", "replace")))
                del self.buf[:end]
                continue
            if len(self.buf) < 4:
                break                                   # wait for the header
            ptype, n = self.buf[1], self.buf[2] | (self.buf[3] << 8)
            if ptype not in KNOWN_TYPES or n > MAX_PAYLOAD:
                del self.buf[0]                         # not a packet start
                continue
            if len(self.buf) < 5 + n:
                break                                   # wait for the rest
            s = 0
            for b in self.buf[1:4 + n]:
                s ^= b
            if s == self.buf[4 + n]:
                out.append(("packet", chr(ptype), bytes(self.buf[4:4 + n])))
                del self.buf[:5 + n]
            else:
                del self.buf[0]                         # bad checksum: resync
        return out


def describe_result(payload):
    if len(payload) != 7:
        return f"R packet with {len(payload)} bytes (expected 7)"
    block10, expected10, measured10, flag = struct.unpack("<3hB", payload)
    if flag == 2:
        return "board: SENSOR ERROR (DHT20 not answering) -> LED magenta"
    pearson10 = block10 - measured10
    return (f"board: block {block10 / 10:.1f} C, Pearson {pearson10 / 10:.1f} C | "
            f"measured gap {measured10 / 10:+.1f}, expected {expected10 / 10:+.1f}, "
            f"difference {(measured10 - expected10) / 10:+.1f} -> {FLAGS.get(flag, flag)}")


def reader(ser, stop):
    dec = StreamDecoder()
    while not stop.is_set():
        data = ser.read(ser.in_waiting or 1)
        for item in dec.feed(data):
            if item[0] == "text":
                sys.stdout.write(item[1])
            elif item[1] == "R":
                print("\n" + describe_result(item[2]))
            else:
                print(f"\n(board sent a '{item[1]}' packet, {len(item[2])} bytes)")
        sys.stdout.flush()


def replay_rows():
    path = os.path.join(ROOT, "model", "test_vectors.csv")
    with open(path, encoding="utf-8") as f:
        return [(r["time"], int(r["temp10"]), int(r["rh10"]), int(r["wind10"]),
                 int(r["hour"]), int(r["doy"])) for r in csv.DictReader(f)]


def list_ports():
    from serial.tools import list_ports
    ports = list(list_ports.comports())
    if not ports:
        print("No serial ports found. Is the board plugged in (OpenSDA USB port)?")
    for p in ports:
        print(f"  {p.device}: {p.description}")
    print("Run again with the board's port, e.g.  python tools/pc_sender.py COM5")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", nargs="?", help="serial port, e.g. COM5")
    ap.add_argument("--temp", type=float, default=21.0, help="Pearson temperature, C (default 21.0)")
    ap.add_argument("--rh", type=float, default=50.0, help="Pearson relative humidity, %% (default 50)")
    ap.add_argument("--wind", type=float, default=10.0, help="Pearson wind speed, km/h (default 10)")
    ap.add_argument("--hour", type=int, help="hour of day 0-23 (default: now)")
    ap.add_argument("--doy", type=int, help="day of year 1-366 (default: today)")
    ap.add_argument("--replay", action="store_true", help="cycle through the rows of model/test_vectors.csv")
    ap.add_argument("--period", type=float, default=10.0, help="seconds between samples (default 10)")
    ap.add_argument("--no-weights", action="store_true", help="don't send weights.bin first")
    ap.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()

    try:
        import serial
    except ImportError:
        sys.exit("pyserial is missing:  pip install pyserial")

    if not args.port:
        list_ports()
        return

    ser = serial.Serial(args.port, args.baud, timeout=0.1)
    stop = threading.Event()
    threading.Thread(target=reader, args=(ser, stop), daemon=True).start()
    print(f"Connected to {args.port} at {args.baud} baud. Ctrl+C to stop.")

    if not args.no_weights:
        blob = open(os.path.join(ROOT, "model", "weights.bin"), "rb").read()
        ser.write(encode("W", blob))
        print(f"sent weights.bin ({len(blob)} bytes)")

    rows = replay_rows() if args.replay else None
    i = 0
    try:
        while True:
            if rows:
                when, t10, rh10, w10, hour, doy = rows[i % len(rows)]
                i += 1
            else:
                now = datetime.datetime.now()
                when = "now"
                t10, rh10, w10 = round(args.temp * 10), round(args.rh * 10), round(args.wind * 10)
                hour = now.hour if args.hour is None else args.hour
                doy = now.timetuple().tm_yday if args.doy is None else args.doy
            ser.write(sample_packet(t10, rh10, w10, hour, doy))
            print(f"\nsent Pearson ({when}): {t10 / 10:.1f} C, {rh10 / 10:.0f} % RH, "
                  f"wind {w10 / 10:.0f} km/h, hour {hour}, day {doy}")
            time.sleep(args.period)
    except KeyboardInterrupt:
        pass
    finally:
        stop.set()
        ser.close()


if __name__ == "__main__":
    main()
