#!/usr/bin/env python3
"""Draws DuoShine's icon, a sun behind a fold, in every form that Windows, SteamOS and the settings page need.   make_icon.py
Needs NumPy and Pillow. The files keep the names under which Sunshine's code looks for them."""
import io, pathlib, struct
import numpy as np
from PIL import Image

root = pathlib.Path(__file__).resolve().parent.parent.parent
colour = lambda text: np.array([int(text[i:i + 2], 16) / 255 for i in (0, 2, 4)])
TOP, LOW = colour("ffb25e"), colour("f03a70")
MARKS = {"playing": colour("1f9d55"), "pausing": colour("8a5a00"), "locked": colour("4a3fd0")}  # in the corner, for the icon beside the clock


def draw(size, mark=None, room=0.0):
    """One picture. `room` is the empty border, as a part of the size."""
    many = max(4, 512 // size) if size < 512 else 2                                             # drawn larger, then made smaller
    n = size * many
    y, x = (np.mgrid[0:n, 0:n] + .5) / n
    small = size <= 32                                                                          # fewer and thicker rays, or they blur
    scale = 1 - 2 * room
    dx, dy = (x - .5) / scale, (y - .5) / scale
    pixel = 1 / (n * scale)
    inside = lambda distance: np.clip(.5 - distance / pixel, 0, 1)[..., None]                   # 1 within a shape, 0 outside
    picture, cover = np.zeros((n, n, 3)), np.zeros((n, n, 1))

    def put(paint, amount):
        nonlocal picture, cover
        picture = picture * (1 - amount) + paint * amount
        cover = cover * (1 - amount) + amount

    corner = .27                                                                                # the plate, with corners that begin gently
    ax, ay = np.maximum(np.abs(dx) - .5 + corner, 0), np.maximum(np.abs(dy) - .5 + corner, 0)
    plate = np.where(np.minimum(ax, ay) > 0, (ax ** 2.5 + ay ** 2.5) ** .4, np.maximum(ax, ay)) - corner
    t = np.clip(dy + .5, 0, 1)[..., None]
    put(TOP * (1 - t) + LOW * t, inside(plate))

    r, angle = np.hypot(dx, dy), np.arctan2(dy, dx)
    rays, disc, gap, wide = (8, .25, .032, .042) if small else (12, .2305, .0195, .0264)
    first, last = (.355, .385) if small else (.3104, .3691)
    edge = .0137
    half = np.maximum(r - (disc - edge), gap + edge - np.abs(dx))
    half = np.where(half > 0, np.hypot(np.maximum(r - (disc - edge), 0), np.maximum(gap + edge - np.abs(dx), 0)), half) - edge
    step = 2 * np.pi / rays
    turned = (angle + step * 100) % step - step / 2                                             # none lies on the fold
    along, across = r * np.cos(turned), r * np.sin(turned)
    ray = np.hypot(np.maximum(np.maximum(first - along, along - last), 0), across) - wide
    sun, right = np.minimum(half, ray), (dx > 0)[..., None]
    if not small:                                                                               # a soft shadow, and light along the upper edge
        shade = np.clip(1 - np.maximum(np.roll(sun, int(.012 * n), 0), 0) / .035, 0, 1)[..., None] ** 2
        put(LOW * .55, shade * .20 * inside(plate))
    put(np.array([1, .975, .945]), inside(sun) * np.where(right, .97, .66 if not small else .72))
    if not small:
        rim = np.clip(1 - np.abs(sun + .004) / .004, 0, 1)[..., None] * np.clip(.55 - dy * 1.6, 0, 1)[..., None]
        put(np.ones(3), rim * np.where(right, 0, .5))
        rim = np.clip(1 - np.abs(plate + .005) / .005, 0, 1)[..., None] * np.clip(-dy * 2, 0, 1)[..., None]
        put(np.ones(3), rim * .55)

    if mark:
        at, big = .245, .222
        mx, my = dx - at, dy - at
        put(np.ones(3), inside(np.hypot(mx, my) - big - .032)); put(MARKS[mark], inside(np.hypot(mx, my) - big))
        if mark == "playing": sign = np.maximum(-mx - .075, np.maximum(mx * .5 + my * .866, mx * .5 - my * .866) - .068)
        elif mark == "pausing": sign = np.maximum(np.abs(np.abs(mx) - .062) - .034, np.abs(my) - .105)
        else: sign = np.minimum(np.maximum(np.abs(mx) - .10, np.abs(my - .045) - .075), np.maximum(np.abs(np.hypot(mx, my + .03) - .068) - .022, my + .03))
        put(np.ones(3), inside(sign))
    pixels = np.concatenate([picture / np.maximum(cover, 1e-6), cover], 2)
    whole = (np.clip(pixels, 0, 1) * 255 + .5).astype("u1")
    return Image.fromarray(whole, "RGBA").resize((size, size), Image.BOX)


def ico(path, mark=None):
    """Every size is drawn for itself, so that the small ones are sharp. PNG inside, which Windows has read since Vista."""
    sizes, data = (16, 20, 24, 32, 40, 48, 64, 128, 256), []
    for size in sizes:
        file = io.BytesIO(); draw(size, mark).save(file, "PNG", optimize=True); data.append(file.getvalue())
    at = 6 + 16 * len(sizes)
    head = struct.pack("<HHH", 0, 1, len(sizes))
    for size, one in zip(sizes, data):
        head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(one), at); at += len(one)
    path.write_bytes(head + b"".join(data))


web = root / "src_assets/common/assets/web/public/images"
ico(root / "sunshine.ico"); ico(web / "sunshine.ico")
for mark in MARKS: ico(web / f"sunshine-{mark}.ico", mark)
draw(90).save(web / "logo-sunshine-45.png", optimize=True)                                      # shown at 45, sharp at 90
draw(256, room=.04).save(root / "steamos/duoshine.png", optimize=True)
draw(512).save(root / "docs/images/duoshine-icon.png", optimize=True)
