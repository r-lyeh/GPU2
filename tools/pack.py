#!/usr/bin/env python3
"""pack.py: packs assets/flora.bin, as library/scene/flora.c2 writes it, to less than half its size, or assets/erosion.bin, as tools/erode.c writes it, to less than half (src/flora.c, fl_file, reads both).   python3 tools/pack.py assets/flora.bin"""
import struct, sys, zlib
p = sys.argv[1]; d = open(p, "rb").read()
if d[:4] == b"FLRZ": d = zlib.decompress(d[8:])                  # (one of before, packed the plain way)
if d[:4] in (b"FLR2", b"SND1"): open(p, "wb").write(b"FLRZ" + struct.pack("<I", len(d)) + zlib.compress(d, 9))
if d[:4] == b"ERO1":                                             # what each cell is beside what its neighbours say (src/flora.c, fl__ero, puts it back): a third smaller than the heights themselves
    import numpy as np
    n = struct.unpack("<I", d[4:8])[0]; F = n * n
    def rest(a): q = a.astype(np.int64); r = q.copy(); r[:, 1:] -= q[:, :-1]; r[1:] -= q[:-1]; r[1:, 1:] += q[:-1, :-1]; return r
    h = rest(np.frombuffer(d, np.int16, F, 8).reshape(n, n)).astype(np.int16).astype(np.int64); z = ((h << 1) ^ (h >> 63)) & 0xffff
    w = rest(np.frombuffer(d, np.uint8, F, 8 + F * 2).reshape(n, n)) & 255
    b = d[:8] + (z >> 8).astype(np.uint8).tobytes() + (z & 255).astype(np.uint8).tobytes() + w.astype(np.uint8).tobytes() + d[8 + F * 3:]
    open(p, "wb").write(b"EROZ" + struct.pack("<I", len(b)) + zlib.compress(b, 9))
