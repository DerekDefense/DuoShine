#!/usr/bin/env python3
"""Draws DuoShine's icon: DuoLight's two panels as a rising sun, meeting at the fold.   make_icon.py OUT.png [SIZE]"""
import sys
import numpy as np
from PIL import Image
n = 2048; y, x = np.mgrid[0:n, 0:n] / n
def soft(d): return np.clip(d * n / 2 + .5, 0, 1)[..., None]
img = np.zeros((n, n, 3)); img[:] = np.array([.03, .035, .07]) * (1 + .8 * (1 - y))[..., None]
dx, dy = x - .5, y - .5; r = np.hypot(dx, dy); left = (dx < 0)[..., None]
R = .235                                                                                                  # the sun
t = np.clip((y - .16) / .68, 0, 1)[..., None]
side = np.where(left, np.array([1., .42, .30]) * (1 - t) + np.array([.72, .16, .52]) * t, np.array([.28, .72, 1.]) * (1 - t) + np.array([.24, .26, .86]) * t)
near = np.clip(1 - np.abs(dx) / R, 0, 1)[..., None] ** 1.6
img += np.exp(-(dx / .05) ** 2 - (dy / .36) ** 2)[..., None] * np.array([.5, .42, .35]) * .8              # the light from the fold
img += side * (.34 * np.exp(-np.clip(r - R, 0, 1) / .07))[..., None]                                      # and around the sun
step = np.pi / 8; angle = np.arctan2(dy, dx); k = np.floor(angle / step); a = angle - (k + .5) * step     # sixteen rays, none on the fold
along, across = r * np.cos(a), np.abs(r * np.sin(a)); inner, outer = R + .042, .405
ray = soft(np.minimum(np.minimum(along - inner, outer - along), .030 * (outer - along) / (outer - inner) + .006 - across))
img = img * (1 - ray) + side * (1.12 - .5 * np.clip((along - inner) / (outer - inner), 0, 1))[..., None] * ray
disc = soft(np.minimum(R - r, np.abs(dx) - .010))
img = img * (1 - disc) + (side * (.5 + .7 * near) + near ** 4 * .3) * disc
size = int(sys.argv[2]) if len(sys.argv) > 2 else 1024
Image.fromarray((np.clip(img, 0, 1) ** (1 / 1.1) * 255).astype("u1")).resize((size, size), Image.LANCZOS).save(sys.argv[1])
