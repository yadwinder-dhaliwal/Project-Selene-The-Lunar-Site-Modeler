"""Generate a synthetic Shackleton-like crater so Selene runs before real data is downloaded.

Usage:
    python tools/make_synthetic.py                 # writes data/synthetic_shackleton.{hdr,raw,png}
    python tools/make_synthetic.py --size-km 24 --spacing-m 40 --out data/my_test

Needs only numpy. Heights are in metres. Row 0 is the southern edge (smallest y), matching
the format read by src/terrain/HeightGrid.cpp.

The .png is a synthetic albedo map (brighter fresh-crater ejecta, darker patches, noise), standing in
for an LROC image so the texture path through (u, v) can be tested. Like the heights, it is not real data.
Like an orbital image it is stored north-up (first row = northern edge).
"""
import argparse
import os
import struct
import zlib

import numpy as np


def crater(X, Y, cx, cy, radius, depth, rim):
    r = np.hypot(X - cx, Y - cy) / radius
    bowl = -depth * (1.0 - np.clip(r, 0, 1) ** 2)
    bowl = np.where(r < 0.25, -depth * (1.0 - 0.25 ** 2), bowl)          # small flat floor
    rim_h = rim * np.exp(-((r - 1.0) / 0.18) ** 2)
    ejecta = rim * np.exp(-np.maximum(r - 1.0, 0.0) / 0.35) * (r >= 1.0)
    return np.where(r < 1.0, bowl + rim_h, np.maximum(rim_h, ejecta))


def smooth_noise(n, octaves, rng):
    out = np.zeros((n, n))
    amp = 1.0
    for o in range(octaves):
        cells = 2 ** (o + 2)
        coarse = rng.standard_normal((cells + 1, cells + 1))
        # bilinear upsampling, numpy only
        t = np.linspace(0, cells, n)
        i0 = np.clip(np.floor(t).astype(int), 0, cells - 1)
        f = t - i0
        a = coarse[np.ix_(i0, i0)]
        b = coarse[np.ix_(i0, i0 + 1)]
        c = coarse[np.ix_(i0 + 1, i0)]
        d = coarse[np.ix_(i0 + 1, i0 + 1)]
        fy, fx = np.meshgrid(f, f, indexing="ij")
        layer = (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy
        out += amp * layer
        amp *= 0.5
    return out / np.abs(out).max()


def write_png(path, rgb):
    """Minimal 8-bit RGB PNG writer (numpy + zlib, no extra packages)."""
    h, w, _ = rgb.shape
    raw = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def synthetic_albedo(X, Y, craters, rng, n):
    """Regolith albedo: noise, darker patches, bright halos around the youngest craters."""
    a = 0.50 + 0.06 * smooth_noise(n, 6, rng) - 0.08 * np.clip(smooth_noise(n, 3, rng), 0, None)
    for k, (cx, cy, r) in enumerate(craters):
        if k % 4:                      # only some craters are "fresh"
            continue
        d = np.hypot(X - cx, Y - cy) / r
        a += 0.14 * np.exp(-np.maximum(d - 1.0, 0.0) / 0.6) * (d >= 0.85) + 0.07 * (d < 0.85)
    a = np.clip(a, 0, 1)
    rgb = np.stack([a * 1.00, a * 0.98, a * 0.94], axis=-1)   # very slightly warm grey
    return (np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--size-km", type=float, default=24.0)
    ap.add_argument("--spacing-m", type=float, default=40.0)
    ap.add_argument("--seed", type=int, default=589)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "data", "synthetic_shackleton"))
    args = ap.parse_args()

    n = int(round(args.size_km * 1000 / args.spacing_m)) + 1
    half = args.size_km * 1000 / 2
    x = np.linspace(-half, half, n)
    X, Y = np.meshgrid(x, x)                    # row index increases with y (south -> north)
    rng = np.random.default_rng(args.seed)

    # Main crater: about 21 km across and 4 km deep, offset so its outer rim is in view.
    Z = crater(X, Y, -1500, 300, 10500, 4100, 550)
    craters = []
    for _ in range(60):
        r = min(rng.pareto(1.6) * 350 + 250, 3200)
        cx, cy = rng.uniform(-half, half, 2)
        Z += crater(X, Y, cx, cy, r, 0.22 * r, 0.05 * r)
        craters.append((cx, cy, r))
    Z += 350 * smooth_noise(n, 6, rng) + 60 * smooth_noise(n, 7, rng)

    out = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    Z.astype("<f4").tofile(out + ".raw")
    with open(out + ".hdr", "w") as f:
        f.write(f"width {n}\nheight {n}\nspacing_m {args.spacing_m}\n")
        f.write("source synthetic (tools/make_synthetic.py), not real data\n")
    print(f"wrote {out}.raw/.hdr  ({n} x {n}, {args.spacing_m} m spacing, "
          f"heights {Z.min():.0f} .. {Z.max():.0f} m)")

    # Albedo after the heights, so the heights stay identical to earlier versions of this script.
    rgb = synthetic_albedo(X, Y, craters, rng, n)
    write_png(out + ".png", np.flipud(rgb))   # north-up, like an orbital image
    print(f"wrote {out}.png  (synthetic albedo, {n} x {n})")


if __name__ == "__main__":
    main()
