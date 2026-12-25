#!/usr/bin/env python3
"""Add one cyan-blue eye to the bottom-right corner of the original Cursor.exe icon.

The nine source frames in resources/cursor-original.ico were extracted unmodified
from D:\\cursor\\Cursor.exe (Cursor 3.36.4). This script preserves every original
pixel outside the small eye badge in the dark lower-right corner. No letters,
wordmark, recolouring, redrawing or other logo edits are made.

Outputs (overwrites):
    resources/watcher.ico
    resources/watcher-256.png
    docs/watcher_icon_256.png
    docs/watcher_icon_preview.png

Requires: Pillow + numpy. Run from anywhere:
    python tools/make_watcher_icon.py
(On this machine use the bundled Python that has numpy/Pillow 12.)
"""
from pathlib import Path
import io
import os
import struct

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
RES = ROOT / "resources"
DOCS = ROOT / "docs"
BASE_ICO = RES / "cursor-original.ico"
OUT_ICO = RES / "watcher.ico"

# Eye geometry in 256px-normalised icon units. It is a small badge in the dark
# bottom-right corner (below the white facets, inside the rounded-square alpha).
CENTER_X, CENTER_Y = 213.0, 208.0
HALF_W, HALF_H = 32.0, 18.0
IRIS_R = 14.5
WORK = 1024                 # 4x supersampling of the 256 reference frame
SCALE = WORK / 256.0

CYAN_TOP = np.array([143, 242, 255], dtype=np.float32)
CYAN_BOTTOM = np.array([3, 119, 189], dtype=np.float32)


def lens_polygon(cx, cy, a, h, n=300):
    """Almond-shaped white-of-eye polygon (pointed at both ends)."""
    u = np.linspace(-1.0, 1.0, n)
    f = np.maximum(0.0, 1.0 - np.abs(u) ** 1.9) ** 0.86
    top = [(float(cx + u[i] * a), float(cy - h * f[i])) for i in range(n)]
    bottom = [(float(cx + u[i] * a), float(cy + h * f[i])) for i in range(n - 1, -1, -1)]
    return top + bottom


def mask_from_polygon(poly):
    m = Image.new("L", (WORK, WORK), 0)
    ImageDraw.Draw(m).polygon(poly, fill=255)
    return m


def gradient_face(mask, top_rgb, bottom_rgb, y0, y1):
    yy, xx = np.mgrid[0:WORK, 0:WORK].astype(np.float32)
    t = np.clip((yy - y0) / max(1.0, (y1 - y0)), 0.0, 1.0)
    rgb = top_rgb[None, None, :] * (1.0 - t[..., None]) + bottom_rgb[None, None, :] * t[..., None]
    arr = np.dstack([np.clip(rgb, 0, 255).astype(np.uint8), np.asarray(mask, dtype=np.uint8)])
    return Image.fromarray(arr, "RGBA")


def make_eye_overlay():
    """Transparent 1024 canvas containing only the new eye."""
    s = SCALE
    cx, cy = CENTER_X * s, CENTER_Y * s
    hw, hh = HALF_W * s, HALF_H * s
    iris_r = IRIS_R * s
    yy, xx = np.mgrid[0:WORK, 0:WORK].astype(np.float32)

    poly = lens_polygon(cx, cy, hw, hh)
    lens_mask = mask_from_polygon(poly)
    overlay = Image.new("RGBA", (WORK, WORK), (0, 0, 0, 0))

    # Soft dark eyelid shadow: keeps the eye distinct where its pointed ends meet
    # the white original facets at tiny sizes, without repainting those facets.
    shadow_mask = ImageChops.offset(lens_mask.filter(ImageFilter.GaussianBlur(5.0)), 0, 4)
    shadow_mask = ImageChops.multiply(shadow_mask, Image.new("L", (WORK, WORK), 120))
    shadow = Image.new("RGBA", (WORK, WORK), (1, 6, 15, 0))
    shadow.putalpha(shadow_mask)
    overlay = Image.alpha_composite(overlay, shadow)

    # Pearl-white sclera, faint icy vertical gradient.
    lens = gradient_face(lens_mask,
                         np.array([253, 254, 255], dtype=np.float32),
                         np.array([188, 215, 238], dtype=np.float32),
                         cy - hh, cy + hh)
    overlay = Image.alpha_composite(overlay, lens)

    # Dark limbal ring.
    rim = Image.new("RGBA", (WORK, WORK), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    rr = iris_r + 4.5
    rd.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), fill=(3, 13, 26, 255))
    overlay = Image.alpha_composite(overlay, rim)

    # Cyan radial iris: bright aqua at the top-left, deep cyan around the lower rim.
    iris_mask = Image.new("L", (WORK, WORK), 0)
    ImageDraw.Draw(iris_mask).ellipse((cx - iris_r, cy - iris_r, cx + iris_r, cy + iris_r), fill=255)
    dist = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    tv = np.clip((yy - (cy - iris_r)) / (2.0 * iris_r), 0.0, 1.0)
    col = CYAN_TOP[None, None, :] * (1.0 - tv[..., None]) + CYAN_BOTTOM[None, None, :] * tv[..., None]
    hl = np.exp(-(((xx - (cx - iris_r * 0.30)) / (iris_r * 0.56)) ** 2 +
                  ((yy - (cy - iris_r * 0.35)) / (iris_r * 0.55)) ** 2))
    col += hl[..., None] * np.array([20.0, 46.0, 48.0], dtype=np.float32)
    rim_dark = 1.0 - 0.20 * np.clip((dist / iris_r - 0.80) / 0.20, 0.0, 1.0)
    col *= rim_dark[..., None]
    iris = Image.fromarray(np.dstack([np.clip(col, 0, 255).astype(np.uint8),
                                      np.asarray(iris_mask, dtype=np.uint8)]), "RGBA")
    overlay = Image.alpha_composite(overlay, iris)

    # Pupil + catchlights ("watching" eye, still readable as a cyan iris at 16px).
    ov = Image.new("RGBA", (WORK, WORK), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    pr = iris_r * 0.45
    od.ellipse((cx - pr, cy - pr, cx + pr, cy + pr), fill=(3, 13, 27, 255))
    hr = iris_r * 0.20
    hx, hy = cx - iris_r * 0.30, cy - iris_r * 0.34
    od.ellipse((hx - hr, hy - hr, hx + hr, hy + hr), fill=(255, 255, 255, 242))
    hr2 = iris_r * 0.085
    hx2, hy2 = cx + iris_r * 0.28, cy + iris_r * 0.25
    od.ellipse((hx2 - hr2, hy2 - hr2, hx2 + hr2, hy2 + hr2), fill=(196, 249, 255, 220))
    overlay = Image.alpha_composite(overlay, ov)
    return overlay


def pack_ico(path, frames):
    """Write PNG-compressed ICO entries; frames: list of (size, RGBA Image)."""
    payloads = []
    for _, im in frames:
        b = io.BytesIO()
        im.save(b, format="PNG", optimize=True)
        payloads.append(b.getvalue())
    header = struct.pack("<HHH", 0, 1, len(frames))
    offset = 6 + 16 * len(frames)
    entries = []
    for (n, _), data in zip(frames, payloads):
        w = 0 if n >= 256 else n
        entries.append(struct.pack("<BBBBHHII", w, w, 0, 0, 1, 32, len(data), offset))
        offset += len(data)
    Path(path).write_bytes(header + b"".join(entries) + b"".join(payloads))


def preview(original_frames, modified_frames):
    from PIL import ImageOps

    W, H = 940, 570
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    t = np.clip((xx / W) * 0.30 + (yy / H) * 0.70, 0, 1)
    arr = (np.array([20, 29, 48], np.float32)[None, None, :] * (1 - t[..., None]) +
           np.array([4, 7, 14], np.float32)[None, None, :] * t[..., None])
    bg = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    d = ImageDraw.Draw(bg)
    semi = ImageFont.truetype(r"C:\Windows\Fonts\seguisb.ttf", 30)
    body = ImageFont.truetype(r"C:\Windows\Fonts\segoeui.ttf", 20)
    small = ImageFont.truetype(r"C:\Windows\Fonts\segoeui.ttf", 17)
    d.text((42, 22), "Cursor.exe icon  +  one Watcher eye", font=semi, fill=(240, 248, 255, 255))
    d.text((43, 61), "Original pixels stay intact outside the small eye overlay.", font=small, fill=(131, 155, 187, 255))

    orig256 = original_frames[256].resize((192, 192), Image.Resampling.LANCZOS)
    new256 = modified_frames[256].resize((192, 192), Image.Resampling.LANCZOS)
    bg.alpha_composite(orig256, (92, 94))
    bg.alpha_composite(new256, (408, 94))
    d.text((305, 155), "+", font=ImageFont.truetype(r"C:\Windows\Fonts\segoeui.ttf", 56), fill=(111, 185, 219, 255))
    d.text((92, 298), "original Cursor icon", font=small, fill=(156, 174, 199, 255))
    d.text((408, 298), "Cursor icon + eye", font=semi, fill=(137, 224, 247, 255))

    # Actual pixel-size icons on a row, unchanged value range.
    x = 60
    y = 382
    d.text((60, 346), "Actual pixel sizes", font=semi, fill=(180, 202, 229, 255))
    for n in (128, 64, 48, 32, 24, 20, 16):
        im = modified_frames[n]
        bg.alpha_composite(im, (x, y))
        d.text((x + n / 2, y + 132), f"{n}px", font=small, fill=(136, 156, 186, 255), anchor="ma")
        x += n + 36
    return bg.convert("RGB")


def main():
    DOCS.mkdir(exist_ok=True, parents=True)
    base = Image.open(BASE_ICO)
    sizes = sorted(base.ico.sizes())
    originals = {n: base.ico.getimage((n, n)).convert("RGBA") for n, _ in sizes}
    assert set(originals) == {16, 20, 24, 32, 40, 48, 64, 128, 256}, originals.keys()

    eye = make_eye_overlay()
    modified = {}
    for n in sorted(originals):
        ov = eye.resize((n, n), Image.Resampling.LANCZOS)
        out = Image.alpha_composite(originals[n], ov).convert("RGBA")
        # Keep the original silhouette (including its rounded alpha edge) exactly:
        # the eye badge must never enlarge the transparent outline.
        out.putalpha(originals[n].getchannel("A"))
        modified[n] = out

    pack_ico(OUT_ICO, [(n, modified[n]) for n in sorted(modified)])
    modified[256].save(RES / "watcher-256.png", optimize=True)
    modified[256].save(DOCS / "watcher_icon_256.png", optimize=True)
    preview(originals, modified).save(DOCS / "watcher_icon_preview.png", optimize=True)

    print("generated", OUT_ICO, "bytes", OUT_ICO.stat().st_size, "sizes", sorted(modified))
    print("only the eye changed; original nine frames from", BASE_ICO)


if __name__ == "__main__":
    main()
