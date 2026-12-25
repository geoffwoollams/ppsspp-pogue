#!/usr/bin/env python3
"""The colour in the middle of a PNG, as red green blue: colour.py FILE
With "text" after it: how far white reaches from left to right just above the middle, in thousandths of the width"""
import struct
import sys
import zlib

data = open(sys.argv[1], "rb").read()
width, height, depth, kind = struct.unpack(">IIBB", data[16:26])
at, packed = 8, b""
while at < len(data):
    size, name = struct.unpack(">I4s", data[at:at + 8])
    if name == b"IDAT": packed += data[at + 8:at + 8 + size]
    at += size + 12
each = {2: 3, 6: 4}[kind]
rows, before = zlib.decompress(packed), bytes(width * each)
white = set()
for y in range(height // 2 + 1):
    how, row = rows[y * (width * each + 1)], bytearray(rows[y * (width * each + 1) + 1:(y + 1) * (width * each + 1)])
    for i in range(len(row)):
        a, b, c = row[i - each] if i >= each else 0, before[i], before[i - each] if i >= each else 0
        p = a + b - c
        near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
        row[i] = row[i] + [0, a, b, (a + b) // 2, near][how] & 255
    before = row
    if y > height * 0.46: white.update(x for x in range(width) if min(row[x * each:x * each + 3]) > 200)
if sys.argv[2:] == ["text"]: sys.exit(print((max(white) - min(white)) * 1000 // width if white else 0))
print(*before[width // 2 * each:width // 2 * each + 3])
