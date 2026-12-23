"""Models and renders the lower unit of the Windows app: buttons with lenses, a display and two windows for the devices.

    blender -b -P skin/deck.py -- out.png [scale] [samples]

It hangs right under the front panel, in the same light. The app lights the lenses and draws the signs on them. Distances
are the ones in app/Deck.cpp.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from workshop import *

W, H = 900, 126
RECORD, PLAY = (76, 54, 24), (152, 54, 17)                  # x, y, radius of the lens
NOISE, FEEDBACK, HEAR, FILES = (394, 54, 17), (458, 54, 17), (522, 54, 17), (584, 54, 17)
DISPLAY = (192, 19, 162, 76)
MIC, SPEAKER = (628, 27, 234, 26), (628, 76, 234, 26)


plate_size(W, H, below=(474 + H) / 2)
panel([(DISPLAY, 5, 0.075), (MIC, 4, 0.055), (SPEAKER, 4, 0.055)])
screws()
button(*RECORD, lens("red", (0.115, 0.002, 0.002)))
button(*PLAY, lens("green", (0.002, 0.050, 0.011)))
button(*NOISE, lens("blue", (0.002, 0.024, 0.100)))
button(*FEEDBACK, lens("blue", (0.002, 0.024, 0.100)))
button(*HEAR, lens("amber", (0.115, 0.042, 0.001)))
button(*FILES, lens("smoke", (0.016, 0.016, 0.017)))

for (x, y, r), *lines in ((RECORD, "RECORD"), (PLAY, "PLAY"), (NOISE, "NOISE", "FILTER"), (FEEDBACK, "FEEDBACK", "FILTER"), (HEAR, "HEAR", "MYSELF"), (FILES, "FILES")):
    for k, line in enumerate(lines):
        text(line, x, 104 - 5.5 * (len(lines) - 1) + 11 * k, 8.0, bold, spacing=1.06)
text("DRAG THE TAKE FROM HERE INTO A TRACK", DISPLAY[0] + DISPLAY[2] / 2, 109, 6.4, bold, spacing=1.10)
for (x, y, w, h), name in ((MIC, "MICROPHONE"), (SPEAKER, "SPEAKER")):
    text(name, x + w / 2, y - 6, 7.4, bold, spacing=1.12)

picture()
for (x, y, r), name in ((RECORD, "RECORD"), (PLAY, "PLAY"), (NOISE, "NOISE"), (FEEDBACK, "FEEDBACK"), (HEAR, "HEAR"), (FILES, "FILES")):
    grow = CAMERA / (CAMERA - 0.09)
    print(f"LAMP {name}: seen at {W / 2 + (x - W / 2) * grow:.2f}, {H / 2 + (y - H / 2) * grow:.2f}")
