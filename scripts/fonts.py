#!/usr/bin/env python3
"""Make src/assets/ from the Noto fonts: the fonts games ask the console for, and the pictures of its buttons.

usage: scripts/fonts.py <folder with NotoSans-*.ttf and NotoSerif-*.ttf> <NotoSansCJK-Regular.ttc>
Needs Pillow. The results are in the repository: run it only to change them.
"""
import collections, pathlib, struct, sys, zlib
from PIL import Image, ImageDraw, ImageFont

out = pathlib.Path(__file__).resolve().parent.parent / "src/assets"
LATIN = [(0x20, 0x7E), (0xA0, 0x17F), (0x192, 0x192), (0x218, 0x21B), (0x2C6, 0x2DD), (0x384, 0x3CE), (0x400, 0x45F), (0x490, 0x491),
         (0x2010, 0x2027), (0x2030, 0x203A), (0x20AC, 0x20AC), (0x2116, 0x2122), (0x2190, 0x2193), (0x2212, 0x2265), (0x25A0, 0x25CF), (0xFFFD, 0xFFFD)]


def codes(font, number):
    """The characters a font has a picture for, from its cmap"""
    data = pathlib.Path(font).read_bytes()
    start = struct.unpack_from(">I", data, 12 + 4 * number)[0] if data[:4] == b"ttcf" else 0
    tables = {}
    for i in range(struct.unpack_from(">H", data, start + 4)[0]):
        tag, _, offset, _ = struct.unpack_from(">4sIII", data, start + 12 + 16 * i)
        tables[tag] = offset
    cmap, found = tables[b"cmap"], set()
    for i in range(struct.unpack_from(">H", data, cmap + 2)[0]):
        platform, encoding, offset = struct.unpack_from(">HHI", data, cmap + 4 + 8 * i)
        at = cmap + offset
        if struct.unpack_from(">H", data, at)[0] == 12 and platform in (0, 3):
            for j in range(struct.unpack_from(">I", data, at + 12)[0]):
                first, last, glyph = struct.unpack_from(">III", data, at + 16 + 12 * j)
                found.update(range(first, last + 1))
        elif struct.unpack_from(">H", data, at)[0] == 4 and platform in (0, 3):
            count = struct.unpack_from(">H", data, at + 6)[0] // 2
            ends = struct.unpack_from(f">{count}H", data, at + 14)
            starts = struct.unpack_from(f">{count}H", data, at + 16 + 2 * count)
            for a, b in zip(starts, ends):
                found.update(range(a, b + 1))
    return {c for c in found if c < 0xFFFE}


class Bits:
    """Numbers of any width, the lowest bit first"""
    def __init__(self):
        self.value, self.length = [], 0
        self.rest = 0

    def add(self, value, bits):
        self.rest |= (value & ((1 << bits) - 1)) << (self.length % 8)
        have = self.length % 8 + bits
        self.length += bits
        while have >= 8:
            self.value.append(self.rest & 255)
            self.rest >>= 8
            have -= 8

    def bytes(self, unit=4):
        if self.length % 8:
            self.add(0, 8 - self.length % 8)
        return bytes(self.value) + bytes(-len(self.value) % unit)


def packed(pixels, bits):
    """Runs of the same value and stretches of different ones, in half bytes"""
    i, n = 0, len(pixels)
    while i < n:
        run = 1
        while run < 8 and i + run < n and pixels[i + run] == pixels[i]:
            run += 1
        if run > 1:
            bits.add(run - 1, 4), bits.add(pixels[i], 4)
            i += run
            continue
        j = i + 1
        while j < n and j - i < 8 and not (j + 2 < n and pixels[j] == pixels[j + 1] == pixels[j + 2]):
            j += 1
        bits.add(16 - (j - i), 4)
        for k in range(i, j):
            bits.add(pixels[k], 4)
        i = j


def pgf(path, font, number, size, wanted, name, style):
    em = size / 64 * 128 / 72  # in pixels: the console counts in points, at 128 to the inch
    face = ImageFont.truetype(str(font), em, index=number, layout_engine=ImageFont.Layout.BASIC)
    chars = sorted(codes(font, number) & set(wanted))
    glyphs = []
    for c in chars:
        mask, (left, top) = face.getmask2(chr(c), mode="L", anchor="ls")
        w, h = mask.size
        rows = [[(mask[y * w + x] * 15 + 127) // 255 for x in range(w)] for y in range(h)]
        # without empty edges
        while rows and not any(rows[0]):
            rows.pop(0)
            top += 1
        while rows and not any(rows[-1]):
            rows.pop()
        while rows and not any(r[0] for r in rows):
            rows = [r[1:] for r in rows]
            left += 1
        while rows and not any(r[-1] for r in rows):
            rows = [r[:-1] for r in rows]
        w, h = (len(rows[0]), len(rows)) if rows else (0, 0)
        if not rows:
            left = top = 0
        assert w < 128 and h < 128 and -64 <= left < 64 and -64 <= -top < 64, hex(c)
        across = round(face.getlength(chr(c)) * 64)
        glyphs.append((rows, w, h, left, -top, (w * 64, h * 64), (left * 64, -w * 32), (-top * 64, round(em * 4)), (across, round(em * 64))))
    # the measures many share go into tables
    tables = [[pair for pair, _ in collections.Counter(g[5 + i] for g in glyphs).most_common(255)] for i in range(4)]
    places = [{pair: i for i, pair in enumerate(table)} for table in tables]
    data, pointers = bytearray(), []
    for rows, w, h, left, top, *measures in glyphs:
        flat = [p for r in rows for p in r]
        turned = [r[x] for x in range(w) for r in rows]
        best = None
        for way, pixels in ((1, flat), (2, turned)):
            bits = Bits()
            packed(pixels, bits)
            if best is None or bits.length < best[1].length:
                best = way, bits
        flags = best[0]
        rest = Bits()
        for i, pair in enumerate(measures):
            if pair in places[i]:
                flags |= 4 << i
                rest.add(places[i][pair], 8)
            else:
                rest.add(pair[0], 32), rest.add(pair[1], 32)
        body = rest.bytes(1) + best[1].bytes(1)
        head = Bits()
        head.add(8 + len(body), 14), head.add(w, 7), head.add(h, 7), head.add(left, 7), head.add(top, 7), head.add(flags, 6), head.add(0, 16)
        glyph = head.bytes(1) + body
        pointers.append(len(data) // 4)
        data += glyph + bytes(-len(glyph) % 4)
    data += bytes(64)  # a reader may look at a whole head past the last one
    first, last, index = chars[0], chars[-1], {c: i for i, c in enumerate(chars)}
    char_bits = (len(chars) + 1).bit_length()
    pointer_bits = max(pointers).bit_length()
    table, where = Bits(), Bits()
    for c in range(first, last + 1):
        table.add(index.get(c, (1 << char_bits) - 1), char_bits)
    for p in pointers:
        where.add(p, pointer_bits)
    measure = lambda i, j, f: f(g[i][j] for g in glyphs)
    head = struct.pack("<HH4sii", 0, 392, b"PGF0", 2, 6)
    head += struct.pack("<iiii", last - first + 1, len(chars), char_bits, pointer_bits)
    head += struct.pack("<2xBx", 4) + struct.pack("<iiii", size, size, 0x2000, 0x2000)
    head += b"\0" + name.encode().ljust(64, b"\0") + style.encode().ljust(64, b"\0") + b"\0"
    head += struct.pack("<HH26x", first, last)
    head += struct.pack("<6i", measure(7, 0, max), min(g[7][0] - g[5][1] for g in glyphs), measure(6, 0, max), measure(7, 0, min), measure(6, 1, min), measure(7, 1, max))
    head += struct.pack("<4i", measure(8, 0, max), measure(8, 1, max), measure(5, 0, max), measure(5, 1, max))
    head += struct.pack("<HH2x", max(g[1] for g in glyphs), max(g[2] for g in glyphs))
    head += struct.pack("<4B102x", *map(len, tables)) + struct.pack("<iifii8x", 0, 0, 0.0, 0, 0)
    assert len(head) == 392, len(head)
    body = b"".join(struct.pack("<ii", *pair) for t in tables for pair in t)
    path.write_bytes(head + body + table.bytes() + where.bytes() + data)
    print(f"{path.name}: {len(chars)} characters, {path.stat().st_size} bytes")


def buttons():
    """The pictures the console's own windows use: one image and a list of where each is in it"""
    size, big = 64, 8
    names = ["I_CROSS", "I_CIRCLE", "I_SQUARE", "I_TRIANGLE"]
    image = Image.new("L", (size * 4 * big, size * big), 0)
    draw = ImageDraw.Draw(image)
    for i, name in enumerate(names):
        x, a, b, line = i * size * big, 6 * big, 58 * big, 5 * big
        draw.ellipse((x + 2 * big, 2 * big, x + 62 * big, 62 * big), outline=255, width=3 * big)
        a, b, m = 19 * big, 45 * big, 32 * big
        if name == "I_CROSS":
            draw.line((x + a, a, x + b, b), fill=255, width=line), draw.line((x + a, b, x + b, a), fill=255, width=line)
        elif name == "I_CIRCLE":
            draw.ellipse((x + 16 * big, 16 * big, x + 48 * big, 48 * big), outline=255, width=line)
        elif name == "I_SQUARE":
            draw.rectangle((x + a, a, x + b, b), outline=255, width=line)
        else:
            draw.polygon(((x + m, 14 * big), (x + 48 * big, 42 * big), (x + 16 * big, 42 * big)), outline=255, width=line)
    image = image.resize((size * 4, size), Image.LANCZOS)
    pixels = b"".join(struct.pack("<H", 0xFFF0 | (p * 15 + 127) // 255) for p in image.tobytes())
    (out / "ppge_atlas.zim").write_bytes(struct.pack("<4sIII", b"ZIMG", size * 4, size, 1 | 256) + zlib.compress(pixels, 9))
    meta = struct.pack("<4siii", b"ATLA", 0, 0, len(names))
    for i, name in enumerate(names):
        meta += struct.pack("<4fii32s", i / 4, 0, (i + 1) / 4, 1, size, size, name.encode())
    (out / "ppge_atlas.meta").write_bytes(meta)


def main(folder, cjk):
    folder = pathlib.Path(folder)
    latin = [c for a, b in LATIN for c in range(a, b + 1)]
    two = lambda codec: [ord(s) for a in range(0x81, 0xFF) for b in range(0x40, 0xFF) if len(s := bytes((a, b)).decode(codec, "ignore")) == 1]
    for number in range(16):
        family = "Serif" if number % 2 else "Sans"
        style = ("Regular", "Italic", "Bold", "BoldItalic")[number // 2 % 4]
        pgf(out / f"font/ltn{number}.pgf", folder / f"Noto{family}-{style}.ttf", 0, 0x288 if number < 8 else 0x1C0, latin, f"Noto {family}", style)
    kana = list(range(0xFF61, 0xFFA0))
    pgf(out / "font/jpn0.pgf", cjk, 0, 0x288, latin + kana + two("cp932"), "Noto Sans CJK JP", "Regular")
    pgf(out / "font/kr0.pgf", cjk, 1, 0x288, latin + two("euc_kr") + list(range(0xAC00, 0xD7A4)), "Noto Sans CJK KR", "Regular")
    pgf(out / "font/zh_gb.pgf", cjk, 2, 0x288, latin + two("gb2312") + two("big5"), "Noto Sans CJK SC", "Regular")
    buttons()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
