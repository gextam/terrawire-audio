"""Models and renders the front panel of TERRAWIRE AUDIO: brushed aluminium, turned knobs, glass windows.

    blender -b -P skin/panel.py -- out.png [scale] [samples]

Everything that never changes is in the picture; the plugin draws the waveforms, the numbers and the pointers of the
knobs on top. Distances are in window pixels (900 x 474, y downwards), the same ones plugin/Panel.h uses, and are
divided by 100 for Blender. The script prints where the tops of the knobs end up in the picture, because the camera sees
the outer knobs slightly from the side.
"""
import bpy, math, os, sys
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(args[0]) if args else os.path.abspath("panel.png")
SCALE = float(args[1]) if len(args) > 1 else 1.0
SAMPLES = int(args[2]) if len(args) > 2 else 96
HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(HERE, "..", "assets")

W, H = 900, 474
DISPLAYS = [(40, 88, 402, 120), (458, 88, 402, 120)]
KEY, SCALE_BOX = (584, 36, 68, 28), (676, 36, 176, 28)
KNOBS_X, KNOBS_Y = [112, 281, 450, 619, 788], 317
READOUT = (56, 25, 73)                                         # width, height, distance below the knob's centre
SCREWS = [(20, 20), (W - 20, 20), (20, H - 20), (W - 20, H - 20)]
NAMES = ["AUTOTUNE", "VOICE CHANGER", "ROBOT", "REVERB", "GLITCH"]
CAMERA = 30.0                                                  # height above the panel
KNOB_TOP = 0.29
KNOB_SIZE = 1.12

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def at(x, y, z=0.0):
    return Vector(((x - W / 2) / 100, (H / 2 - y) / 100, z))


# ---- Materials -------------------------------------------------------------------------------------------------------
def material(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    return m, nodes, links, bsdf


def plain(name, colour, metallic=0.0, roughness=0.5, coat=0.0, specular=0.5):
    m, _, _, b = material(name)
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Metallic"].default_value = metallic
    b.inputs["Roughness"].default_value = roughness
    b.inputs["Coat Weight"].default_value = coat
    b.inputs["Coat Roughness"].default_value = 0.04
    b.inputs["Specular IOR Level"].default_value = specular
    return m


def math_node(nodes, links, op, a, b):
    n = nodes.new("ShaderNodeMath")
    n.operation = op
    for i, v in enumerate((a, b)):
        if isinstance(v, (int, float)):
            n.inputs[i].default_value = v
        elif v is not None:
            links.new(v, n.inputs[i])
    return n.outputs[0]


def noise(nodes, links, vector, scale, detail=4.0, roughness=0.6):
    n = nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    n.inputs["Roughness"].default_value = roughness
    links.new(vector, n.inputs["Vector"])
    return n.outputs[0]


def brushed(name, stretch, base=(0.86, 0.865, 0.87), rough=0.34, anisotropy=0.8, scratches=0.10):
    """Aluminium brushed from left to right: the grain is noise drawn out along x, and highlights spread across it."""
    m, nodes, links, b = material(name)
    coord = nodes.new("ShaderNodeTexCoord").outputs["Object"]
    grains = []
    for sx, sy, detail in stretch:
        mapping = nodes.new("ShaderNodeMapping")
        mapping.inputs["Scale"].default_value = (sx, sy, sx)
        links.new(coord, mapping.inputs["Vector"])
        grains.append(noise(nodes, links, mapping.outputs[0], 1.0, detail))
    grain = math_node(nodes, links, "ADD", math_node(nodes, links, "MULTIPLY", grains[0], 0.6), math_node(nodes, links, "MULTIPLY", grains[1], 0.4))
    centred = math_node(nodes, links, "SUBTRACT", grain, 0.5)

    tint = nodes.new("ShaderNodeMix")
    tint.data_type = "RGBA"
    tint.inputs["A"].default_value = (*[c * 0.72 for c in base], 1)
    tint.inputs["B"].default_value = (*[min(1.0, c * 1.12) for c in base], 1)
    links.new(grain, tint.inputs["Factor"])
    links.new(tint.outputs["Result"], b.inputs["Base Color"])
    links.new(math_node(nodes, links, "ADD", math_node(nodes, links, "MULTIPLY", centred, 0.35), rough), b.inputs["Roughness"])

    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = scratches
    bump.inputs["Distance"].default_value = 0.004
    links.new(grain, bump.inputs["Height"])
    links.new(bump.outputs[0], b.inputs["Normal"])

    b.inputs["Metallic"].default_value = 1.0
    b.inputs["Anisotropic"].default_value = anisotropy
    across = nodes.new("ShaderNodeCombineXYZ")
    across.inputs[1].default_value = 1.0
    links.new(across.outputs[0], b.inputs["Tangent"])
    return m


def turned(name, base=(0.95, 0.953, 0.955), rough=0.31, anisotropy=0.84):
    """Aluminium faced on a lathe: fine rings, and the fan of light that turns with the viewer instead of the knob."""
    m, nodes, links, b = material(name)
    coord = nodes.new("ShaderNodeTexCoord").outputs["Object"]
    split = nodes.new("ShaderNodeSeparateXYZ")
    links.new(coord, split.inputs[0])
    flat = nodes.new("ShaderNodeCombineXYZ")
    links.new(split.outputs[0], flat.inputs[0])
    links.new(split.outputs[1], flat.inputs[1])
    length = nodes.new("ShaderNodeVectorMath")
    length.operation = "LENGTH"
    links.new(flat.outputs[0], length.inputs[0])
    ring = nodes.new("ShaderNodeCombineXYZ")
    links.new(length.outputs["Value"], ring.inputs[0])
    grooves = noise(nodes, links, ring.outputs[0], 90.0, 6.0, 0.75)
    centred = math_node(nodes, links, "SUBTRACT", grooves, 0.5)

    tint = nodes.new("ShaderNodeMix")
    tint.data_type = "RGBA"
    tint.inputs["A"].default_value = (*[c * 0.70 for c in base], 1)
    tint.inputs["B"].default_value = (*[min(1.0, c * 1.08) for c in base], 1)
    links.new(grooves, tint.inputs["Factor"])
    links.new(tint.outputs["Result"], b.inputs["Base Color"])
    links.new(math_node(nodes, links, "ADD", math_node(nodes, links, "MULTIPLY", centred, 0.22), rough), b.inputs["Roughness"])

    normalise = nodes.new("ShaderNodeVectorMath")
    normalise.operation = "NORMALIZE"
    links.new(flat.outputs[0], normalise.inputs[0])
    links.new(normalise.outputs[0], b.inputs["Tangent"])
    b.inputs["Metallic"].default_value = 1.0
    b.inputs["Anisotropic"].default_value = anisotropy
    return m


FACE = brushed("face", [(1.1, 190.0, 5.0), (5.0, 420.0, 3.0)])
TURNED = turned("turned")
POLISHED = plain("polished", (0.92, 0.925, 0.93), 1.0, 0.13)
SIDE = plain("side", (0.60, 0.605, 0.61), 1.0, 0.30)
STEEL = turned("steel", (0.88, 0.885, 0.89), 0.36, 0.5)
PAINT = plain("paint", (0.003, 0.003, 0.0035), 0.0, 0.7, 0.0, 0.12)
GLASS = plain("glass", (0.0035, 0.0035, 0.0030), 0.0, 0.035, 0.0, 0.55)
HOLE = plain("hole", (0.004, 0.004, 0.004), 0.0, 0.8)
GREEN = plain("green", (0.0, 0.17, 0.018), 0.0, 0.5, 0.0, 0.2)
YELLOW = plain("yellow", (1.0, 0.50, 0.0), 0.0, 0.5, 0.0, 0.2)


# ---- Shapes ----------------------------------------------------------------------------------------------------------
def add(name, verts, faces, mat, smooth=False):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    if smooth:
        for p in mesh.polygons:
            p.use_smooth = True
    ob = bpy.data.objects.new(name, mesh)
    ob.data.materials.append(mat)
    scene.collection.objects.link(ob)
    return ob


def rounded(x, y, w, h, r, steps=10):
    """Outline of a rounded rectangle, anticlockwise as seen from above."""
    pts = []
    for cx, cy, start in ((x + w - r, y + h - r, 270), (x + w - r, y + r, 0), (x + r, y + r, 90), (x + r, y + h - r, 180)):
        for k in range(steps + 1):
            a = math.radians(start + 90 * k / steps)
            pts.append((cx + r * math.cos(a), cy - r * math.sin(a)))
    return pts


def slab(name, outline, z0, z1, mat):
    n = len(outline)
    verts = [tuple(at(x, y, z0)) for x, y in outline] + [tuple(at(x, y, z1)) for x, y in outline]
    faces = [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))] + [(k, (k + 1) % n, n + (k + 1) % n, n + k) for k in range(n)]
    return add(name, verts, faces, mat)


def lathe(name, x, y, bands, segments=320, knurl=None, size=1.0):
    """Bands are (material, [(radius, height), ...]); normals are smooth inside a band and break between bands."""
    for index, (mat, profile) in enumerate(bands):
        verts, faces = [], []
        for r, z in profile:
            for k in range(segments):
                a = 2 * math.pi * k / segments
                rr = r * size
                if knurl and knurl[0] == index:
                    rr += knurl[2] * abs(((k * knurl[1] / segments) % 1.0) * 2.0 - 1.0)
                verts.append((rr * math.cos(a), rr * math.sin(a), z))
        for i in range(len(profile) - 1):
            for k in range(segments):
                a, b = i * segments + k, i * segments + (k + 1) % segments
                faces.append((a, a + segments, b + segments, b))
        ob = add(f"{name}{index}", verts, faces, mat, smooth=not (knurl and knurl[0] == index))
        ob.location = at(x, y)


def text(body, x, y, cap, font, align="CENTER", spacing=1.0, mat=PAINT, weight=0.0):
    """Printed lettering; y is the baseline and `cap` the height of the capitals, in pixels."""
    c = bpy.data.curves.new("text", "FONT")
    c.body = body
    c.font = font
    c.size = cap / 100 / 0.70
    c.align_x = align
    c.space_character = spacing
    c.resolution_u = 24
    c.offset = weight
    ob = bpy.data.objects.new("text", c)
    ob.data.materials.append(mat)
    ob.location = at(x, y, 0.0006)
    scene.collection.objects.link(ob)
    return ob


# ---- The panel: a plate with rounded corners, pockets milled into it, and every edge broken ----------------------------
plate = slab("plate", rounded(2, 2, W - 4, H - 4, 7), -0.30, 0.0, FACE)
windows = [(d, 5, 0.075) for d in DISPLAYS] + [(KEY, 4, 0.055), (SCALE_BOX, 4, 0.055)]
windows += [((x - READOUT[0] / 2, KNOBS_Y + READOUT[2] - READOUT[1] / 2, READOUT[0], READOUT[1]), 4, 0.055) for x in KNOBS_X]
for k, ((x, y, w, h), r, depth) in enumerate(windows):
    cutter = slab(f"cutter{k}", rounded(x, y, w, h, r), -depth, 0.2, FACE)
    cutter.hide_render = True
    cut = plate.modifiers.new(f"cut{k}", "BOOLEAN")
    cut.operation, cut.object, cut.solver = "DIFFERENCE", cutter, "EXACT"
    slab(f"glass{k}", rounded(x + 0.5, y + 0.5, w - 1, h - 1, r), -depth, -depth + 0.012, GLASS)
edge = plate.modifiers.new("edges", "BEVEL")
edge.width, edge.segments, edge.limit_method, edge.angle_limit = 0.021, 3, "ANGLE", math.radians(50)
slab("behind", rounded(-200, -200, W + 400, H + 400, 5), -0.5, -0.31, HOLE)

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

# ---- Screws ----------------------------------------------------------------------------------------------------------
for i, (x, y) in enumerate(SCREWS):
    lathe("screw", x, y, [
        (STEEL, [(0.0400, 0.052), (0.060, 0.052), (0.078, 0.050)]),
        (POLISHED, [(0.078, 0.050), (0.090, 0.044), (0.099, 0.030), (0.102, 0.0)]),
    ], segments=128)
    turn = math.radians((17, 41, 5, 29)[i])
    hexagon = [(x + 4.6 * math.cos(turn + math.pi * k / 3), y + 4.6 * math.sin(turn + math.pi * k / 3)) for k in range(5, -1, -1)]
    slab("socket", hexagon, 0.0, 0.0525, HOLE)

# ---- Lettering and scales --------------------------------------------------------------------------------------------
bold = bpy.data.fonts.load(os.path.join(FONTS, "NationalPark-Bold.ttf"))
regular = bpy.data.fonts.load(os.path.join(FONTS, "NationalPark-Regular.ttf"))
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

# The earth sign, in enamel: the stem is a piece of earth wire
slab("stem", rounded(62.5, 24, 9, 23, 1.5), 0.0, 0.016, GREEN)
slab("stripe", rounded(65.6, 24.4, 2.8, 22.4, 1.2), 0.016, 0.0175, YELLOW)
for k, half in enumerate((18, 11.5, 5)):
    slab("bar", rounded(67 - half, 47 + 8.2 * k, 2 * half, 4.2, 2.0), 0.0, 0.012, PAINT)

# ---- Light: a studio with a large soft window above and to the left, a narrow one on the right ------------------------
def softbox(name, location, target, size, power, colour=(1, 1, 1)):
    light = bpy.data.lights.new(name, "AREA")
    light.shape, light.size, light.size_y, light.energy, light.color = "RECTANGLE", size[0], size[1], power, colour
    ob = bpy.data.objects.new(name, light)
    ob.location = location
    ob.rotation_euler = (Vector(target) - Vector(location)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(ob)
    return ob


softbox("window", (-2.9, 5.6, 6.6), (-0.5, 0.0, 0), (4.6, 2.0), 600, (1.0, 0.985, 0.96))
softbox("strip", (3.9, 7.4, 4.6), (2.9, 0.0, 0), (2.4, 1.2), 270, (0.93, 0.965, 1.0))
softbox("floor", (0.5, -6.4, 6.0), (0, 0, 0), (9.0, 1.2), 130, (0.96, 0.98, 1.0))

world = bpy.data.worlds.new("room")
scene.world = world
world.use_nodes = True
tree = world.node_tree
sky = next(n for n in tree.nodes if n.type == "BACKGROUND")
gen = tree.nodes.new("ShaderNodeTexCoord")
sep = tree.nodes.new("ShaderNodeSeparateXYZ")
ramp = tree.nodes.new("ShaderNodeValToRGB")
tree.links.new(gen.outputs["Generated"], sep.inputs[0])
tree.links.new(math_node(tree.nodes, tree.links, "ADD", math_node(tree.nodes, tree.links, "MULTIPLY", sep.outputs[0], 2.2), 0.5), ramp.inputs[0])
ramp.color_ramp.elements[0].color = (0.36, 0.37, 0.38, 1)
ramp.color_ramp.elements[1].color = (0.10, 0.105, 0.11, 1)
tree.links.new(ramp.outputs[0], sky.inputs[0])
sky.inputs[1].default_value = 0.55

# ---- Camera and picture ----------------------------------------------------------------------------------------------
cam = bpy.data.cameras.new("camera")
eye = bpy.data.objects.new("camera", cam)
eye.location = (0, 0, CAMERA)
cam.sensor_width = 36
cam.lens = 36 * CAMERA / (W / 100)
cam.clip_end = 100
scene.collection.objects.link(eye)
scene.camera = eye

scene.render.engine = "CYCLES"
prefs = bpy.context.preferences.addons["cycles"].preferences
for kind in ("OPTIX", "CUDA", "NONE"):
    try:
        prefs.compute_device_type = kind
        prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type == kind
        scene.cycles.device = "CPU" if kind == "NONE" else "GPU"
        break
    except TypeError:
        continue
scene.cycles.samples = SAMPLES
scene.cycles.use_adaptive_sampling = False
scene.cycles.use_denoising = SAMPLES < 400
scene.cycles.max_bounces = 8
scene.render.resolution_x, scene.render.resolution_y = round(W * SCALE), round(H * SCALE)
scene.render.resolution_percentage = 100
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"
scene.view_settings.exposure = 0.2
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGB"
scene.render.filepath = OUT
bpy.ops.render.render(write_still=True)

for x in KNOBS_X:
    p, grow = at(x, KNOBS_Y), CAMERA / (CAMERA - KNOB_TOP)
    print(f"KNOB {x}: top centre at {W / 2 + p.x * grow * 100:.2f}, {H / 2 - p.y * grow * 100:.2f}, enlarged {grow:.4f}")
