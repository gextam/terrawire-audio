"""Renders the app's icon: a small aluminium plate with the sign for earth.

    blender -b -P skin/icon.py -- out.png 4 1024
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from workshop import *

plate_size(128, 128, below=-120)
panel(corner=26, wall=False)
earth_sign(64, 22, 2.0)
picture(transparent=True)
