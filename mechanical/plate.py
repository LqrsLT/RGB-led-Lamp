"""Lay every part out in its print orientation on one plate and write a 3MF.

Each part stays a separate object in the 3MF, so the slicer can give the diffusers
another filament.
"""

import zipfile

import FreeCAD
import MeshPart

V = FreeCAD.Vector

BED = 256.0  # Bambu P2S
MARGIN = 3.0
GAP = 3.0

# rotations that put each part in its print orientation, as (axis, degrees) steps
ORIENT = {
    "base": [],
    "lid": [],
    "leaf": [(V(1, 0, 0), -90), (V(0, 0, 1), 90)],  # flat, toothed face up, long side along x
    "carriage": [],  # stands on its edge, teeth and tongue both on vertical faces
    "slider": [(V(1, 0, 0), 90)],  # nut pocket down, tongue up
    "knuckle": [(V(0, 1, 0), -90)],  # inner face down, pan teeth up
    "head": [(V(1, 0, 0), 90)],  # on its side, cup ring axis horizontal
    "knob": [(V(1, 0, 0), 90)],  # bolt-head pocket up
    "diffuser": [(V(1, 0, 0), 180)],  # closed end on the plate
}


def _oriented(shape, steps):
    s = shape.copy()
    for axis, deg in steps:
        s.rotate(V(0, 0, 0), axis, deg)
    bb = s.BoundBox
    s.translate(V(-bb.XMin, -bb.YMin, -bb.ZMin))
    return s


def _layout(items):
    """Base and lid side by side on the first row, then shelves of the rest, tallest first."""
    placed = []
    big = [i for i in items if i[0] in ("base", "lid")]
    small = [i for i in items if i[0] not in ("base", "lid")]

    x, row_h = MARGIN, 0.0
    for name, shape in big:
        bb = shape.BoundBox
        placed.append((name, shape, x, MARGIN))
        x += bb.XLength + GAP
        row_h = max(row_h, bb.YLength)

    shelves = []  # each is [y, height, next_x]
    next_y = MARGIN + row_h + GAP
    small.sort(key=lambda i: i[1].BoundBox.YLength, reverse=True)
    for name, shape in small:
        bb = shape.BoundBox
        for shelf in shelves:
            if shelf[2] + bb.XLength <= BED - MARGIN and bb.YLength <= shelf[1]:
                placed.append((name, shape, shelf[2], shelf[0]))
                shelf[2] += bb.XLength + GAP
                break
        else:
            shelves.append([next_y, bb.YLength, MARGIN + bb.XLength + GAP])
            placed.append((name, shape, MARGIN, next_y))
            next_y += bb.YLength + GAP

    result = []
    for name, shape, px, py in placed:
        s = shape.copy()
        s.translate(V(px, py, 0))
        result.append((name, s))
    return result


def _object_xml(index, name, shape):
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.03, AngularDeflection=0.15, Relative=False)
    points, facets = mesh.Topology
    verts = "".join(f'<vertex x="{p.x:.4f}" y="{p.y:.4f}" z="{p.z:.4f}"/>' for p in points)
    tris = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in facets)
    return (f'<object id="{index}" name="{name}" type="model"><mesh>'
            f"<vertices>{verts}</vertices><triangles>{tris}</triangles></mesh></object>")


def write_plate(parts, counts, path):
    items = []
    for name, n in counts.items():
        oriented = _oriented(parts[name], ORIENT[name])
        for i in range(n):
            items.append((f"{name}_{i + 1}" if n > 1 else name, oriented))
    placed = _layout(items)

    xs = [s.BoundBox.XMax for _, s in placed]
    ys = [s.BoundBox.YMax for _, s in placed]
    zs = [s.BoundBox.ZMax for _, s in placed]
    fits = max(xs) <= BED and max(ys) <= BED
    print(f"plate: {len(placed)} parts, used {max(xs):.0f} x {max(ys):.0f} mm of {BED:.0f}, "
          f"tallest {max(zs):.0f} mm, {'fits' if fits else 'DOES NOT FIT'}")

    objects = "".join(_object_xml(i + 1, n, s) for i, (n, s) in enumerate(placed))
    build = "".join(f'<item objectid="{i + 1}"/>' for i in range(len(placed)))
    model = ('<?xml version="1.0" encoding="UTF-8"?>'
             '<model unit="millimeter" xml:lang="en-US" '
             'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
             f"<resources>{objects}</resources><build>{build}</build></model>")
    content_types = ('<?xml version="1.0" encoding="UTF-8"?>'
                     '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                     '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                     '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>'
                     "</Types>")
    rels = ('<?xml version="1.0" encoding="UTF-8"?>'
            '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            '<Relationship Target="/3D/3dmodel.model" Id="rel0" '
            'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>'
            "</Relationships>")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", content_types)
        z.writestr("_rels/.rels", rels)
        z.writestr("3D/3dmodel.model", model)
    return placed
