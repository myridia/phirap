#!/usr/bin/env python3
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SVG = ROOT / "phirap-small.svg"
RES = ROOT / "src" / "res"
ICNS = [(b"ic07", 128), (b"ic08", 256), (b"ic09", 512), (b"ic10", 1024),
        (b"ic11", 32), (b"ic12", 64), (b"ic13", 256), (b"ic14", 512)]


def render(size, kind):
    command = ["magick", "-background", "none", "-density", str(72 + size * 6 // 5), str(SVG),
               "-resize", f"{size}x{size}!", "-depth", "8", "-strip",
               "-define", "png:compression-level=9", f"{kind}:-"]
    return subprocess.run(command, check=True, stdout=subprocess.PIPE).stdout


def ico_entry(size):
    raw = render(size, "rgba")
    if len(raw) != size * size * 4:
        raise SystemExit(f"Unexpected picture size for {size}")
    colors = bytearray()
    mask = bytearray()
    for y in range(size - 1, -1, -1):
        row = raw[y * size * 4:(y + 1) * size * 4]
        bgra = bytearray(row)
        bgra[0::4], bgra[2::4] = row[2::4], row[0::4]
        colors += bgra
        bits = bytearray((size + 31) // 32 * 4)
        for x in range(size):
            if row[x * 4 + 3] == 0:
                bits[x // 8] |= 128 >> (x % 8)
        mask += bits
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(colors), 0, 0, 0, 0)
    return header + colors + mask


def write_ico(path, sizes):
    entries = [(size, ico_entry(size)) for size in sizes]
    offset = 6 + 16 * len(entries)
    head = struct.pack("<HHH", 0, 1, len(entries))
    for size, data in entries:
        head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    path.write_bytes(head + b"".join(data for _, data in entries))


def write_icns(path):
    parts = [(name, render(size, "png32")) for name, size in ICNS]
    toc = b"".join(name + struct.pack(">I", len(data) + 8) for name, data in parts)
    body = b"TOC " + struct.pack(">I", len(toc) + 8) + toc
    body += b"".join(name + struct.pack(">I", len(data) + 8) + data for name, data in parts)
    path.write_bytes(b"icns" + struct.pack(">I", len(body) + 8) + body)


def write_header(path):
    data = render(64, "png32")
    rows = ["    " + ", ".join(f"0x{value:02x}" for value in data[i:i + 14])
            for i in range(0, len(data), 14)]
    path.write_text("#ifndef PHIRAP_TRAY_ICON_H\n#define PHIRAP_TRAY_ICON_H\n\n"
                    "static const unsigned char i_TRAY_PNG[] = {\n" + ",\n".join(rows)
                    + "};\n\n#endif\n")


write_ico(RES / "logo48.ico", [16, 32, 48])
write_ico(RES / "logo256.ico", [16, 32, 48, 256])
write_icns(RES / "logo.icns")
write_header(ROOT / "src" / "tray_icon.h")
print("Icons written.")
