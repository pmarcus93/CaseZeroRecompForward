#!/usr/bin/env python3
"""Replay the scene matrix in float32: can a pole behind the "Las Vegas 46" sign win?

WHY THIS EXISTS
---------------
Open item 0zj (docs/las-vegas-sign-holes.md): from about 70 m, while the camera moves,
something just behind the sign's panel wins the depth test for single frames. No buffer
was stale and no state differed between good and bad frames, which left arithmetic. This
replays that arithmetic without the game, so the claim can be re-checked anywhere.

A world draw's matrix is the view-projection composite, and its z row is 1.0001 times its
w row plus about -0.1. The shader evaluates both rows in float32 on terms near 190 units,
so z and w round separately and the small part that carries distance keeps the difference.
The renderer now hands the shader q and c of z = q*w + c (`SceneDepthFromW` in
runtime/gpu/vk_renderer.cpp) and the epilogue rebuilds z from w (`XeDepthFromW` in
XenosRecomp's shader_common.h). Both are transcribed below; keep them in step.

WHAT IT DOES
------------
  * the pole test: random points on a panel at 65-75 m and a pole a few mm behind it, both
    through the captured matrices, quantised to D24, compared with LEQUAL. Each pair is one
    independent sample of vertex rounding, not a rendered frame;
  * the depth error at 65-75 m, rms and worst, with and without the rebuild: the float32
    z/w against the same formula in float64, as metres of view distance;
  * the tolerance: the largest |z - (q*w + c)| for a camera and vertices anywhere within 700
    units, up to the far plane. Past it the picture is clipped; that figure is printed too;
  * E1 a world matrix is rebuilt, E2 the UI, shadow and cube-face matrices are not, E3 a
    shader that exports its own z keeps it.

WHAT IT CANNOT SAY: that the pole really stands 15 mm behind the panel, or what the game
shows. Those need the game (acceptance A1 and A2).

Usage: python tools/depth_from_w_sim.py     (needs numpy)
Exit 1 if any check fails, including the control: the pole must win WITHOUT the rebuild,
or the test has not been shown able to fail.
"""
import sys

try:
    import numpy as np
except ImportError:
    sys.exit("needs numpy, e.g.  uv run --no-project --with numpy python "
             "tools/depth_from_w_sim.py")

F = np.float32
TOLERANCE = F(0.00025)       # XE_DEPTH_FROM_W_TOLERANCE
SAMPLES = 300_000
WORLD_EXTENT = 700           # units; the town spans x -610..124, z -681..106
FAR = 1000                   # where the line crosses z = w

# c0..c3 of the scene camera in two frames whose captures show the pole through the panel
# (2026-12-27), as the capture printed them: six decimals.
WORLD = {
    31869: [
        [-0.068066, -0.000000, -1.068827, -61.766277],
        [-0.377725, 1.865987, 0.024054, -82.121384],
        [-0.978159, -0.198808, 0.062292, -184.835144],
        [-0.978061, -0.198788, 0.062285, -184.716660],
    ],
    31873: [
        [-0.065842, -0.000000, -1.068966, -61.410549],
        [-0.377775, 1.865987, 0.023269, -81.869759],
        [-0.978286, -0.198808, 0.060257, -183.695831],
        [-0.978189, -0.198788, 0.060251, -183.577469],
    ],
}
# The UI's raw projection, from the same frame.
UI = [[1.357995, 0, 0, 0], [0, -2.414213, 0, 0], [0, 0, 1.000100, -0.100010], [0, 0, 1, 0]]
# Synthetic, one per class the renderer must not touch: a shadow cascade is orthographic
# (last row 0,0,0,1) and a cube face is a square perspective.
SHADOW = [[0.02, 0, 0, 1], [0, 0.02, 0, 2], [0, 0, 0.005, 0.5], [0, 0, 0, 1]]
CUBE = [[1, 0, 0, 5], [0, 1, 0, 6], [0, 0, 1.0001, 7], [0, 0, 1, 7.1]]


def xform_form(m):
    """`SceneXformForm`: 0 not a scene matrix, 1 raw 16:9 projection, 2 composite."""
    m = np.array(m, dtype=F)
    r = m[:, :3]
    off = [m[0, 1], m[0, 2], m[0, 3], m[1, 0], m[1, 2], m[1, 3], m[2, 0], m[2, 1]]
    if tuple(m[3]) == (0, 0, 1, 0) and not any(off) and m[0, 0] and m[1, 1]:
        if abs(abs(m[0, 0] / m[1, 1]) - 0.5625) <= 0.002:
            return 1
    if abs(r[3] @ r[3] - 1) > 0.01:
        return 0
    n0, n1 = np.sqrt(r[0] @ r[0]), np.sqrt(r[1] @ r[1])
    if not (n0 > 0 and n1 > 0) or abs(n0 / n1 - 0.5625) > 0.002:
        return 0
    if abs(r[0] @ r[3]) > 0.01 * n0 or abs(r[1] @ r[3]) > 0.01 * n1:
        return 0
    f = r[2] @ r[3]
    if not 0.9 <= f <= 1.1 or np.any(np.abs(r[2] - f * r[3]) > 0.01):
        return 0
    return 2


def depth_line(m):
    """`SceneDepthFromW`: q and c, or zeros for a draw whose z must be left alone."""
    if xform_form(m) != 2:
        return F(0), F(0)
    d = np.array(m, dtype=F).astype(np.float64)
    q = F(d[2, :3] @ d[3, :3] / (d[3, :3] @ d[3, :3]))
    return q, F(d[2, 3] - float(q) * d[3, 3])


def rebuild(z, w, q, c):
    """`XeDepthFromW`, with the multiply and the add rounded separately (`precise`)."""
    if q == 0:
        return z
    line = (w * q).astype(F) + c
    return np.where((z != w) & (np.abs(z - line) <= TOLERANCE), line, z)


def fma(a, b, c):
    """One rounding. float64 holds the product of two float32 values exactly."""
    return (a.astype(np.float64) * np.float64(b) + c.astype(np.float64)).astype(F)


def dot_row(row, p):
    """A matrix row times (p, 1), as a GPU's fused multiply-add chain does it."""
    t = (p[:, 0] * row[0]).astype(F)
    t = fma(p[:, 1], row[1], t)
    t = fma(p[:, 2], row[2], t)
    return (t + row[3]).astype(F)


def panel_points(m, w, side, up):
    """World points at view distance w, `side` and `up` metres off the view axis."""
    r3 = np.array(m, dtype=F)[3].astype(np.float64)
    fw = r3[:3]
    right = np.cross(fw, [0, 1, 0])
    p = fw * ((w - r3[3]) / (fw @ fw))[:, None] + right * side[:, None]
    return (p + np.array([0, 1, 0]) * up[:, None]).astype(F)


def d24(z, w):
    return np.round((z / w).astype(np.float64) * 16777215)


def depth_error_mm(m, new, rng):
    """(rms, worst) error of the float32 z/w at 65-75 m, in mm of view distance."""
    rows = np.array(m, dtype=F)
    exact = rows.astype(np.float64)
    q, c = depth_line(m)
    n = SAMPLES
    p = panel_points(m, rng.uniform(65, 75, n), rng.uniform(-10, 10, n),
                     rng.uniform(-5, 5, n))
    w, z = dot_row(rows[3], p), dot_row(rows[2], p)
    true_w = p.astype(np.float64) @ exact[3, :3] + exact[3, 3]
    if new:
        z = rebuild(z, w, q, c)
        true_z = float(q) * true_w + float(c)
    else:
        true_z = p.astype(np.float64) @ exact[2, :3] + exact[2, 3]
    # depth = q + c/w, so one unit of w is -c/w^2 of depth.
    mm = ((z / w).astype(np.float64) - true_z / true_w) * true_w ** 2 / -float(c) * 1000
    return np.sqrt((mm ** 2).mean()), np.abs(mm).max()


def largest_correction(rng, cameras=400, vertices=40_000):
    """Largest |z - line| up to the far plane, and past it, over random cameras."""
    near = past = 0.0
    e = WORLD_EXTENT
    for i in range(cameras):
        fw = rng.normal(size=3) * (1, .4, 1)
        fw /= np.linalg.norm(fw)
        eye = np.array([rng.uniform(-e, e), rng.uniform(-20, 60), rng.uniform(-e, e)])
        if i % 2:                       # half of them in a corner, the longest terms
            eye[[0, 2]] = np.sign(eye[[0, 2]]) * e
        r3 = np.append(fw, -fw @ eye)
        r2 = r3 * 1.0001 - (0, 0, 0, 0.10001)
        r3, r2 = r3.astype(F), r2.astype(F)
        a, b = r2.astype(np.float64), r3.astype(np.float64)
        q = F(a[:3] @ b[:3] / (b[:3] @ b[:3]))
        c = F(a[3] - float(q) * b[3])
        p = np.stack([rng.uniform(-e, e, vertices), rng.uniform(-20, 60, vertices),
                      rng.uniform(-e, e, vertices)], 1).astype(F)
        w = dot_row(r3, p)
        off = np.abs(dot_row(r2, p) - ((w * q).astype(F) + c))
        near = max(near, off[(w > 0) & (w <= FAR)].max(initial=0))
        past = max(past, off[w > FAR].max(initial=0))
    return near, past


def main():
    rng = np.random.default_rng(1)
    failures = []

    def check(name, ok, detail):
        print(f"  {'pass' if ok else 'FAIL'}  {name}: {detail}")
        if not ok:
            failures.append(name)

    n = SAMPLES
    for frame, m in WORLD.items():
        rows = np.array(m, dtype=F)
        q, c = depth_line(m)
        print(f"frame {frame}: q={q:.7f} c={c:.7f}")
        side, up = rng.uniform(-10, 10, n), rng.uniform(-5, 5, n)
        for gap_mm in (5, 10, 15, 20, 30, 50):
            w0 = rng.uniform(65, 75, n)
            panel = panel_points(m, w0, side, up)
            pole = panel_points(m, w0 + gap_mm / 1000, side + rng.uniform(-.5, .5, n), up)
            wins = []
            for new in (False, True):
                depth = []
                for p in (pole, panel):
                    w, z = dot_row(rows[3], p), dot_row(rows[2], p)
                    depth.append(d24(rebuild(z, w, q, c) if new else z, w))
                wins.append((depth[0] <= depth[1]).mean() * 100)
            print(f"  pole {gap_mm:2d} mm behind wins {wins[0]:6.2f}% without the rebuild, "
                  f"{wins[1]:.2f}% with it")
            if gap_mm == 15:
                check("control", wins[0] > 5, "the defect is there without it at 15 mm")
                check("fix", wins[1] == 0, "the pole never wins at 15 mm")

        for new in (False, True):
            rms, worst = depth_error_mm(m, new, np.random.default_rng(2))
            print(f"  depth error at 65-75 m {'with' if new else 'without'} the rebuild: "
                  f"{rms:.1f} mm rms, {worst:.1f} mm worst")

        # E1: every sampled vertex of a world draw takes the line.
        w, z = dot_row(rows[3], panel), dot_row(rows[2], panel)
        line = (w * q).astype(F) + c
        out = rebuild(z, w, q, c)
        check("E1", xform_form(m) == 2 and np.array_equal(out, line),
              f"world z rebuilt; largest correction {np.abs(z - line).max():.1e} "
              f"against a tolerance of {TOLERANCE:.1e}")
        # E3: a shader's own z, off the line, survives bit for bit.
        for name, own in (("z = 0", np.zeros(n, F)), ("z = w", w.copy()),
                          ("biased by 0.001", z - F(0.001))):
            check("E3", np.array_equal(rebuild(own, w, q, c), own), f"{name} untouched")
        # The sky's shader exports z = w, and the line crosses that near w = 1,000. This is
        # the case that needs its own test in the shader: the tolerance alone lets it in.
        far = np.linspace(900, 1100, 10001).astype(F)
        inside = (np.abs(far - ((far * q).astype(F) + c)) <= TOLERANCE).sum()
        check("E3", inside > 0 and np.array_equal(rebuild(far, far, q, c), far),
              f"a sky at z = w untouched at the far plane ({inside} of {len(far)} samples "
              "are inside the tolerance)")

    near, past = largest_correction(np.random.default_rng(3))
    print(f"coordinates up to {WORLD_EXTENT} units")
    check("tolerance", near <= TOLERANCE,
          f"largest |z - line| up to the far plane {near:.6f}, tolerance {TOLERANCE:.6f}")
    print(f"        past the far plane, where the picture is clipped: {past:.6f}"
          + (" (over the tolerance: such a vertex keeps its old z)"
             if past > TOLERANCE else ""))

    w = rng.uniform(1, 100, 1000).astype(F)
    z = rng.uniform(0, 100, 1000).astype(F)
    for name, m, form in (("UI", UI, 1), ("shadow", SHADOW, 0), ("cube face", CUBE, 0)):
        q, c = depth_line(m)
        check("E2", xform_form(m) == form and q == 0 and c == 0
              and np.array_equal(rebuild(z, w, q, c), z), f"{name} left alone (form {form})")

    print("FAILED: " + ", ".join(sorted(set(failures))) if failures else "all checks pass")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
