"""Shared painting helpers for all texture scripts in model-sources/."""
import os
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image


class Canvas:
    """Color, height (m), roughness and metal of a square texture."""

    def __init__(self, side, n, ground, seed):
        self.side, self.n = side, n
        self.rng = np.random.default_rng(seed)
        self.color = np.empty((n, n, 3), np.float32)
        self.color[:] = ground
        self.height = np.zeros((n, n), np.float32)
        self.rough = np.full((n, n), 0.78, np.float32)
        self.metal = np.zeros((n, n), np.float32)

    def noise(self, cells, cells_v=None):
        """Soft random field -1..1 over the whole texture."""
        r = self.rng.random((cells_v or cells, cells), dtype=np.float32)
        b = Image.fromarray(r).resize((self.n, self.n), Image.BICUBIC)
        return np.clip(np.asarray(b) * 2 - 1, -1, 1)

    def soft(self, distance, width):
        """1 inside, 0 outside; the edge spans about one pixel."""
        px = self.side / self.n
        return np.clip((width - distance) / px + 0.5, 0, 1)

    def blend(self, s, mask, tone):
        f = self.color[s]
        self.color[s] = f + (np.asarray(tone, np.float32) - f) * mask[..., None]

    def rivets(self, s, d, along, mask=1.0, step=0.05):
        l = ((along / step) % 1 - 0.5) * step
        r2 = (d * d + l * l) / 0.0045 ** 2
        k = np.clip(1 - r2, 0, 1) * mask
        self.height[s] += 0.0012 * k
        self.color[s] *= (1 - 0.12 * np.clip(1 - np.abs(r2 - 1), 0, 1)
                          * mask)[..., None]

    def seam(self, s, d, mask=1.0, width=0.004, depth=0.0012):
        k = np.clip(1 - np.abs(d) / width, 0, 1) * mask
        self.height[s] -= depth * k
        self.color[s] *= (1 - 0.45 * k)[..., None]

    def swirl(self, tile=1024, wave=0.050):
        """Swirled finish of the Fokker sheet metal, -1..1.

        The zero lines of noise with a single wavelength are winding strokes; a
        second noise interrupts them. The tile is periodic and repeated over
        the image.
        """
        rng = np.random.default_rng(1916)
        f = np.fft.fftfreq(tile, self.side / self.n)
        k = np.hypot(f[:, None], f[None, :]) * wave
        b, c = (np.fft.ifft2(np.fft.fft2(rng.standard_normal((tile, tile)))
                             * np.exp(-((k - 1) / 0.35) ** 2)).real for _ in 'ab')
        b = np.exp(-(b / b.std() / 0.45) ** 2) * np.clip(0.65 + 0.6 * c / c.std(), 0, 1)
        b = (2.2 * b - 0.75).astype(np.float32)
        return np.tile(b, (self.n // tile,) * 2)

    def write(self, folder, name):
        """Three PNGs in folder: color, normal map (+Y) and ORM."""
        dv, du = np.gradient(self.height, self.side / self.n)
        nn = np.dstack([-du, -dv, np.ones_like(du)])
        nn /= np.linalg.norm(nn, axis=2, keepdims=True)
        orm = np.dstack([np.ones_like(self.rough), np.clip(self.rough, 0.05, 1),
                         self.metal]) * 255
        os.makedirs(folder, exist_ok=True)

        def save(kind, image):
            Image.fromarray(np.clip(image[::-1] + 0.5, 0, 255).astype(np.uint8)
                            ).save(os.path.join(folder, f'{name}_{kind}.png'),
                                   compress_level=4)
        # packing the PNGs takes longest, so do it in parallel
        with ThreadPoolExecutor() as pool:
            list(pool.map(lambda a: save(*a), [
                ('color', self.color), ('normal', (nn * 0.5 + 0.5) * 255),
                ('orm', orm)]))
        print(f'{name}: textures written, {self.n / self.side:.0f} px/m')
