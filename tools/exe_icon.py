"""The icon of the original EXE as pixels, for appimage/make_appimage.py."""
import struct
import zlib

try:
    import pefile
except ImportError:
    pefile = None       # rgba needs it, png does not


def rgba(pe):
    """-> width, height, RGBA bytes of the icon with the most colours (32x32, 256 colours)"""
    best = None
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        for e in t.directory.entries if t.id == pefile.RESOURCE_TYPE["RT_ICON"] else ():
            d = e.directory.entries[0].data.struct
            b = pe.get_data(d.OffsetToData, d.Size)
            head, w, h, _, bits = struct.unpack_from("<IiiHH", b)
            if bits <= 8 and (best is None or bits > best[4]):
                best = b, head, w, h // 2, bits         # the height counts the mask too
    b, head, w, h, bits = best
    palette, pixels = head, head + (4 << bits)
    row, mask_row = (w * bits + 31) // 32 * 4, (w + 31) // 32 * 4
    mask = pixels + row * h
    out = bytearray()
    for y in reversed(range(h)):                        # stored bottom row first
        for x in range(w):
            i = b[pixels + y * row + x * bits // 8] >> (8 - bits - x * bits % 8) & ((1 << bits) - 1)
            blue, green, red = b[palette + 4 * i:palette + 4 * i + 3]
            clear = b[mask + y * mask_row + x // 8] >> (7 - x % 8) & 1
            out += bytes(4) if clear else bytes((red, green, blue, 255))
    return w, h, bytes(out)


def png(w, h, pixels, scale=1):
    """a PNG file, each pixel as a square of scale x scale"""
    rows = b""
    for y in range(h):
        line = b"".join(pixels[4 * (y * w + x):4 * (y * w + x) + 4] * scale for x in range(w))
        rows += (b"\0" + line) * scale

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))
