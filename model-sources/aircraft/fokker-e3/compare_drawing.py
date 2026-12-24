"""Overlays the orthographic renderings on the drawing.

Usage:   python compare_drawing.py      (needs Pillow and numpy)
Result:  renders/comparison_side.png, _front.png, _plan.png
Blue = model, black = drawing. The drawing itself is not part of the repository (its
license is unclear); it is only read, from reference/ next to this script.
"""
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'renders')
DRAWING = Image.open(os.path.join(HERE, 'reference', 'Fokker-E.III_.png')).convert('L')
BOX = {'side': (420, 1290, 2900, 2170), 'front': (0, 0, 3310, 930),
       'plan': (420, 2270, 2900, 5590)}

for name, box in BOX.items():
    # fill with white outside the drawing (cropped wing)
    sheet = Image.new('L', (box[2] - box[0], box[3] - box[1]), 255)
    sheet.paste(DRAWING.crop((box[0], box[1], box[2],
                              min(box[3], DRAWING.height))), (0, 0))
    z = np.asarray(sheet, float) / 255
    m = np.asarray(Image.open(os.path.join(OUT, f'ortho_{name}.png'))
                   .convert('RGBA'), float) / 255
    alpha = m[..., 3:4]
    gray = m[..., :3].mean(axis=2, keepdims=True)
    blue = np.array([0.35, 0.62, 0.95]) * (0.55 + 0.6 * gray)
    image = 1 - alpha + alpha * np.clip(blue, 0, 1)
    image = image * (0.08 + 0.92 * z[..., None])
    Image.fromarray((np.clip(image, 0, 1) * 255).astype('uint8')).save(
        os.path.join(OUT, f'comparison_{name}.png'))
print('Comparison images written')


# ------------------------------------------------ deviation of the outlines in mm
def runs(v):
    d = np.diff(np.r_[0, v.astype(int), 0])
    return list(zip(np.where(d == 1)[0], np.where(d == -1)[0]))


def measure(name, box):
    """Outline edge of the model against the nearest line center of the drawing.

    Grid every 20 px, horizontal and vertical. Only lines 5 to 16 px wide
    (outlines) within 25 px count; edges without such a line are reported as
    "unmatched".
    """
    bottom = min(box[3], DRAWING.height)
    z = np.asarray(DRAWING.crop((box[0], box[1], box[2], bottom))) < 128
    m = np.asarray(Image.open(os.path.join(OUT, f'ortho_{name}.png'))
                   .convert('RGBA'))[:z.shape[0], :, 3] > 127
    values, unmatched = [], 0
    for zz, mm in ((z, m), (z.T, m.T)):
        for i in range(10, zz.shape[0], 20):
            centers = [(a + b - 1) / 2 for a, b in runs(zz[i]) if 5 <= b - a <= 16]
            for a, b in runs(mm[i]):
                for k in (a, b - 1):
                    if k in (0, zz.shape[1] - 1):
                        continue
                    d = min((abs(k - s) for s in centers), default=99)
                    if d <= 25:
                        values.append(d / 330 * 1000)
                    else:
                        unmatched += 1
    w = np.array(values)
    print(f'{name:6s} {len(w):4d} samples  median {np.median(w):4.1f} mm  '
          f'95 % below {np.percentile(w, 95):5.1f} mm  max {w.max():5.1f} mm  '
          f'unmatched {unmatched}')


for name, box in BOX.items():
    measure(name, box)


# --------------------------------------------- crosses: check position and shape
def crosses():
    fields = {'Fuselage': ('side', (1483, 1501, 1709, 1732)),
              'Wing right': ('plan', (788, 2612, 1323, 3144)),
              'Wing left': ('plan', (788, 4715, 1319, 5180))}
    for name, (view, (x0, y0, x1, y1)) in fields.items():
        box = BOX[view]
        z = np.asarray(DRAWING.crop((x0, y0, x1, y1))) < 128
        m = np.asarray(Image.open(os.path.join(OUT, f'texture_{view}.png'))
                       .convert('L').crop((x0 - box[0], y0 - box[1],
                                           x1 - box[0], y1 - box[1]))) < 70
        print(f'Cross {name:15s} overlap with the drawing '
              f'{100 * (z & m).sum() / (z | m).sum():.1f} %')


crosses()
