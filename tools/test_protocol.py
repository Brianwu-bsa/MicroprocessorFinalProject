# GenAI declaration: written with Claude (Anthropic) for the SEH500 project.
"""Checks that the PC sender (Python) and the board's parser (packet.c) agree.

No board needed: packet.c is compiled for the PC with gcc.
Usage (from the repo root):  python tools/test_protocol.py
"""
import os
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pc_sender import StreamDecoder, describe_result, encode, sample_packet  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "firmware", "heat_island", "source")
ok = True


def check(name, cond):
    global ok
    print(("PASS " if cond else "FAIL ") + name)
    ok &= bool(cond)


weights = open(os.path.join(ROOT, "model", "weights.bin"), "rb").read()
good_s = sample_packet(-53, 812, 154, 14, 200)
bad_sum = bytearray(sample_packet(1, 2, 3, 4, 5)); bad_sum[-1] ^= 0xFF
too_long = bytes([0xAA, ord("S"), 0xFF, 0x7F, 1, 2, 3])
stream = (b"\x00garbage" + good_s + bytes(bad_sum) + encode("W", weights)
          + too_long + b"\xAA" + sample_packet(250, 400, 100, 23, 366))

with tempfile.TemporaryDirectory() as tmp:
    exe = os.path.join(tmp, "packet_pc_test.exe")
    subprocess.run(["gcc", "-Wall", "-Wextra", "-I", SRC, os.path.join(ROOT, "tools", "packet_pc_test.c"),
                    os.path.join(SRC, "packet.c"), "-o", exe], check=True)
    data = os.path.join(tmp, "stream.bin")
    open(data, "wb").write(stream)
    lines = subprocess.run([exe, data], capture_output=True, text=True, check=True).stdout.split("\n")

packets = [l for l in lines if l and not l.startswith("R_HEX")]
check("board parser accepts exactly the 3 good packets", len(packets) == 3)
check("'S' packet decoded on the board side", packets[0] == "S 10 -53 200")
check("'W' packet (556 bytes) decoded", packets[1] == f"W 556 3 {struct.unpack('<h', weights[-2:])[0]}")
check("parser recovers after bad checksum / bad length", packets[2] == "S 10 250 366")

r_hex = next(l for l in lines if l.startswith("R_HEX")).split()[1]
items = StreamDecoder().feed(b"hello\r\n" + bytes.fromhex(r_hex) + b"bye")
check("PC decoder splits text and packets", [i[0] for i in items] == ["text", "packet", "text"])
check("PC decodes the board's 'R' packet",
      items[1][1] == "R" and struct.unpack("<3hB", items[1][2]) == (234, -12, 30, 1))
print("   ", describe_result(items[1][2]))

print("ALL PASS" if ok else "SOME TESTS FAILED")
sys.exit(0 if ok else 1)
