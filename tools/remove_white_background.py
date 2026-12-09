from pathlib import Path

import cv2
import numpy as np
from PIL import Image

source = Path(r"C:\Users\destan\Desktop\311ZLsNaB7L._AC_UF1000,1000_QL80_.jpg")
target = Path(__file__).resolve().parents[1] / "web" / "assets" / "m5sticks3.png"
target.parent.mkdir(parents=True, exist_ok=True)

bgr = cv2.imread(str(source), cv2.IMREAD_COLOR)
if bgr is None:
    raise SystemExit(f"Could not read {source}")

rgb = cv2.cvtColor(bgr, cv2.COLOR_BGR2RGB)
# Background is white/neutral and connected to image edges. The display's white
# area stays opaque because the device frame isolates it from the edges.
neutral = rgb.max(axis=2) - rgb.min(axis=2) < 65
bright = rgb.min(axis=2) > 170
background_candidate = (neutral & bright).astype(np.uint8)

flood = np.zeros((background_candidate.shape[0] + 2, background_candidate.shape[1] + 2), np.uint8)
for x in range(background_candidate.shape[1]):
    if background_candidate[0, x]:
        cv2.floodFill(background_candidate, flood, (x, 0), 2, loDiff=0, upDiff=0, flags=4)
    if background_candidate[-1, x]:
        cv2.floodFill(background_candidate, flood, (x, background_candidate.shape[0] - 1), 2, loDiff=0, upDiff=0, flags=4)
for y in range(background_candidate.shape[0]):
    if background_candidate[y, 0]:
        cv2.floodFill(background_candidate, flood, (0, y), 2, loDiff=0, upDiff=0, flags=4)
    if background_candidate[y, -1]:
        cv2.floodFill(background_candidate, flood, (background_candidate.shape[1] - 1, y), 2, loDiff=0, upDiff=0, flags=4)

alpha = np.where(background_candidate == 2, 0, 255).astype(np.uint8)
# Remove isolated JPEG speckles from the transparent background, but leave the
# connected product and its enclosed screen untouched.
alpha = cv2.morphologyEx(alpha, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
rgba = np.dstack([rgb, alpha])
ys, xs = np.where(alpha > 0)
if len(xs) == 0:
    raise SystemExit("Background removal removed entire image")
pad = 18
x0, x1 = max(0, xs.min() - pad), min(rgba.shape[1], xs.max() + pad + 1)
y0, y1 = max(0, ys.min() - pad), min(rgba.shape[0], ys.max() + pad + 1)
Image.fromarray(rgba[y0:y1, x0:x1], mode="RGBA").save(target, optimize=True)
print(f"Saved {target} ({x1 - x0}x{y1 - y0})")
