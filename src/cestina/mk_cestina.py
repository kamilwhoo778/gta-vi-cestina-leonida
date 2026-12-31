#!/usr/bin/env python3
"""Čeština: the Czech game texts the payload puts into the game (cestina.h).

  python3 mk_cestina.py --from-elf GTA6-Cestina-PS5-experimentalni.elf cestina.bin.gz
      takes the texts out of DANOdre's PS5 payload (github.com/DANOdre/cestiny, release ps5-experimentalni-20261229,
      the Czech translation of the PC version, keyed by the game's 32-bit label hashes) and writes the pack, gzipped
  python3 mk_cestina.py --from-data cestina-data.tar.gz cestina.bin.gz new.bin.gz
      DANOdre's newest texts (the cestina-data.tar.gz of their Grand Theft Auto VI release) over those of the pack:
      what cestina-sync does when they publish a new version
  python3 mk_cestina.py --unpack cestina.bin.gz obj/cestina.bin
      what make does: the pack as the payload embeds it

Pack (little endian): "CZT1", u32 N, u32 bytes of text, u32 crc32 of what follows; u32 hash[N] sorted; u32 offset[N]
into the text; the texts, each ending in a 0, every one once.
"""
import gzip
import hashlib
import struct
import sys
import zlib

ELF_SHA = "e3752b09fcac792adb0be748e3edd7b0a6de931e6b48f5a30966fe167745d47e"
N, HASHES, UAZ = 563859, 0x18200, 0x24FFB0     # brisoleg's payload v1.0.0 layout, as vytvor_cz_payload.py has it


def texts_from_elf(path):
    b = open(path, "rb").read()
    if hashlib.sha256(b).hexdigest() != ELF_SHA:
        sys.exit(f"{path}: not GTA6-Cestina-PS5-experimentalni.elf of ps5-experimentalni-20261229")
    hs = struct.unpack_from(f"<{N}I", b, HASHES)
    magic, nch, total, _, _, crc = struct.unpack_from("<6I", b, UAZ)
    assert magic == 0x315A4155
    sizes = struct.unpack_from(f"<{nch}I", b, UAZ + 24)
    p, data = UAZ + 24 + 4 * nch, bytearray()
    for s in sizes:
        data += zlib.decompressobj(-15).decompress(b[p:p + s])
        p += s
    assert len(data) == total and zlib.crc32(data) == crc
    out = {}
    for i, h in enumerate(hs):
        off, ln = struct.unpack_from("<II", data, 8 * i)
        out[h] = bytes(data[off:off + ln])
    return out


def joaat(t):
    h = 0
    for c in t.lower().encode("utf-8"):
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def label(k):
    if len(k) == 10 and k.startswith("0x"):
        try:
            return int(k, 16)
        except ValueError:
            pass
    return joaat(k)


def unpack(p):
    check(p)
    n = struct.unpack_from("<I", p, 4)[0]
    hs = struct.unpack_from(f"<{n}I", p, 16)
    offs = struct.unpack_from(f"<{n}I", p, 16 + 4 * n)
    text = p[16 + 8 * n:]
    return {h: text[o:text.index(b"\0", o)] for h, o in zip(hs, offs)}


def texts_from_data(tar_path, base):
    """DANOdre's cestina-data.tar.gz (the PC translation, *.zldbmt.json {label: text}) over the texts of base."""
    import json
    import tarfile
    out, n = dict(base), 0
    with tarfile.open(tar_path) as t:
        for m in sorted(t.getmembers(), key=lambda m: m.name):
            if not m.isfile() or not m.name.endswith(".zldbmt.json") or "/lang/american" not in m.name:
                continue
            for k, v in json.load(t.extractfile(m)).items():
                if isinstance(v, str) and "\0" not in v:
                    out[label(k)] = v.encode("utf-8"); n += 1
    if n < len(base) * 0.9:
        sys.exit(f"{tar_path}: only {n} texts, the pack has {len(base)}: not the data we know")
    return out


def pack(texts):
    hs = sorted(texts)
    where, blob = {}, bytearray()
    for s in sorted(set(texts.values())):
        if b"\0" in s:
            raise ValueError("a text holds a 0 byte")
        where[s] = len(blob)
        blob += s + b"\0"
    body = struct.pack(f"<{len(hs)}I", *hs) + struct.pack(f"<{len(hs)}I", *(where[texts[h]] for h in hs)) + bytes(blob)
    return b"CZT1" + struct.pack("<3I", len(hs), len(blob), zlib.crc32(body)) + body


def check(p):
    magic, n, nb, crc = struct.unpack_from("<4sIII", p, 0)
    assert magic == b"CZT1" and len(p) == 16 + 8 * n + nb and zlib.crc32(p[16:]) == crc
    hs = struct.unpack_from(f"<{n}I", p, 16)
    assert all(a < b for a, b in zip(hs, hs[1:])), "hashes not sorted or not unique"
    return n, nb


def main(a):
    if len(a) == 3 and a[0] == "--from-elf":
        p = pack(texts_from_elf(a[1]))
        n, nb = check(p)
        with gzip.GzipFile(a[2], "wb", 9, mtime=0) as f:
            f.write(p)
        print(f"{a[2]}: {n} texts, {nb} bytes of text")
    elif len(a) == 4 and a[0] == "--from-data":
        base = unpack(gzip.open(a[2]).read())
        texts = texts_from_data(a[1], base)
        p = pack(texts)
        n, nb = check(p)
        changed = sum(1 for h, s in texts.items() if base.get(h) != s)
        with gzip.GzipFile(a[3], "wb", 9, mtime=0) as f:
            f.write(p)
        print(f"{a[3]}: {n} texts ({n - len(base)} new labels, {changed} new or changed texts), {nb} bytes of text")
    elif len(a) == 3 and a[0] == "--unpack":
        p = gzip.open(a[1]).read()
        n, nb = check(p)
        open(a[2], "wb").write(p)
        print(f"{a[2]}: {n} Czech texts, {nb} bytes of text")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
