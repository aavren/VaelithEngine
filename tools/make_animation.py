#!/usr/bin/env python3
"""Build the original Vaelith clockwork swift using only Python's standard library.

The local -Z axis points forward. The glTF skin contains a chest and two
articulated joints per wing. There is no dependency on Blender at build time.
"""
import json
import math
from pathlib import Path
import struct
import zlib

OUTPUT = Path(__file__).resolve().parents[1] / "examples/Showcase/assets/animated.glb"
positions, normals, colors, uv, joints, weights = [], [], [], [], [], []
blue = (.055, .23, .62)
indigo = (.029, .069, .26)
teal = (.02, .72, .75)
ice = (.58, .92, 1)
gold = (1, .47, .061)
black = (.011, .026, .078)


def triangle(a, b, c, color, outward, wing=False):
    """Emit flat-shaded facets with consistent winding and joint weights."""
    u = [x - y for x, y in zip(b, a)]
    v = [x - y for x, y in zip(c, a)]
    n = [u[(i+1) % 3] * v[(i+2) % 3] - u[(i+2) % 3] * v[(i+1) % 3] for i in range(3)]
    length = math.hypot(*n)
    if length < 1e-8:
        return
    if sum(x * y for x, y in zip(n, outward)) < 0:
        b, c = c, b
        n = [-x for x in n]
    for p in (a, b, c):
        x, y, z = p
        positions.append(p)
        normals.append([q / length for q in n])
        colors.append((*color, 1))
        uv.append((x * .5 + .5, z * .5 + .5))
        if wing:
            # The wing tip shares a small transition strip with the shoulder.
            shoulder = 1 if x < 0 else 3
            tip = min(1, max(0, (abs(x) - .48) / .31))
            joints.append((shoulder, shoulder + 1, 0, 0))
            weights.append((1 - tip, tip, 0, 0))
        else:
            joints.append((0, 0, 0, 0))
            weights.append((1, 0, 0, 0))


def body():
    # z, center y, half width, half height. Consecutive octagons form a hull.
    contours = [(-.68, .035, .001, .001), (-.49, .08, .094, .061),
                (-.34, .095, .139, .146), (-.21, .051, .145, .158),
                (.02, .002, .18, .173), (.29, -.023, .11, .09),
                (.52, .031, .025, .02)]
    for i, (start, end) in enumerate(zip(contours, contours[1:])):
        for j in range(8):
            def ring(section, k):
                z, y, width, height = section
                angle = math.tau * k / 8
                return (math.sin(angle) * width, y + math.cos(angle) * height, z)
            a, b = ring(start, j), ring(start, j + 1)
            c, d = ring(end, j + 1), ring(end, j)
            norm = (a[0] + b[0], a[1] + b[1] - 2*start[1], 0)
            color = [blue, indigo, teal, ice, ice, teal, indigo, blue][j]
            if i == 0:
                color = gold
            if i == 1 and j in [1, 6]:
                color = black
            triangle(a, b, c, color, norm)
            triangle(a, c, d, color, norm)
    for sign in (-1, 1):
        # Eyes and the high-contrast chevron tail.
        x = sign * .143
        triangle((x, .10, -.37), (x, .167, -.336), (x, .109, -.29), gold, (sign, 0, 0))
        triangle((0, .016, .32), (sign*.11, .01, .28), (sign*.29, .087, .73), blue, (0, 1, 0))
        triangle((0, .016, .32), (sign*.29, .087, .73), (0, .055, .51), indigo, (0, 1, 0))
        triangle((sign*.22, .074, .651), (sign*.29, .087, .73), (sign*.10, .058, .497),
                 gold, (0, 1, 0))


def wing(sign):
    # Sections at increasing distance from the center, with raised creases.
    sections = [(.09, .04, -.24, .28), (.35, .11, -.315, .20),
                (.57, .086, -.26, .217), (.71, .073, -.208, .20),
                (.89, .087, -.048, .202), (1.025, .112, .155, .205)]
    stations = []
    for x, y, front, back in sections:
        stations.append([(sign*x, y, front), (sign*x, y+.038, front*.57 + back*.43),
                         (sign*x, y-.02, back)])
    for i, (inner, outer) in enumerate(zip(stations, stations[1:])):
        for j in range(2):
            a, b, c, d = inner[j], outer[j], outer[j+1], inner[j+1]
            shade = [[teal, ice, gold, teal, ice], [blue, indigo, blue, indigo, gold]][j][i]
            triangle(a, b, c, shade, (0, 1, 0), True)
            triangle(a, c, d, shade if j == 0 else blue, (0, 1, 0), True)
        tip = (sign * (sections[i+1][0] + .047), outer[2][1]-.033, .36 - i*.025)
        triangle(inner[2], outer[2], tip, teal if i % 2 == 0 else indigo, (0, 1, 0), True)


def png():
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data))
    # A subtle woven-metal texture, embedded to keep this a single-file asset.
    pixels = bytearray()
    for y in range(64):
        pixels.append(0)
        for x in range(64):
            value = 236 if (x + y) % 8 == 0 else 255
            pixels.extend([value] * 3)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(pixels, 9)) + chunk(b"IEND", b""))


binary, views, accessors = bytearray(), [], []


def buffer(data, target=None):
    binary.extend(b"\x00" * (-len(binary) % 4))
    view = {"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)}
    if target:
        view["target"] = target
    views.append(view)
    binary.extend(data)
    return len(views)-1


def accessor(values, component=5126, target=None, limits=False):
    shape = {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4", 16: "MAT4"}[len(values[0])]
    fmt = {5126: "f", 5123: "H"}[component]
    packed = b"".join(struct.pack("<" + fmt * len(row), *row) for row in values)
    entry = {"bufferView": buffer(packed, target), "componentType": component, "count": len(values),
             "type": shape}
    if limits:
        entry.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
    accessors.append(entry)
    return len(accessors)-1


def clip(name, duration, motion, twist, lift):
    samplers, channels = [], []
    times = accessor([(duration * i / 8,) for i in range(9)], limits=True)

    def channel(node, path, values):
        channels.append({"sampler": len(samplers), "target": {"node": node, "path": path}})
        samplers.append({"input": times, "output": accessor(values), "interpolation": "LINEAR"})

    channel(1, "translation", [(0, lift * math.sin(math.tau * i/8), 0) for i in range(9)])
    for sign, shoulder in ((-1, 2), (1, 4)):
        for bone, angles in ((shoulder, motion), (shoulder+1, twist)):
            rotation = []
            for angle in angles:
                half = math.radians(sign * angle) / 2
                rotation.append((0, 0, math.sin(half), math.cos(half)))
            channel(bone, "rotation", rotation)
    return {"name": name, "samplers": samplers, "channels": channels}


def build():
    body()
    wing(-1)
    wing(1)
    attributes = {
        "POSITION": accessor(positions, target=34962, limits=True),
        "NORMAL": accessor(normals, target=34962),
        "COLOR_0": accessor(colors, target=34962),
        "TEXCOORD_0": accessor(uv, target=34962),
        "JOINTS_0": accessor(joints, 5123, 34962),
        "WEIGHTS_0": accessor(weights, target=34962),
    }
    indices = accessor([(i,) for i in range(len(positions))], 5123, 34963)
    nodes = [{"name": "Clockwork swift", "mesh": 0, "skin": 0},
             {"name": "Chest", "children": [2, 4]},
             {"name": "Left shoulder", "translation": [-.09, .04, 0], "children": [3]},
             {"name": "Left wingtip", "translation": [-.50, .04, 0]},
             {"name": "Right shoulder", "translation": [.09, .04, 0], "children": [5]},
             {"name": "Right wingtip", "translation": [.50, .04, 0]}]
    binds = [(0, 0), (-.09, .04), (-.59, .08), (.09, .04), (.59, .08)]
    inverse = accessor([(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, 0, 1) for x, y in binds])
    flap = clip("Flight", 1.2, [0, 29, 49, 31, 4, -26, -40, -25, 0],
                [-18, -32, -25, 7, 33, 40, 20, -8, -18], .068)
    glide = clip("Glide", 3.2, [12, 14, 17, 16, 13, 9, 8, 10, 12],
                 [11, 6, 5, 6, 10, 14, 15, 14, 11], .032)
    image = buffer(png())
    binary.extend(b"\x00" * (-len(binary) % 4))
    doc = {"asset": {"version": "2.0", "generator": "Vaelith make_animation.py"},
           "scene": 0, "scenes": [{"nodes": [0, 1]}], "nodes": nodes,
           "meshes": [{"primitives": [{"attributes": attributes, "indices": indices, "material": 0}]}],
           "skins": [{"joints": [1, 2, 3, 4, 5], "skeleton": 1, "inverseBindMatrices": inverse}],
           "animations": [flap, glide],
           "images": [{"bufferView": image, "mimeType": "image/png"}], "textures": [{"source": 0}],
           "materials": [{"doubleSided": True, "pbrMetallicRoughness": {
               "baseColorTexture": {"index": 0}, "metallicFactor": .19, "roughnessFactor": .38}}],
           "buffers": [{"byteLength": len(binary)}], "bufferViews": views, "accessors": accessors}
    text = json.dumps(doc, separators=(",", ":"), allow_nan=False).encode()
    text += b" " * (-len(text) % 4)
    data = (struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary))
            + struct.pack("<I4s", len(text), b"JSON") + text
            + struct.pack("<I4s", len(binary), b"BIN\x00") + binary)
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_bytes(data)
    print(f"{OUTPUT.name}: {len(positions)//3} triangles, {len(binds)} joints, {len(data)} bytes")


if __name__ == "__main__":
    build()
