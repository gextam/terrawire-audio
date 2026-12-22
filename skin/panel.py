"""Models and renders the front panel of TERRAWIRE AUDIO: brushed aluminium, turned knobs, glass windows.

    blender -b -P skin/panel.py -- out.png [scale] [samples]

Everything that never changes is in the picture; the plugin draws the waveforms, the numbers and the pointers of the
knobs on top. Distances are in window pixels (900 x 474, y downwards), the same ones plugin/Panel.h uses. The script prints
where the tops of the knobs end up in the picture, because the camera sees the outer knobs slightly from the side.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from workshop import *

W, H = 900, 474
DISPLAYS = [(40, 88, 402, 120), (458, 88, 402, 120)]
KEY, SCALE_BOX = (584, 36, 68, 28), (676, 36, 176, 28)
KNOBS_X, KNOBS_Y = [112, 281, 450, 619, 788], 317
READOUT = (56, 25, 73)                                         # width, height, distance below the knob's centre
NAMES = ["AUTOTUNE", "VOICE CHANGER", "ROBOT", "REVERB", "GLITCH"]
KNOB_TOP = 0.29
KNOB_SIZE = 1.12

plate_size(W, H)
windows = [(d, 5, 0.075) for d in DISPLAYS] + [(KEY, 4, 0.055), (SCALE_BOX, 4, 0.055)]
windows += [((x - READOUT[0] / 2, KNOBS_Y + READOUT[2] - READOUT[1] / 2, READOUT[0], READOUT[1]), 4, 0.055) for x in KNOBS_X]
panel(windows)
screws()

# ---- Knobs -----------------------------------------------------------------------------------------------------------
T = KNOB_TOP
for x in KNOBS_X:
    lathe("knob", x, KNOBS_Y, [
        (TURNED, [(0.0005, T - 0.012), (0.10, T - 0.012), (0.20, T - 0.012), (0.318, T - 0.012)]),
        (POLISHED, [(0.318, T - 0.012), (0.330, T - 0.002), (0.334, T)]),
        (TURNED, [(0.334, T), (0.368, T)]),
        (POLISHED, [(0.368, T), (0.376, T - 0.004), (0.388, T - 0.018), (0.392, T - 0.026)]),
        (SIDE, [(0.392, T - 0.026), (0.424, 0.060)]),
        (POLISHED, [(0.430, 0.060), (0.446, 0.052), (0.452, 0.040), (0.454, 0.0)]),
    ], segments=720, knurl=(4, 96, 0.010), size=KNOB_SIZE)

# ---- Lettering and scales --------------------------------------------------------------------------------------------
text("TERRAWIRE AUDIO", 98, 48, 20.5, bold, "LEFT", 1.03)
text("The only voice plugin you will ever need", 99, 69, 10.4, regular, "LEFT", 1.02, weight=0.0006)
text("KEY", KEY[0] + KEY[2] / 2, 28, 7.6, bold, spacing=1.12)
text("SCALE", SCALE_BOX[0] + SCALE_BOX[2] / 2, 28, 7.6, bold, spacing=1.12)

for x, name in zip(KNOBS_X, NAMES):
    text(name, x, 438, 11.8, bold, spacing=1.06)
    low, high = ("MALE", "FEMALE") if name == "VOICE CHANGER" else ("0", "100")
    text(low, x - 37, KNOBS_Y + 72, 7.8, bold, "RIGHT", 1.05)
    text(high, x + 37, KNOBS_Y + 72, 7.8, bold, "LEFT", 1.05)
    for k in range(21):
        a = math.radians(-135 + 270 * k / 20)
        main = k % 10 == 0
        r0, r1, half = 59.0, 68.5 if main else 65.5 if k % 2 == 0 else 63.0, 0.9 if main else 0.55
        u, v = (math.sin(a), -math.cos(a)), (math.cos(a), math.sin(a))
        quad = [(x + u[0] * r + v[0] * s * half, KNOBS_Y + u[1] * r + v[1] * s * half) for r, s in ((r0, -1), (r0, 1), (r1, 1), (r1, -1))]
        add("tick", [tuple(at(px, py, 0.0006)) for px, py in quad], [(3, 2, 1, 0)], PAINT)

earth_sign(67, 24)
picture()

for x in KNOBS_X:
    p, grow = at(x, KNOBS_Y), CAMERA / (CAMERA - KNOB_TOP)
    print(f"KNOB {x}: top centre at {W / 2 + p.x * grow * 100:.2f}, {H / 2 - p.y * grow * 100:.2f}, enlarged {grow:.4f}")
