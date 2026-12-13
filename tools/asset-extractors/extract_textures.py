#!/usr/bin/env python3
"""
Fatal Project (Xbox Recomp) - Offline Xbox XPR0 Texture Extractor
Extracts all textures from assets/ (.xp2, .pkx, .mdl, .xpr, .acs, .mpk, .xbx, .xph)
into PNG files named with the EXACT 16-hex-digit hash key expected by
Fatal Project's texture replacement engine (both PC and Android):

    {width}x{height}_{16-hex-key}_{FORMAT}.png

After upscaling any PNG (e.g. 2x/4x with Real-ESRGAN / ChaiNNer / Topaz / Upscayl),
simply copy the upscaled PNGs (keeping the 16-hex-digit hash in the filename) into:
  - PC:      textures/ (beside FatalProject.exe; supports Media/ subfolders)
  - Android: /storage/emulated/0/Fatal-Project/textures/ (supports Media/ subfolders)
and enable "Reemplazar Texturas Personalizadas" in the in-game menu.
"""

import argparse
import os
import struct
import sys
import zlib
from pathlib import Path

MASK64 = (1 << 64) - 1
HASH_INIT = 1469598103934665603
HASH_K0 = 0x9E3779B97F4A7C15
HASH_K1 = 0xE7037ED1A0B428DB

FORMAT_INFO = {
    0x00: ("L8", 8, True, False),
    0x01: ("AL8", 8, True, False),
    0x02: ("A1R5G5B5", 16, True, False),
    0x03: ("X1R5G5B5", 16, True, False),
    0x04: ("A4R4G4B4", 16, True, False),
    0x05: ("R5G6B5", 16, True, False),
    0x06: ("A8R8G8B8", 32, True, False),
    0x07: ("X8R8G8B8", 32, True, False),
    0x0B: ("P8", 8, True, False),
    0x0C: ("DXT1", 8, False, True),
    0x0E: ("DXT3", 16, False, True),
    0x0F: ("DXT5", 16, False, True),
    0x10: ("LIN_A1R5G5B5", 16, False, False),
    0x11: ("LIN_R5G6B5", 16, False, False),
    0x12: ("LIN_A8R8G8B8", 32, False, False),
    0x13: ("LIN_L8", 8, False, False),
    0x19: ("A8", 8, True, False),
    0x1A: ("A8L8", 16, True, False),
    0x1C: ("LIN_X1R5G5B5", 16, False, False),
    0x1D: ("LIN_A4R4G4B4", 16, False, False),
    0x1E: ("LIN_X8R8G8B8", 32, False, False),
    0x3A: ("A8B8G8R8", 32, True, False),
}


def _mix64(a: int, b: int) -> int:
    r = (a & MASK64) * (b & MASK64)
    return ((r & MASK64) ^ ((r >> 64) & MASK64)) & MASK64


def gpu_hash(data: bytes, h: int = HASH_INIT) -> int:
    """Exact bit-for-bit match of gpu::Hash() in sdk/runtime/gpu/shaders.cpp."""
    n = len(data)
    seed = (h ^ HASH_K0) & MASK64
    i = 0
    mv = memoryview(data)
    limit = n - 15
    while i < limit:
        x, y = struct.unpack_from("<QQ", mv, i)
        seed = _mix64(x ^ HASH_K1, y ^ seed)
        i += 16
    r = n - i
    if r:
        if r >= 8:
            x = struct.unpack_from("<Q", mv, i)[0]
            y = struct.unpack_from("<Q", mv, n - 8)[0]
        else:
            buf = data[i:n] + b"\x00" * (8 - r)
            x = struct.unpack("<Q", buf)[0]
            y = 0
        seed = _mix64(x ^ HASH_K1, y ^ seed ^ r)
    return _mix64(seed ^ HASH_K0, (n & MASK64) ^ HASH_K1)


def compute_texture_key(fmt: int, w: int, h: int, level0_bytes: bytes, palette_1024: bytes | None) -> int:
    """Exact bit-for-bit match of gpu::texturedumper::Key()."""
    shape = struct.pack("<III", fmt, w, h)
    key = gpu_hash(level0_bytes, gpu_hash(shape))
    if palette_1024 is not None:
        key = gpu_hash(palette_1024, key)
    return key if key else 1


def write_png_rgba(path: Path, width: int, height: int, rgba: bytes) -> None:
    """Pure-Python RGBA PNG writer (no external dependencies)."""
    stride = width * 4
    raw = bytearray((stride + 1) * height)
    mv = memoryview(rgba)
    for y in range(height):
        dst = y * (stride + 1)
        raw[dst] = 0  # filter type 0 (None)
        raw[dst + 1 : dst + 1 + stride] = mv[y * stride : (y + 1) * stride]

    def chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), level=6)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


_SWIZZLE_CACHE: dict[tuple[int, int], tuple[list[int], list[int]]] = {}


def _swizzle_tables(w: int, h: int) -> tuple[list[int], list[int]]:
    key = (w, h)
    cached = _SWIZZLE_CACHE.get(key)
    if cached is not None:
        return cached
    lx = (w - 1).bit_length() if w > 1 else 0
    ly = (h - 1).bit_length() if h > 1 else 0
    mx = my = 0
    bit = 1
    for i in range(max(lx, ly)):
        if i < lx:
            mx |= bit
            bit <<= 1
        if i < ly:
            my |= bit
            bit <<= 1

    def deposit(v: int, mask: int) -> int:
        r = 0
        b = 1
        m = mask
        while m:
            low = m & -m
            if v & b:
                r |= low
            m &= m - 1
            b <<= 1
        return r

    xo = [deposit(x, mx) for x in range(w)]
    yo = [deposit(y, my) for y in range(h)]
    _SWIZZLE_CACHE[key] = (xo, yo)
    return xo, yo


def _rgb565_to_rgb(c: int) -> tuple[int, int, int]:
    r = ((c >> 11) & 31)
    g = ((c >> 5) & 63)
    b = (c & 31)
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def decode_dxt(fmt: int, w: int, h: int, src: bytes) -> bytes:
    """Decode DXT1 (0x0C), DXT3 (0x0E), or DXT5 (0x0F) into RGBA bytes."""
    out = bytearray(w * h * 4)
    bw = max(1, (w + 3) // 4)
    bh = max(1, (h + 3) // 4)
    block_size = 8 if fmt == 0x0C else 16
    mv = memoryview(src)
    pos = 0
    for by in range(bh):
        for bx in range(bw):
            if pos + block_size > len(src):
                return bytes(out)
            if fmt == 0x0C:
                c0, c1, bits = struct.unpack_from("<HHI", mv, pos)
                pos += 8
                r0, g0, b0 = _rgb565_to_rgb(c0)
                r1, g1, b1 = _rgb565_to_rgb(c1)
                if c0 > c1:
                    pal = (
                        (r0, g0, b0, 255),
                        (r1, g1, b1, 255),
                        ((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3, 255),
                        ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3, 255),
                    )
                else:
                    pal = (
                        (r0, g0, b0, 255),
                        (r1, g1, b1, 255),
                        ((r0 + r1) // 2, (g0 + g1) // 2, (b0 + b1) // 2, 255),
                        (0, 0, 0, 0),
                    )
                for py in range(4):
                    y = by * 4 + py
                    if y >= h:
                        continue
                    row_off = y * w * 4
                    for px in range(4):
                        x = bx * 4 + px
                        if x >= w:
                            continue
                        idx = (bits >> ((py * 4 + px) * 2)) & 3
                        r, g, b, a = pal[idx]
                        o = row_off + x * 4
                        out[o] = r
                        out[o + 1] = g
                        out[o + 2] = b
                        out[o + 3] = a
            elif fmt == 0x0E:
                abits, c0, c1, bits = struct.unpack_from("<QHHI", mv, pos)
                pos += 16
                r0, g0, b0 = _rgb565_to_rgb(c0)
                r1, g1, b1 = _rgb565_to_rgb(c1)
                pal = (
                    (r0, g0, b0),
                    (r1, g1, b1),
                    ((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3),
                    ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3),
                )
                for py in range(4):
                    y = by * 4 + py
                    if y >= h:
                        continue
                    row_off = y * w * 4
                    for px in range(4):
                        x = bx * 4 + px
                        if x >= w:
                            continue
                        pidx = py * 4 + px
                        r, g, b = pal[(bits >> (pidx * 2)) & 3]
                        a = ((abits >> (pidx * 4)) & 0xF) * 17
                        o = row_off + x * 4
                        out[o] = r
                        out[o + 1] = g
                        out[o + 2] = b
                        out[o + 3] = a
            else:  # DXT5 (0x0F)
                a0, a1 = src[pos], src[pos + 1]
                abits = int.from_bytes(src[pos + 2 : pos + 8], "little")
                c0, c1, bits = struct.unpack_from("<HHI", mv, pos + 8)
                pos += 16
                if a0 > a1:
                    apal = (
                        a0, a1,
                        (6 * a0 + 1 * a1) // 7,
                        (5 * a0 + 2 * a1) // 7,
                        (4 * a0 + 3 * a1) // 7,
                        (3 * a0 + 4 * a1) // 7,
                        (2 * a0 + 5 * a1) // 7,
                        (1 * a0 + 6 * a1) // 7,
                    )
                else:
                    apal = (
                        a0, a1,
                        (4 * a0 + 1 * a1) // 5,
                        (3 * a0 + 2 * a1) // 5,
                        (2 * a0 + 3 * a1) // 5,
                        (1 * a0 + 4 * a1) // 5,
                        0, 255,
                    )
                r0, g0, b0 = _rgb565_to_rgb(c0)
                r1, g1, b1 = _rgb565_to_rgb(c1)
                pal = (
                    (r0, g0, b0),
                    (r1, g1, b1),
                    ((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3),
                    ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3),
                )
                for py in range(4):
                    y = by * 4 + py
                    if y >= h:
                        continue
                    row_off = y * w * 4
                    for px in range(4):
                        x = bx * 4 + px
                        if x >= w:
                            continue
                        pidx = py * 4 + px
                        r, g, b = pal[(bits >> (pidx * 2)) & 3]
                        a = apal[(abits >> (pidx * 3)) & 7]
                        o = row_off + x * 4
                        out[o] = r
                        out[o + 1] = g
                        out[o + 2] = b
                        out[o + 3] = a
    return bytes(out)


def decode_texture_rgba(fmt: int, w: int, h: int, src: bytes, palette_1024: bytes | None) -> bytes | None:
    info = FORMAT_INFO.get(fmt)
    if not info:
        return None
    _, bits, swizzled, compressed = info
    if compressed:
        return decode_dxt(fmt, w, h, src)

    out = bytearray(w * h * 4)
    bpp = bits // 8
    xo, yo = _swizzle_tables(w, h) if swizzled else (None, None)

    if fmt == 0x0B and palette_1024 is not None:
        # Palette entries are Xbox D3DFMT_A8R8G8B8 in little-endian memory: B, G, R, A
        pal_rgba = [
            bytes((palette_1024[i * 4 + 2], palette_1024[i * 4 + 1], palette_1024[i * 4 + 0], palette_1024[i * 4 + 3]))
            for i in range(256)
        ]
        for y in range(h):
            yy = yo[y]
            row_off = y * w * 4
            for x in range(w):
                idx = src[xo[x] | yy]
                o = row_off + x * 4
                out[o : o + 4] = pal_rgba[idx]
        return bytes(out)

    for y in range(h):
        yy = yo[y] if swizzled else y * w
        row_off = y * w * 4
        for x in range(w):
            si = ((xo[x] | yy) if swizzled else (yy + x)) * bpp
            o = row_off + x * 4
            if fmt in (0x04, 0x1D):  # A4R4G4B4
                v = src[si] | (src[si + 1] << 8)
                out[o] = ((v >> 8) & 15) * 17
                out[o + 1] = ((v >> 4) & 15) * 17
                out[o + 2] = (v & 15) * 17
                out[o + 3] = ((v >> 12) & 15) * 17
            elif fmt in (0x02, 0x10):  # A1R5G5B5
                v = src[si] | (src[si + 1] << 8)
                r, g, b = (v >> 10) & 31, (v >> 5) & 31, v & 31
                out[o] = (r << 3) | (r >> 2)
                out[o + 1] = (g << 3) | (g >> 2)
                out[o + 2] = (b << 3) | (b >> 2)
                out[o + 3] = 255 if (v & 0x8000) else 0
            elif fmt in (0x03, 0x1C):  # X1R5G5B5
                v = src[si] | (src[si + 1] << 8)
                r, g, b = (v >> 10) & 31, (v >> 5) & 31, v & 31
                out[o] = (r << 3) | (r >> 2)
                out[o + 1] = (g << 3) | (g >> 2)
                out[o + 2] = (b << 3) | (b >> 2)
                out[o + 3] = 255
            elif fmt in (0x05, 0x11):  # R5G6B5
                v = src[si] | (src[si + 1] << 8)
                r, g, b = _rgb565_to_rgb(v)
                out[o], out[o + 1], out[o + 2], out[o + 3] = r, g, b, 255
            elif fmt in (0x06, 0x12):  # A8R8G8B8 (BGRA in memory)
                out[o], out[o + 1], out[o + 2], out[o + 3] = src[si + 2], src[si + 1], src[si], src[si + 3]
            elif fmt in (0x07, 0x1E):  # X8R8G8B8
                out[o], out[o + 1], out[o + 2], out[o + 3] = src[si + 2], src[si + 1], src[si], 255
            elif fmt in (0x00, 0x13):  # L8
                v = src[si]
                out[o], out[o + 1], out[o + 2], out[o + 3] = v, v, v, 255
            elif fmt == 0x01:  # AL8
                v = src[si]
                out[o], out[o + 1], out[o + 2], out[o + 3] = v, v, v, v
            elif fmt == 0x19:  # A8
                out[o], out[o + 1], out[o + 2], out[o + 3] = 255, 255, 255, src[si]
            elif fmt == 0x1A:  # A8L8
                v = src[si]
                out[o], out[o + 1], out[o + 2], out[o + 3] = v, v, v, src[si + 1]
            elif fmt == 0x3A:  # A8B8G8R8
                out[o], out[o + 1], out[o + 2], out[o + 3] = src[si], src[si + 1], src[si + 2], src[si + 3]
            else:
                v = src[si]
                out[o], out[o + 1], out[o + 2], out[o + 3] = v, v, v, 255
    return bytes(out)


def level0_size(fmt: int, w: int, h: int) -> int:
    info = FORMAT_INFO.get(fmt)
    if not info:
        return 0
    _, bits, _, compressed = info
    if compressed:
        return max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * bits
    return w * h * bits // 8


def extract_xpr0_from_file(src_path: Path, rel_group: str, out_root: Path, seen_keys: set[int], flat: bool, limit: int) -> tuple[int, int]:
    data = src_path.read_bytes()
    extracted = 0
    skipped_dup = 0
    pos = 0
    n = len(data)
    while True:
        pos = data.find(b"XPR0", pos)
        if pos < 0 or pos + 12 > n:
            break
        _, total_sz, hdr_sz = struct.unpack_from("<4sII", data, pos)
        if hdr_sz < 16 or hdr_sz > total_sz or pos + total_sz > n:
            pos += 4
            continue

        data_base = pos + hdr_sz
        off = pos + 12
        end = pos + hdr_sz
        entries = []
        while off + 4 <= end:
            common = struct.unpack_from("<I", data, off)[0]
            if common == 0xFFFFFFFF or common == 0:
                break
            rtype = (common >> 16) & 0x7
            if rtype == 4 and off + 20 <= end:
                c, data_off, lock, fmt_field, sz_field = struct.unpack_from("<5I", data, off)
                entries.append(("TEX", c, data_off, fmt_field, sz_field))
                off += 20
            elif rtype == 3 and off + 12 <= end:
                c, data_off, lock = struct.unpack_from("<3I", data, off)
                entries.append(("PAL", c, data_off))
                off += 12
            else:
                break

        i = 0
        while i < len(entries):
            if limit > 0 and len(seen_keys) >= limit:
                return extracted, skipped_dup
            ent = entries[i]
            if ent[0] != "TEX":
                i += 1
                continue
            _, common, data_off, fmt_field, sz_field = ent
            tfmt = (fmt_field >> 8) & 0xFF
            cube = bool(fmt_field & 4)
            dims = (fmt_field >> 4) & 0xF
            if sz_field != 0 or cube or dims == 3:
                i += 1
                continue
            w = 1 << ((fmt_field >> 20) & 0xF)
            h = 1 << ((fmt_field >> 24) & 0xF)
            info = FORMAT_INFO.get(tfmt)
            if not info:
                i += 1
                continue
            fmt_name = info[0]
            l0_sz = level0_size(tfmt, w, h)
            tex_start = data_base + data_off
            tex_end = tex_start + l0_sz
            if tex_end > pos + total_sz:
                i += 1
                continue
            tex_bytes = data[tex_start:tex_end]

            pal_1024 = None
            if tfmt == 0x0B:
                # Find paired PAL immediately following (or nearest preceding/following PAL)
                pal_ent = None
                if i + 1 < len(entries) and entries[i + 1][0] == "PAL":
                    pal_ent = entries[i + 1]
                else:
                    for e in entries:
                        if e[0] == "PAL":
                            pal_ent = e
                            break
                if pal_ent is not None:
                    pal_common, pal_off = pal_ent[1], pal_ent[2]
                    size_code = (pal_common >> 30) & 3
                    pal_bytes_len = (256 >> size_code) * 4
                    pstart = data_base + pal_off
                    if pstart + pal_bytes_len <= pos + total_sz:
                        raw_pal = data[pstart : pstart + pal_bytes_len]
                        pal_1024 = raw_pal + b"\x00" * (1024 - len(raw_pal))
                if pal_1024 is None:
                    i += 1
                    continue

            key = compute_texture_key(tfmt, w, h, tex_bytes, pal_1024)
            if key in seen_keys:
                skipped_dup += 1
                i += 1
                continue
            seen_keys.add(key)

            rgba = decode_texture_rgba(tfmt, w, h, tex_bytes, pal_1024)
            if rgba is not None:
                fname = f"{w}x{h}_{key:016x}_{fmt_name}.png"
                if flat:
                    out_path = out_root / fname
                else:
                    out_path = out_root / rel_group / src_path.stem / fname
                write_png_rgba(out_path, w, h, rgba)
                extracted += 1
            i += 1

        pos += total_sz
    return extracted, skipped_dup


def main() -> int:
    ap = argparse.ArgumentParser(description="Extract all Fatal Project Xbox textures as hash-named PNGs.")
    ap.add_argument("--assets", default=None, help="Path to assets/ folder (default: <repo>/assets)")
    ap.add_argument("--out", default=None, help="Output folder (default: <repo>/extracted_textures)")
    ap.add_argument("--flat", action="store_true", help="Put all PNGs in one flat folder instead of grouping by asset")
    ap.add_argument("--limit", type=int, default=0, help="Stop after N unique textures (0 = extract all)")
    ap.add_argument("--filter", default="", help="Only scan files whose name contains this substring")
    args = ap.parse_args()

    repo = Path(__file__).resolve().parent.parent.parent
    assets_dir = Path(args.assets) if args.assets else (repo / "assets")
    out_dir = Path(args.out) if args.out else (repo / "build/pc/release/textures extracted")

    if not assets_dir.is_dir():
        print(f"ERROR: assets folder not found: {assets_dir}", file=sys.stderr)
        return 1

    valid_exts = {".xp2", ".pkx", ".mdl", ".xpr", ".acs", ".mpk", ".xbx", ".xph"}
    files: list[Path] = []
    for root, _, fns in os.walk(assets_dir):
        for fn in sorted(fns):
            p = Path(root) / fn
            if p.suffix.lower() not in valid_exts:
                continue
            if args.filter and args.filter.lower() not in fn.lower():
                continue
            files.append(p)

    print(f"Scanning {len(files)} asset archives in {assets_dir} ...")
    seen_keys: set[int] = set()
    total_extracted = 0
    total_dups = 0
    for idx, fpath in enumerate(files, 1):
        rel = fpath.parent.relative_to(assets_dir)
        rel_group = str(rel).replace("\\", "/") if str(rel) != "." else fpath.suffix.lstrip(".")
        ext_n, dup_n = extract_xpr0_from_file(fpath, rel_group, out_dir, seen_keys, args.flat, args.limit)
        total_extracted += ext_n
        total_dups += dup_n
        if idx % 100 == 0 or idx == len(files) or (args.limit > 0 and len(seen_keys) >= args.limit):
            print(f"  [{idx}/{len(files)}] unique extracted: {total_extracted} (duplicates skipped: {total_dups})")
        if args.limit > 0 and len(seen_keys) >= args.limit:
            break

    print(f"\nDone! Extracted {total_extracted} unique textures to: {out_dir}")
    print("Upscale any PNG (e.g. with ChaiNNer) and copy into:")
    print(f"  PC:      {repo / 'build/pc/release/textures'}")
    print("  Android: /storage/emulated/0/Fatal-Project/textures/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
