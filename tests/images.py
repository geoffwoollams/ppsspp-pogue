#!/usr/bin/env python3
"""Make what tests/run.sh plays and looks at: games around tests/program, and files that are none. usage: images.py FOLDER PROGRAM.elf"""
import pathlib, struct, sys, zlib

out, elf = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]).read_bytes()
SECTOR = 2048


def sfo(**values):
    keys, data, table = b"", b"", b""
    for key, value in sorted(values.items()):
        raw, kind, room = (struct.pack("<I", value), 0x404, 4) if isinstance(value, int) else (value.encode() + b"\0", 0x204, 0)
        size = len(raw)
        raw += bytes(-len(raw) % 4)
        table += struct.pack("<HHIII", len(keys), kind, size, len(raw), len(data))
        keys += key.encode() + b"\0"
        data += raw
    keys += bytes(-len(keys) % 4)
    start = 20 + len(table)
    return struct.pack("<4sIIII", b"\0PSF", 0x101, start, start + len(keys), len(values)) + table + keys + data


def png(width, height, colour):
    chunk = lambda name, data: struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    rows = (b"\0" + bytes(colour) * width) * height
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


def pbp(*parts):
    """PARAM.SFO, ICON0.PNG, ICON1.PMF, PIC0.PNG, PIC1.PNG, SND0.AT3, DATA.PSP, DATA.PSAR"""
    offsets, at = [], 40
    for part in parts:
        offsets.append(at)
        at += len(part)
    return b"\0PBP" + struct.pack("<I8I", 0x10000, *offsets) + b"".join(parts)


def iso(files, system=b"PSP GAME"):
    """An ISO 9660 image of a dictionary of names, with dictionaries for folders"""
    both = lambda n: struct.pack("<I", n) + struct.pack(">I", n)
    short = lambda n: struct.pack("<H", n) + struct.pack(">H", n)
    sectors, tree = {}, []

    def walk(folder, parent):
        place = len(tree)
        tree.append([folder, parent, 0])
        for name, what in folder.items():
            if isinstance(what, dict):
                walk(what, place)
    walk(files, 0)
    after = 20
    for each in tree:
        each[2], after = after, after + 1
    where = {}
    for folder, _, _ in tree:
        for name, what in folder.items():
            if not isinstance(what, dict):
                where[id(folder), name] = after
                after += (len(what) + SECTOR - 1) // SECTOR or 1
    place_of = {id(each[0]): each[2] for each in tree}

    def record(name, at, size, flags):
        name = name if isinstance(name, bytes) else name.encode()
        body = both(at) + both(size) + bytes((126, 1, 1, 0, 0, 0, 0)) + bytes((flags, 0, 0)) + short(1) + bytes((len(name),)) + name
        body = b"\0" + body + bytes((len(body)) % 2)
        return bytes((len(body) + 1,)) + body
    image = bytearray(after * SECTOR)
    for folder, parent, at in tree:
        data = record(b"\0", at, SECTOR, 2) + record(b"\1", tree[parent][2], SECTOR, 2)
        for name, what in sorted(folder.items()):
            data += record(name, place_of[id(what)], SECTOR, 2) if isinstance(what, dict) else record(name, where[id(folder), name], len(what), 0)
        image[at * SECTOR:at * SECTOR + len(data)] = data
        for name, what in folder.items():
            if not isinstance(what, dict):
                start = where[id(folder), name] * SECTOR
                image[start:start + len(what)] = what
    volume = b"\1CD001\1\0" + system.ljust(32) + b"TEST".ljust(32) + bytes(8) + both(after) + bytes(32) + short(1) + short(1) + short(SECTOR) + both(10)
    volume += struct.pack("<II", 18, 0) + struct.pack(">II", 19, 0) + record(b"\0", 20, SECTOR, 2)
    image[16 * SECTOR:16 * SECTOR + len(volume)] = volume
    image[17 * SECTOR:17 * SECTOR + 7] = b"\xffCD001\1"
    for sector, order in ((18, "<"), (19, ">")):
        path = struct.pack(order + "BBIH", 1, 0, 20, 1) + b"\0\0"
        image[sector * SECTOR:sector * SECTOR + len(path)] = path
    return bytes(image)


def cso(image, block=2048):
    blocks, data, index = len(image) // block, b"", []
    at = 24 + 4 * (blocks + 1)
    for i in range(blocks):
        raw = image[i * block:(i + 1) * block]
        packer = zlib.compressobj(9, zlib.DEFLATED, -15)
        small = packer.compress(raw) + packer.flush()
        index.append(at + len(data) | (0 if len(small) < block else 1 << 31))
        data += small if len(small) < block else raw
    index.append(at + len(data))
    return struct.pack("<4sIQIBBH", b"CISO", 24, len(image), block, 1, 0, 0) + struct.pack(f"<{blocks + 1}I", *index) + data


def put(name, data):
    path = out / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


icon, back = png(144, 80, (250, 40, 30)), png(480, 272, (20, 40, 200))
param = sfo(CATEGORY="UG", DISC_ID="TEST00001", DISC_VERSION="1.02", TITLE="Test Program", PSP_SYSTEM_VER="6.60", BOOTABLE=1)
disc = iso({"PSP_GAME": {"PARAM.SFO": param, "ICON0.PNG": icon, "PIC1.PNG": back, "SYSDIR": {"EBOOT.BIN": elf, "BOOT.BIN": elf}}, "UMD_DATA.BIN": b"TEST-00001|0123456789ABCDEF|0001|G"})
put("Test Program (Europe).iso", disc)
put("packed.cso", cso(disc))
home = sfo(CATEGORY="MG", DISC_ID="TEST00002", DISC_VERSION="1.00", TITLE="Homebrew", PSP_SYSTEM_VER="1.50", BOOTABLE=1)
put("homebrew/EBOOT.PBP", pbp(home, icon, b"", b"", back, b"", elf, b""))
put("alone.pbp", pbp(home, icon, b"", b"", back, b"", elf, b""))
put("odd/psx.pbp", pbp(sfo(CATEGORY="ME", DISC_ID="SLES99901", TITLE="Another Console"), icon, b"", b"", b"", b"", b"~PSP" + bytes(400), b"PSISOIMG0000" + bytes(70000)))
put("odd/cut.iso", disc[:17 * SECTOR])
put("odd/half.iso", disc[:30 * SECTOR])
put("odd/cut.cso", cso(disc)[:3000])
put("odd/empty.iso", b"")
put("odd/noise.iso", bytes((i * i * 7 + i // 256) % 256 for i in range(200000)))
put("odd/noise.cso", b"CISO" + bytes((i * 31) % 256 for i in range(9000)))
put("odd/noise.pbp", b"\0PBP" + bytes((i * 31) % 256 for i in range(9000)))
put("odd/noise.chd", b"MComprHD" + bytes((i * 31) % 256 for i in range(9000)))
put("odd/other.iso", iso({"SYSTEM.CNF": b"BOOT2 = cdrom0:\\TEST_000.00;1\r\n"}, b"PLAYSTATION"))
put("odd/psx.iso", iso({"SYSTEM.CNF": b"BOOT = cdrom:\\TEST_000.00;1\r\n"}, b"PLAYSTATION"))
put("odd/no-program.iso", iso({"PSP_GAME": {"PARAM.SFO": param, "SYSDIR": {"EBOOT.BIN": b"nothing"}}}))
put("odd/text.txt", b"not a game")
(out / "odd/nothing").mkdir(exist_ok=True)
