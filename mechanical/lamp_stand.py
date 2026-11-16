"""Parametric model of the lamp stand: a round base for the perf board and three arms
at 120 degrees, each carrying one LED heatsink.

Run headless from the repo root:

    freecadcmd -c "import runpy; runpy.run_path('mechanical/lamp_stand.py', run_name='__main__')"

Writes one STL per part, a STEP of the whole assembly and preview images to
mechanical/out/. All sizes are in millimetres.
"""

import math
import os

import FreeCAD
import MeshPart
import Part

V = FreeCAD.Vector

# perf board
BOARD_X = 90.0
BOARD_Y = 70.0
BOARD_T = 1.6
BOARD_GAP = 0.4  # play around the board inside the corner pegs
BOARD_LIFT = 12.0  # underside of the board above the ground
BOARD_HEADROOM = 30.0  # free height above the board top

# base and lid
WALL = 2.4
FLOOR = 2.4
BASE_R = 62.0  # outside radius, the board diagonal needs about 57.5
LID_T = 3.0
LID_REBATE = 1.2  # how far the lid sits into the wall top
LID_PLAY = 0.2
LID_SCREW_PILOT = 2.5  # M3 self tapping into PLA
LID_SCREW_CLEAR = 3.4
LID_SCREW_ANGLES = (60.0, 180.0, 300.0)  # clear of the board edges and corners
LID_SCREW_R = BASE_R - WALL - 3.6
PEG_SIZE = 8.0  # square corner pegs the board rests on
PEG_LIP = 2.0  # how far the peg's locating lip rises above the board top
JACK_HOLE_D = 8.0  # DC barrel jack, placeholder until the part is chosen
JACK_ANGLE = 0.0
JACK_Z = 22.0
VENT_W = 2.4
VENT_H = 18.0
VENT_ANGLES = (80.0, 90.0, 100.0, 260.0, 270.0, 280.0)

# arms
ARM_ANGLES = (0.0, 120.0, 240.0)  # one arm along the long side of the footprint
EAR_R = 38.0  # pivot distance from the centre, sets how far an arm can lean out
EAR_T = 5.0
EAR_PIVOT_H = 16.0  # pivot height above the lid
WIRE_HOLE_R = 20.0
WIRE_HOLE_D = 10.0

# toothed joints
HIRTH_R = 10.0
HIRTH_H = 1.2
HIRTH_TEETH = 24  # 15 degree steps
BOLT_CLEAR = 3.4
NUT_AF = 5.9  # M3 nut across flats plus print clearance
NUT_DEPTH = 2.6
NUT_H = 2.4  # M3 nut thickness

# leaf
LEAF_W = 22.0
LEAF_T = 6.0
LEAF_LEN = 130.0  # pivot to top end
SLOT_W = 6.4
SLOT_FROM = 35.0
SLOT_TO = 120.0

# carriage and slider either side of the slot
TONGUE_W = SLOT_W - 0.4
TONGUE_LEN = 14.0
CARRIAGE_T = 4.0
CARRIAGE_SIZE = 22.0
SLIDER_T = 4.0
SLIDER_W = 18.0
SLIDER_H = 20.0

# head and heatsink
SINK_D = 21.0
SINK_H = 35.0
CUP_ID = SINK_D + 0.8
CUP_WALL = 2.0
CUP_BASE_T = 3.0
CUP_RING_H = 5.0
CUP_WIRE_SLOT_W = 3.0  # the LED wires run down fin gaps on opposite sides and out through these
TAB_T = 5.0
TAB_W = 26.0

# knuckle between carriage and head: tilt across the arm, pan along its radial line
KNUCKLE_R = HIRTH_R + 1.0  # half size of the block round each toothed face
PAN_Z = 8.0  # pan bolt above the tilt bolt, so the bolts and their deep nut pockets miss each other
PAN_LIFT = 17.0  # cup slab above the pan axis, clears the knuckle corners at any pan angle
BOLT = 25.0  # every joint uses the same M3 x 25, the nuts sit as deep as it reaches

# diffuser over the LED, translucent PETG
DIFF_WALL = 1.2
DIFF_OVERLAP = 8.0
DIFF_ABOVE = 12.0
DIFF_FIT = 0.4

# knob, holds an M3 socket head pressed in from the top
KNOB_D = 18.0
KNOB_H = 7.5
KNOB_HEAD_D = 5.5
KNOB_HEAD_DEPTH = 3.2
KNOB_FLUTES = 8

# tilts used for the preview and the footprint check
PREVIEW_LEAF_TILT = 10.0  # positive leans the arm outward
PREVIEW_HEAD_TILT = -12.0
PREVIEW_HEAD_PAN = -20.0  # negative swings the head away from its leaf
PREVIEW_SLOT_POS = 80.0
FOOTPRINT_X = 200.0
FOOTPRINT_Y = 150.0

BASE_H = BOARD_LIFT + BOARD_T + BOARD_HEADROOM + LID_T  # outside height, lid included
LID_TOP = BASE_H


def cyl(r, h, base=V(0, 0, 0), axis=V(0, 0, 1)):
    return Part.makeCylinder(r, h, base, axis)


def box(x0, y0, z0, x1, y1, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def rotated(shape, axis, deg, centre=V(0, 0, 0)):
    s = shape.copy()
    s.rotate(centre, axis, deg)
    return s


def moved(shape, offset):
    s = shape.copy()
    s.translate(offset)
    return s


def fuse_all(shapes):
    first, rest = shapes[0], shapes[1:]
    return first.multiFuse(rest).removeSplitter() if rest else first


def hex_prism(af, h, base=V(0, 0, 0)):
    r = af / math.sqrt(3.0)
    pts = [V(r * math.cos(math.radians(60 * i)), r * math.sin(math.radians(60 * i)), 0) for i in range(6)]
    pts.append(pts[0])
    return moved(Part.Face(Part.makePolygon(pts)).extrude(V(0, 0, h)), base)


def hirth(phase=0.0):
    """Radial toothed face on the +z side of z=0, axis on z. Two of these mesh when one
    faces the other turned by half a tooth, at any whole number of teeth."""
    n = HIRTH_TEETH
    pitch = 2 * math.pi / n
    sink = 0.6  # overlap into the part it sits on
    top = V(0, 0, HIRTH_H / 2)
    bottom = V(0, 0, -sink)
    sectors = []
    for i in range(n):
        a0 = phase + i * pitch
        am = a0 + pitch / 2
        a1 = a0 + pitch
        rr = HIRTH_R / math.cos(pitch / 4)  # reach the circle at the chord midpoints
        v1 = V(rr * math.cos(a0), rr * math.sin(a0), 0)
        pk = V(rr * math.cos(am), rr * math.sin(am), HIRTH_H)
        v2 = V(rr * math.cos(a1), rr * math.sin(a1), 0)
        v1b, pkb, v2b = (V(p.x, p.y, -sink) for p in (v1, pk, v2))
        faces = [
            (top, v1, pk),
            (top, pk, v2),
            (v1, v1b, pkb, pk),
            (pk, pkb, v2b, v2),
            (top, bottom, v1b, v1),
            (top, v2, v2b, bottom),
            (bottom, pkb, v1b),
            (bottom, v2b, pkb),
        ]
        shell = Part.Shell([Part.Face(Part.makePolygon(list(f) + [f[0]])) for f in faces])
        solid = Part.Solid(shell)
        if solid.Volume < 0:
            solid.reverse()
        sectors.append(solid)
    teeth = fuse_all(sectors)
    teeth = teeth.common(cyl(HIRTH_R, HIRTH_H + sink + 1, V(0, 0, -sink)))
    return teeth.cut(cyl(BOLT_CLEAR / 2 + 0.6, 10, V(0, 0, -5)))


def hirth_facing(direction, phase=0.0):
    """Toothed face pointing along +y or -y, for plates that lie in the xz plane."""
    t = hirth(phase)
    return rotated(t, V(1, 0, 0), -90 if direction > 0 else 90)


def hirth_facing_x(direction, phase=0.0):
    """Toothed face pointing along +x or -x, for plates that lie in the yz plane."""
    return rotated(hirth(phase), V(0, 1, 0), 90 if direction > 0 else -90)


def plate_xz(x_half, z0, z1, y0, y1, round_bottom=False, round_top=False):
    """Plate in the xz plane, with optional half round ends centred on x=0."""
    r = x_half
    zb = z0 + r if round_bottom else z0
    zt = z1 - r if round_top else z1
    parts = [box(-r, y0, zb, r, y1, zt)]
    if round_bottom:
        parts.append(cyl(r, y1 - y0, V(0, y0, zb), V(0, 1, 0)))
    if round_top:
        parts.append(cyl(r, y1 - y0, V(0, y0, zt), V(0, 1, 0)))
    return fuse_all(parts)


def plate_yz(y_half, z0, z1, x0, x1, round_bottom=False):
    """Plate in the yz plane, with an optional half round bottom centred on y=0."""
    return rotated(plate_xz(y_half, z0, z1, -x1, -x0, round_bottom=round_bottom), V(0, 0, 1), 90)


def bolt_hole_y(z=0.0):
    return cyl(BOLT_CLEAR / 2, 200, V(0, -100, z), V(0, 1, 0))


def bolt_hole_x(y, z):
    return cyl(BOLT_CLEAR / 2, 200, V(-100, y, z), V(1, 0, 0))


def nut_pocket_y(y_face, direction, z=0.0, depth=NUT_DEPTH):
    """Hex pocket for an M3 nut, opening on the face at y_face and going into the part."""
    p = rotated(hex_prism(NUT_AF, depth + 0.01), V(1, 0, 0), -90)  # along +y
    if direction < 0:
        p = rotated(p, V(1, 0, 0), 180)
    return moved(p, V(0, y_face - 0.005 * direction, z))


def nut_pocket_x(x_face, y, z, depth):
    """Hex pocket opening on the face at x_face and going into the part along +x."""
    p = rotated(hex_prism(NUT_AF, depth + 0.01), V(0, 1, 0), 90)
    return moved(p, V(x_face - 0.005, y, z))


# Stack along the pivot axis (local y), measured from the ear's centre plane
EAR_Y0 = -EAR_T / 2
EAR_Y1 = EAR_T / 2
LEAF_Y0 = EAR_Y1 + HIRTH_H
LEAF_Y1 = LEAF_Y0 + LEAF_T
CARR_Y0 = LEAF_Y1
CARR_Y1 = CARR_Y0 + CARRIAGE_T
KN_Y0 = CARR_Y1 + HIRTH_H
KN_Y1 = KN_Y0 + 2 * KNUCKLE_R
SLIDER_Y1 = LEAF_Y0
SLIDER_Y0 = SLIDER_Y1 - SLIDER_T

# pan joint, across the knuckle's outer face (local +x)
PAN_Y = KN_Y0 + KNUCKLE_R
KN_X1 = KNUCKLE_R
HEAD_X0 = KN_X1 + HIRTH_H
HEAD_X1 = HEAD_X0 + TAB_T
CUP_RO = CUP_ID / 2 + CUP_WALL
CUP_YC = PAN_Y
CUP_Z = PAN_Z + PAN_LIFT  # cup slab underside above the tilt pivot

# nuts sit deeper where the bolt does not reach the far face
KNOB_UNDER_HEAD = KNOB_H - KNOB_HEAD_DEPTH
TILT_NUT_DEPTH = KNOB_UNDER_HEAD + SLIDER_T + LEAF_T + CARRIAGE_T + HIRTH_H + 2 * KNUCKLE_R - BOLT + NUT_H + 0.5
PAN_NUT_DEPTH = KNOB_UNDER_HEAD + TAB_T + HIRTH_H + 2 * KNUCKLE_R - BOLT + NUT_H + 0.5


def make_base():
    shell = cyl(BASE_R, BASE_H).cut(cyl(BASE_R - WALL, BASE_H, V(0, 0, FLOOR)))
    rebate = cyl(BASE_R - WALL + LID_REBATE, LID_T + 1, V(0, 0, BASE_H - LID_T))
    shell = shell.cut(rebate)

    pegs = []
    seat = BOARD_LIFT
    hx = BOARD_X / 2 + BOARD_GAP
    hy = BOARD_Y / 2 + BOARD_GAP
    for sx in (-1, 1):
        for sy in (-1, 1):
            # the board corner sits on the inner part, the outer L stands up to locate it
            x_in, y_in = sx * (hx - PEG_SIZE + 2), sy * (hy - PEG_SIZE + 2)
            x_out, y_out = sx * (hx + 2.5), sy * (hy + 2.5)
            column = box(min(x_in, x_out), min(y_in, y_out), FLOOR - 0.1,
                         max(x_in, x_out), max(y_in, y_out), seat)
            lip_top = seat + BOARD_T + PEG_LIP
            lip = box(min(x_in, x_out), min(y_in, y_out), seat - 0.1,
                      max(x_in, x_out), max(y_in, y_out), lip_top)
            board_corner = box(-hx, -hy, seat, hx, hy, lip_top + 1)
            pegs.append(column)
            pegs.append(lip.cut(board_corner))
    pegs_shape = fuse_all(pegs).common(cyl(BASE_R - 0.5, BASE_H))

    bosses = []
    for a in LID_SCREW_ANGLES:
        c = V(LID_SCREW_R * math.cos(math.radians(a)), LID_SCREW_R * math.sin(math.radians(a)), 0)
        bosses.append(cyl(4.0, BASE_H - LID_T - FLOOR + 0.1, c + V(0, 0, FLOOR - 0.1)))
    base = fuse_all([shell, pegs_shape] + bosses)
    for a in LID_SCREW_ANGLES:
        c = V(LID_SCREW_R * math.cos(math.radians(a)), LID_SCREW_R * math.sin(math.radians(a)), 0)
        base = base.cut(cyl(LID_SCREW_PILOT / 2, 20, c + V(0, 0, BASE_H - LID_T - 18)))

    jack_dir = V(math.cos(math.radians(JACK_ANGLE)), math.sin(math.radians(JACK_ANGLE)), 0)
    base = base.cut(cyl(JACK_HOLE_D / 2, WALL * 4, jack_dir * (BASE_R - WALL * 2) + V(0, 0, JACK_Z), jack_dir))

    for a in VENT_ANGLES:
        slot = box(BASE_R - WALL * 2, -VENT_W / 2, FLOOR + 6, BASE_R + 1, VENT_W / 2, FLOOR + 6 + VENT_H)
        base = base.cut(rotated(slot, V(0, 0, 1), a))
    return base.removeSplitter()


def ear_local():
    """Hinge ear in the arm frame: pivot at the origin, x outward, y along the pivot."""
    z_lid = -EAR_PIVOT_H
    ear = plate_xz(HIRTH_R + 1, z_lid - 0.1, HIRTH_R + 1, EAR_Y0, EAR_Y1, round_top=True)
    ear = ear.fuse(moved(hirth_facing(+1), V(0, EAR_Y1, 0)))
    ear = ear.cut(bolt_hole_y()).cut(nut_pocket_y(EAR_Y0, +1))
    return ear.removeSplitter()


def arm_frame(shape, angle):
    """Arm frame to world: pivot sits above the lid on the arm's radial line."""
    s = moved(shape, V(EAR_R, 0, LID_TOP + EAR_PIVOT_H))
    return rotated(s, V(0, 0, 1), angle)


def make_lid():
    lid = cyl(BASE_R - WALL + LID_REBATE - LID_PLAY, LID_T, V(0, 0, BASE_H - LID_T))
    for a in LID_SCREW_ANGLES:
        c = V(LID_SCREW_R * math.cos(math.radians(a)), LID_SCREW_R * math.sin(math.radians(a)), 0)
        lid = lid.cut(cyl(LID_SCREW_CLEAR / 2, 10, c + V(0, 0, BASE_H - 5)))
        lid = lid.cut(cyl(3.2, 2.0, c + V(0, 0, BASE_H - 1.6)))  # sink the screw head a bit
    for a in ARM_ANGLES:
        lid = lid.fuse(arm_frame(ear_local(), a))
        d = V(math.cos(math.radians(a)), math.sin(math.radians(a)), 0)
        lid = lid.cut(cyl(WIRE_HOLE_D / 2, 10, d * WIRE_HOLE_R + V(0, 0, BASE_H - 5)))
    return lid.removeSplitter()


def make_leaf():
    """Leaf in its own frame: pivot at the origin, length up z, lying in the xz plane."""
    r = LEAF_W / 2
    leaf = plate_xz(r, -r, LEAF_LEN, LEAF_Y0, LEAF_Y1, round_bottom=True, round_top=True)
    leaf = leaf.fuse(moved(hirth_facing(-1, phase=math.pi / HIRTH_TEETH), V(0, LEAF_Y0, 0)))
    leaf = leaf.cut(bolt_hole_y())
    slot = plate_xz(SLOT_W / 2, SLOT_FROM - SLOT_W / 2, SLOT_TO + SLOT_W / 2, LEAF_Y0 - 1, LEAF_Y1 + 1,
                    round_bottom=True, round_top=True)
    leaf = leaf.cut(slot)
    return leaf.removeSplitter()


def make_carriage():
    """Front block keyed into the slot, toothed face outward. Pivot at the origin."""
    h = CARRIAGE_SIZE / 2
    body = box(-h, CARR_Y0, -h, h, CARR_Y1, h)
    tongue = box(-TONGUE_W / 2, CARR_Y0 - LEAF_T / 2 + 0.2, -TONGUE_LEN / 2, TONGUE_W / 2, CARR_Y0 + 0.1,
                 TONGUE_LEN / 2)
    c = fuse_all([body, tongue, moved(hirth_facing(+1), V(0, CARR_Y1, 0))])
    return c.cut(bolt_hole_y()).removeSplitter()


def make_slider():
    """Back plate behind the slot. The tilt bolt's knob sits on its back."""
    body = box(-SLIDER_W / 2, SLIDER_Y0, -SLIDER_H / 2, SLIDER_W / 2, SLIDER_Y1, SLIDER_H / 2)
    tongue = box(-TONGUE_W / 2, SLIDER_Y1 - 0.1, -TONGUE_LEN / 2, TONGUE_W / 2, SLIDER_Y1 + LEAF_T / 2 - 0.2,
                 TONGUE_LEN / 2)
    s = fuse_all([body, tongue])
    return s.cut(bolt_hole_y()).removeSplitter()


def make_knuckle():
    """Block between carriage and head. Tilt teeth on the back, pan teeth on the outer side.
    Tilt pivot at the origin."""
    r = KNUCKLE_R
    k = plate_xz(r, -r, PAN_Z + r, KN_Y0, KN_Y1, round_bottom=True)
    k = k.fuse(moved(hirth_facing(-1, phase=math.pi / HIRTH_TEETH), V(0, KN_Y0, 0)))
    k = k.fuse(moved(hirth_facing_x(+1), V(KN_X1, PAN_Y, PAN_Z)))
    k = k.cut(bolt_hole_y()).cut(nut_pocket_y(KN_Y1, -1, depth=TILT_NUT_DEPTH))
    k = k.cut(bolt_hole_x(PAN_Y, PAN_Z)).cut(nut_pocket_x(-r, PAN_Y, PAN_Z, PAN_NUT_DEPTH))
    return k.removeSplitter()


def make_head():
    """Toothed tab on the outer side, slab over the knuckle, cup on the slab.
    Same frame as the knuckle, pan axis along x through (PAN_Y, PAN_Z)."""
    r = TAB_W / 2
    slab_top = CUP_Z + CUP_BASE_T
    tab = moved(plate_yz(r, PAN_Z - r, slab_top, HEAD_X0, HEAD_X1, round_bottom=True), V(0, PAN_Y, 0))
    tab = tab.fuse(moved(hirth_facing_x(-1, phase=math.pi / HIRTH_TEETH), V(HEAD_X0, PAN_Y, PAN_Z)))
    cup_c = V(0, CUP_YC, CUP_Z)
    cup = cyl(CUP_RO, CUP_BASE_T + CUP_RING_H, cup_c)
    cup = cup.cut(cyl(CUP_ID / 2, CUP_RING_H + 1, cup_c + V(0, 0, CUP_BASE_T)))
    slab = box(0, PAN_Y - r, CUP_Z, HEAD_X1, PAN_Y + r, slab_top)
    head = fuse_all([tab, cup, slab])
    head = head.cut(bolt_hole_x(PAN_Y, PAN_Z))
    # one slot each side, along the arm, so neither wire runs into the tab
    head = head.cut(box(-CUP_WIRE_SLOT_W / 2, CUP_YC - CUP_RO - 1, slab_top,
                        CUP_WIRE_SLOT_W / 2, CUP_YC + CUP_RO + 1, slab_top + CUP_RING_H + 1))
    return head.removeSplitter()


def make_heatsink_dummy():
    """Stand-in for the bought heatsink, only for the preview and the fit check."""
    base = V(0, CUP_YC, CUP_Z + CUP_BASE_T)
    sink = cyl(SINK_D / 2, SINK_H, base)
    led = box(-2, CUP_YC - 2, CUP_Z + CUP_BASE_T + SINK_H, 2, CUP_YC + 2, CUP_Z + CUP_BASE_T + SINK_H + 1.2)
    return sink.fuse(led)


def make_diffuser():
    """Translucent cap that slides over the top of the heatsink fins."""
    ri = SINK_D / 2 + DIFF_FIT / 2
    ro = ri + DIFF_WALL
    z0 = CUP_Z + CUP_BASE_T + SINK_H - DIFF_OVERLAP
    cap = cyl(ro, DIFF_OVERLAP + DIFF_ABOVE, V(0, CUP_YC, z0))
    cap = cap.cut(cyl(ri, DIFF_OVERLAP + DIFF_ABOVE - DIFF_WALL, V(0, CUP_YC, z0 - 0.01)))
    return cap


def make_knob():
    """Knob along +y from y=0. The bolt head presses into the pocket on the outer face."""
    k = cyl(KNOB_D / 2, KNOB_H)
    for i in range(KNOB_FLUTES):
        a = 2 * math.pi * i / KNOB_FLUTES
        k = k.cut(cyl(1.8, KNOB_H + 2, V(KNOB_D / 2 * math.cos(a), KNOB_D / 2 * math.sin(a), -1)))
    k = k.cut(cyl(BOLT_CLEAR / 2, KNOB_H + 2, V(0, 0, -1)))
    k = k.cut(cyl(KNOB_HEAD_D / 2, KNOB_HEAD_DEPTH + 1, V(0, 0, KNOB_H - KNOB_HEAD_DEPTH)))
    return rotated(k, V(1, 0, 0), -90).removeSplitter()


def place_arm(parts, angle, leaf_tilt, head_tilt, slot_pos, head_pan=0.0):
    """World placement of one arm's moving parts."""

    def at_pivot(shape):
        # outward lean is a rotation about local y, positive x tips toward +x
        return arm_frame(rotated(shape, V(0, 1, 0), leaf_tilt), angle)

    def on_slot(shape, extra_tilt=0.0):
        s = rotated(shape, V(0, 1, 0), extra_tilt)
        return at_pivot(moved(s, V(0, 0, slot_pos)))

    def on_head(shape):
        return on_slot(rotated(shape, V(1, 0, 0), head_pan, V(0, PAN_Y, PAN_Z)), head_tilt)

    knob = parts["knob"]
    return {
        "leaf": at_pivot(parts["leaf"]),
        "knob_hinge": at_pivot(moved(knob, V(0, LEAF_Y1, 0))),
        "carriage": on_slot(parts["carriage"]),
        "slider": on_slot(parts["slider"]),
        "knob_tilt": on_slot(moved(rotated(knob, V(0, 0, 1), 180), V(0, SLIDER_Y0, 0))),
        "knuckle": on_slot(parts["knuckle"], head_tilt),
        "head": on_head(parts["head"]),
        "knob_pan": on_head(moved(rotated(knob, V(0, 0, 1), -90), V(HEAD_X1, PAN_Y, PAN_Z))),
        "heatsink": on_head(parts["heatsink"]),
        "diffuser": on_head(parts["diffuser"]),
    }


def write_stl(shape, path):
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.03, AngularDeflection=0.15, Relative=False)
    mesh.write(path)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "out")
    os.makedirs(out, exist_ok=True)

    parts = {
        "base": make_base(),
        "lid": make_lid(),
        "leaf": make_leaf(),
        "carriage": make_carriage(),
        "slider": make_slider(),
        "knuckle": make_knuckle(),
        "head": make_head(),
        "knob": make_knob(),
        "diffuser": make_diffuser(),
        "heatsink": make_heatsink_dummy(),
    }
    counts = {"base": 1, "lid": 1, "leaf": 3, "carriage": 3, "slider": 3, "knuckle": 3, "head": 3, "knob": 9, "diffuser": 3}
    for name, shape in parts.items():
        print(f"{name:9s} valid={shape.isValid()} solids={len(shape.Solids)} vol={shape.Volume / 1000:7.1f} cm3")
        if name in counts:
            write_stl(shape, os.path.join(out, f"{name}_x{counts[name]}.stl"))

    world = {"base": parts["base"], "lid": parts["lid"]}
    for i, a in enumerate(ARM_ANGLES):
        for k, s in place_arm(parts, a, PREVIEW_LEAF_TILT, PREVIEW_HEAD_TILT, PREVIEW_SLOT_POS,
                                PREVIEW_HEAD_PAN).items():
            world[f"{k}_{i}"] = s
    assembly = Part.makeCompound(list(world.values()))
    assembly.exportStep(os.path.join(out, "assembly.step"))
    # for viewing only, the heatsinks in it are stand-ins and the parts overlap at the teeth
    write_stl(assembly, os.path.join(out, "assembly_view_only.stl"))

    # footprint at the preview pose and at the steepest outward lean the footprint allows
    bb = Part.makeCompound(list(world.values())).BoundBox
    print(f"preview pose: {bb.XLength:.0f} x {bb.YLength:.0f} x {bb.ZLength:.0f} mm (z {bb.ZMin:.0f}..{bb.ZMax:.0f})")
    for tilt in range(0, 41, 5):
        moving = [parts["base"]]
        for a in ARM_ANGLES:
            p = place_arm(parts, a, tilt, 0.0, SLOT_TO)
            moving += [p["head"], p["leaf"], p["diffuser"], p["knob_pan"]]
        b = Part.makeCompound(moving).BoundBox
        fits = b.XLength <= FOOTPRINT_X and b.YLength <= FOOTPRINT_Y
        print(f"lean {tilt:2d} deg, head at slot top: {b.XLength:5.0f} x {b.YLength:5.0f} mm {'fits' if fits else 'too big'}")

    import bambu3mf  # noqa: E402, lives next to this file
    import plate  # noqa: E402
    import preview  # noqa: E402

    coloured = []
    for name, shape in world.items():
        key = name.split("_")[0]
        material = "PETG" if key in ("head", "diffuser") else "PLA"
        coloured.append((name, shape, (preview.colour_of(name).upper(), material)))
    bambu3mf.write_coloured(coloured, os.path.join(out, "assembly_coloured.3mf"))

    preview.render(world, out)
    placed = plate.write_plate(parts, counts, os.path.join(out, "demo_plate.3mf"))
    preview.render_plate(placed, plate.BED, out)


if __name__ == "__main__":
    import sys

    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main()
