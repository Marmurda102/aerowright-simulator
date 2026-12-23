"""The app's home screen sky (makeSkyPixels in src/ui/Home.cpp), bigger, for the website."""
import pathlib
import numpy as np
from PIL import Image

W, H = 2560, 1440


def hash2(x, y):
    h = (x.astype(np.int64) * 374761393 + y.astype(np.int64) * 668265263) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF).astype(np.float32) / 65535.0


def noise(x, y):
    fx, fy = np.floor(x), np.floor(y)
    ix, iy = fx.astype(np.int64), fy.astype(np.int64)
    tx, ty = x - fx, y - fy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a, b, c, d = hash2(ix, iy), hash2(ix + 1, iy), hash2(ix, iy + 1), hash2(ix + 1, iy + 1)
    return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty


def fbm(x, y, octaves):
    total, amp, norm = 0.0, 0.5, 0.0
    for _ in range(octaves):
        total = total + amp * noise(x, y)
        norm += amp
        x, y, amp = x * 2.03 + 17.1, y * 2.03 + 9.7, amp * 0.5
    return total / norm


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


v = ((np.arange(H) + 0.5) / H)[:, None] * np.ones((1, W))
u = ((np.arange(W) + 0.5) / W)[None, :] * np.ones((H, 1))
depth = 1 / (1.02 - v + 0.18)
g = v ** 1.4
sky = np.stack([0.16 + 0.52 * g, 0.38 + 0.44 * g, 0.72 + 0.24 * g], -1)
sun = np.exp(-((u - 0.80) ** 2 + ((v - 0.10) * 0.56) ** 2) * 18)
sky += sun[..., None] * np.array([0.35, 0.30, 0.18])
x, y = (u - 0.5) * depth * 2.6 * (W / H), depth * 2.2
wx = x + 0.9 * (fbm(x * 0.5 + 3.1, y * 0.5, 3) - 0.5)
wy = y + 0.9 * (fbm(x * 0.5, y * 0.5 + 7.3, 3) - 0.5)
n = fbm(wx, wy, 6)
lit = np.clip(0.80 + (n - fbm(wx + 0.06, wy - 0.10, 6)) * 5 - (n - 0.6) * 0.9, 0.45, 1.05)
cloud = np.stack([0.58 + 0.44 * lit, 0.62 + 0.40 * lit, 0.70 + 0.32 * lit], -1)
a = (smooth(0.50, 0.68, n) * (1 - smooth(0.55, 1.0, v) * 0.45))[..., None]
sky += (cloud - sky) * a
out = pathlib.Path(__file__).resolve().parent.parent / "website/images/sky.webp"
Image.fromarray((np.clip(sky, 0, 1) * 255 + 0.5).astype(np.uint8)).save(out, quality=82)
print(out, out.stat().st_size // 1024, "KB")
