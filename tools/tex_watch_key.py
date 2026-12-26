#!/usr/bin/env python3
"""Print the CZ_VK_TEX_WATCH entry for a texture, from the player's own archives.

WHY THIS EXISTS
---------------
The title streams textures through a heap, so "the crowbar's texture" has no fixed address
and a log of addresses cannot say which texture a draw got. Its CONTENT is fixed: the bytes
of a `.bct` go into guest memory unchanged. So the runtime's CZ_VK_TEX_WATCH follows a
texture by a hash of its whole base level and one of the first 4096 bytes of its mip chain
(the base whole, because many textures open with the same blank block), and this tool
computes the two from an extracted `.tex` or `.bct`.

A `.tex` is a `.big` archive of `.bct` files. An item's own archive is usually compressed
inside `data/streamedassets.big`: take it out with `big_list.py --extract`, unpack it with
`big_decompress`, and run `big_list.py --extract` again on the result to get the `.tex`.

The .bct header is 48 bytes: u16 width at 4 and height at 6 (big-endian), then the base
level, then the chain at the base level's tiled size. Only DXT1 is handled (byte 9 of the
header is not decoded): the base size is computed for DXT1 and a chain that is not where
that puts it gives a hash that never matches, which the watch reports as NOT ITS OWN.

USAGE
    tex_watch_key.py crowbar.tex [name ...]     entries for all, or the named, textures
"""
import struct
import sys


def fnv(data):
    h = 1469598103934665603
    for (word,) in struct.iter_unpack(">I", data):
        h = ((h ^ word) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def entry(name, bct):
    w, h = struct.unpack_from(">HH", bct, 4)
    pixels = bct[48:]
    units = lambda n: ((n + 3) // 4 + 31) & ~31
    base = units(w) * units(h) * 8
    if len(pixels) < base + 4096:
        return f"# {name}: {w}x{h}, no chain of 4 KB or more (not DXT1, or no mips)"
    return f"{w}x{h}:{fnv(pixels[:base]):x}:{fnv(pixels[base:base + 4096]):x}={name}"


def main():
    data = open(sys.argv[1], "rb").read()
    want = set(sys.argv[2:])
    if data[:4] != b"\x06\x05\x04\x03":
        print(entry(sys.argv[1], data))
        return
    count = struct.unpack_from("<I", data, 12)[0]
    for i in range(count):
        name_at, _, size, _, at = struct.unpack_from("<5I", data, 24 + 28 * i)
        name = data[name_at:data.index(b"\0", name_at)].decode()
        if size > 48 and (not want or name in want):
            print(entry(name, data[at:at + size]))


if __name__ == "__main__":
    main()
