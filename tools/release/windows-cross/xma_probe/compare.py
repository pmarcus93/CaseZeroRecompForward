#!/usr/bin/env python3
"""Compare two files of 32-bit float samples: the cross-built decoder's and the reference's.

WHY A TOLERANCE. The two builds run the same source through different compilers, so the last
bits of a float may differ. The game turns each sample into a 16-bit one, so a difference
under one 16-bit step (1/32768) cannot be heard, and anything larger is a wrong decoder.
The reference must also not be near-silent, or two empty results would agree.

Usage: compare.py <windows.f32> <reference.f32>     exit 1 = they differ
"""
import array
import sys

STEP = 1 / 32768


def load(path):
    a = array.array("f")
    with open(path, "rb") as f:
        a.frombytes(f.read())
    return a


ours, ref = load(sys.argv[1]), load(sys.argv[2])
if len(ours) != len(ref) or not ref:
    sys.exit(f"FAIL: {len(ours)} samples, the reference has {len(ref)}")
peak = max(abs(x) for x in ref)
if peak < 0.01:
    sys.exit(f"FAIL: the reference peaks at {peak:.6f}: near silence proves nothing")
worst = 0.0
for a, b in zip(ours, ref):
    d = abs(a - b)
    if not d <= worst:  # also true for a NaN, which must not pass
        worst = d
        if not d < STEP:
            sys.exit(f"FAIL: a sample is {a!r}, the reference's is {b!r}")
print(f"OK: {len(ref)} samples, peak {peak:.4f}, largest difference {worst:.2e} (limit {STEP:.2e})")
