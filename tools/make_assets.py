"""Genera Assets/ a partir de tools/reference.png (1152x864, RGBA). Requiere numpy y opencv-python."""
from pathlib import Path
import cv2
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Assets"
OUT.mkdir(exist_ok=True)
ref = cv2.imread(str(ROOT / "tools/reference.png"), cv2.IMREAD_UNCHANGED)

X0, Y0, W, H = 144, 36, 864, 796      # recorte del chasis

# Transparencia: solo la mayor region opaca (elimina motas sueltas)
n, lab, st, _ = cv2.connectedComponentsWithStats((ref[..., 3] > 40).astype(np.uint8))
main = (lab == 1 + np.argmax(st[1:, cv2.CC_STAT_AREA])).astype(np.uint8)
ref[..., 3] = ref[..., 3] * cv2.dilate(main, np.ones((3, 3), np.uint8))
cv2.imwrite(str(OUT / "chassis.png"), ref[Y0:Y0 + H, X0:X0 + W])

# Pantalla sin texto: relleno vertical de cada caja, con el grano del cristal
GX, GY, GW, GH = 306, 288, 548, 336
rgb = ref[..., :3].astype(np.float32).copy()
rng = np.random.default_rng(3)
for x0, y0, x1, y1 in [(356, 364, 798, 482), (364, 506, 790, 572), (708, 303, 822, 338)]:
    top = cv2.GaussianBlur(rgb[y0 - 5:y0, x0:x1].mean(axis=0, keepdims=True), (31, 1), 0)
    bot = cv2.GaussianBlur(rgb[y1:y1 + 5, x0:x1].mean(axis=0, keepdims=True), (31, 1), 0)
    t = np.linspace(0, 1, y1 - y0)[:, None, None]
    fill = top * (1 - t) + bot * t + rng.normal(0, 1.1, (y1 - y0, x1 - x0, 1))
    m = np.zeros((y1 - y0, x1 - x0), np.float32)
    m[3:-3, 3:-3] = 1
    m = cv2.GaussianBlur(m, (7, 7), 0)[..., None]
    rgb[y0:y1, x0:x1] = rgb[y0:y1, x0:x1] * (1 - m) + fill * m
glass = np.clip(rgb[GY:GY + GH, GX:GX + GW], 0, 255).astype(np.uint8)
alpha = np.zeros((GH, GW), np.uint8)
cv2.rectangle(alpha, (34, 26), (GW - 35, GH - 27), 255, -1)
alpha = cv2.GaussianBlur(alpha, (0, 0), 9)
cv2.imwrite(str(OUT / "screen_clean.png"), np.dstack([glass, alpha]))

# Botones pulsados: la tecla baja 3 px, se oscurece y proyecta sombra arriba
for name, bx in (("key", 428), ("bpm", 605)):
    by, bw, bh = 710, 120, 68
    patch = ref[by:by + bh, bx:bx + bw, :3].astype(np.float32)
    face = patch[5:62, 5:115].copy()
    down = patch.copy()
    down[5:8, 5:115] = 18
    down[8:62, 5:115] = face[:54] * np.array((0.78, 0.86, 0.82), np.float32)
    shade = np.linspace(0.6, 1.0, 9)[:, None, None]
    down[8:17, 5:115] *= shade
    cv2.imwrite(str(OUT / f"{name}_down.png"), np.clip(down, 0, 255).astype(np.uint8))

# LED verde encendido (con halo)
yy, xx = np.mgrid[0:48, 0:48]
r = np.hypot(xx - 23.5, yy - 23.5)
core = np.clip(6.5 - r, 0, 1)
halo = np.clip(1 - r / 23.0, 0, 1) ** 2 * 0.65
hot = np.clip(1 - r / 6.0, 0, 1)[..., None]
col = np.array((110, 255, 90), np.float32) * (1 - hot) + np.array((220, 255, 220), np.float32) * hot
cv2.imwrite(str(OUT / "led_green.png"),
            np.dstack([col, np.maximum(core, halo) * 255]).astype(np.uint8))
print("Assets listos")
