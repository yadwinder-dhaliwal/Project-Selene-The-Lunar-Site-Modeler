"""Crop a LOLA south-polar elevation model around a point and save it for Selene.

Recommended input (NASA PGDA, Barker et al. 2023, south polar stereographic GeoTIFF):
    LDEM_80S_40MPP_ADJ.TIF  (40 m/pixel, about 685 MB)
    LDEM_80S_80MPP_ADJ.TIF  (80 m/pixel, about 181 MB, quickest to try)
    from https://pgda.gsfc.nasa.gov/products/90

Usage (defaults are centred on Shackleton crater, 89.67 S, 129.78 E):
    python tools/prepare_lola.py --dem C:/data/LDEM_80S_40MPP_ADJ.TIF
    python tools/prepare_lola.py --dem LDEM_80S_40MPP_ADJ.TIF --size-km 24 --spacing-m 40 --out data/shackleton

Because the PGDA files are cloud-optimised GeoTIFFs, GDAL can also read just the crop over the
network without downloading the whole file:
    python tools/prepare_lola.py --dem /vsicurl/https://pgda.gsfc.nasa.gov/data/LOLA_20mpp/LDEM_80S_40MPP_ADJ.TIF

Output: data/shackleton.raw (float32 heights in metres, row 0 = south) + data/shackleton.hdr,
plus data/shackleton_preview.png if matplotlib is installed.

Install GDAL on Windows most easily with conda:   conda install -c conda-forge gdal numpy matplotlib
"""
import argparse
import math
import os

import numpy as np

try:
    from osgeo import gdal, osr
except ImportError as e:
    raise SystemExit("GDAL's Python bindings are needed: conda install -c conda-forge gdal") from e

gdal.UseExceptions()
MOON_RADIUS_M = 1737400.0


def latlon_to_dataset_xy(ds, lat, lon):
    """Convert planetocentric lat/lon (degrees) to the dataset's projected x, y (metres)."""
    srs = osr.SpatialReference()
    srs.ImportFromWkt(ds.GetProjection())
    try:
        geo = srs.CloneGeogCS()
        geo.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
        srs.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
        x, y, _ = osr.CoordinateTransformation(geo, srs).TransformPoint(lon, lat)
        return x, y
    except Exception:
        # Fallback: south polar stereographic on a sphere, true scale at the pole.
        k = 2 * MOON_RADIUS_M * math.tan(math.radians(90 + lat) / 2)
        return k * math.sin(math.radians(lon)), k * math.cos(math.radians(lon))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dem", required=True, help="path or /vsicurl/ URL of the LOLA GeoTIFF")
    ap.add_argument("--lat", type=float, default=-89.67, help="centre latitude (default: Shackleton)")
    ap.add_argument("--lon", type=float, default=129.78, help="centre east longitude (default: Shackleton)")
    ap.add_argument("--size-km", type=float, default=24.0, help="width of the square crop")
    ap.add_argument("--spacing-m", type=float, default=40.0, help="output sample spacing")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "data", "shackleton"))
    args = ap.parse_args()

    ds = gdal.Open(args.dem)
    cx, cy = latlon_to_dataset_xy(ds, args.lat, args.lon)
    half = args.size_km * 1000 / 2
    print(f"centre in map coordinates: x = {cx:.0f} m, y = {cy:.0f} m")

    # Crop and resample in one step. Bounds are pixel *edges*, so pad by half a pixel.
    s = args.spacing_m
    crop = gdal.Warp("", ds, format="MEM", outputBounds=(cx - half - s / 2, cy - half - s / 2,
                                                         cx + half + s / 2, cy + half + s / 2),
                     xRes=s, yRes=s, resampleAlg="bilinear")
    band = crop.GetRasterBand(1)
    z = band.ReadAsArray().astype(np.float64)
    nodata = band.GetNoDataValue()
    scale = band.GetScale() or 1.0
    offset = band.GetOffset() or 0.0
    bad = ~np.isfinite(z)
    if nodata is not None:
        bad |= (z == nodata)
    z = z * scale + offset
    if bad.any():
        print(f"filling {bad.sum()} empty samples with the mean height")
        z[bad] = z[~bad].mean()

    # Unit check: LOLA heights are metres relative to a 1737.4 km sphere (roughly -6000 .. +6000 m).
    if np.abs(z).max() < 20:
        print("heights look like kilometres; converting to metres")
        z *= 1000.0

    z = np.flipud(z)          # GDAL row 0 is north; Selene wants row 0 = south
    h, w = z.shape
    out = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    z.astype("<f4").tofile(out + ".raw")
    with open(out + ".hdr", "w") as f:
        f.write(f"width {w}\nheight {h}\nspacing_m {s}\n")
        f.write(f"source {os.path.basename(args.dem)}\n")
        f.write(f"center_lat {args.lat}\ncenter_lon {args.lon}\n")
        f.write(f"center_x_m {cx:.1f}\ncenter_y_m {cy:.1f}\n")
    print(f"wrote {out}.raw/.hdr  ({w} x {h}, {s} m spacing, heights {z.min():.0f} .. {z.max():.0f} m)")

    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        from matplotlib.colors import LightSource
        shade = LightSource(azdeg=200, altdeg=20).hillshade(z, vert_exag=1, dx=s, dy=s)
        plt.imsave(out + "_preview.png", shade, cmap="gray", origin="lower")
        print(f"preview: {out}_preview.png")
    except ImportError:
        pass


if __name__ == "__main__":
    main()
