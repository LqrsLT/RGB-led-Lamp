# Lamp stand: 3D printed base and three adjustable LED arms

## Why

The electronics need a body. Lars asked for a 3D printed stand on 2026-11-15: a base that holds
the perf board and takes the power input, plus three "leafs" that each carry one LED heatsink
and can be aimed independently, so the three colours can be mixed or split on the ceiling.

This is the M5 "enclosure" row in `.claude/docs/product.md`, started early so the
electronics have something to sit in.

## Requirements, as given

Lars's own words, lightly cleaned up. These are the spec. Ask him before trading any of
them away.

| # | Requirement |
|---|---|
| Q1 | Perf board is **90 x 70 mm**, a standard board with a grid of holes (mounting hole positions not yet measured) |
| Q2 | Board floats **at least 10 mm off the ground** |
| Q3 | At least **30 mm clearance above the top of the perf board** so the parts fit |
| Q4 | A **base** where the power comes in and the board sits |
| Q5 | **Three independently moving leafs**, "trifold-like" |
| Q6 | LEDs are on round heatsinks **35 mm tall, 21 mm diameter**. The LED sits in the centre of the 21 mm face, and the emitter is about **4 x 4 mm** |
| Q7 | **Height and angle of each light adjustable**, so the spots can be mixed or separated on the ceiling |
| Q8 | **No lockline.** The first design used 3D printed lockline and it got weaker over time |
| Q9 | Whole lamp preferably inside **200 x 150 mm** footprint, so it fits on a shelf |
| Q10 | **3D printable** |
| Q11 | Room to **route the LED wires back into the base** |
| Q12 | Cable connections (connectors, terminals) get designed **later**, not now |

Answers from Lars on 2026-11-15, after the first concept:

| # | Answer |
|---|---|
| A1 | "Trifold" means **three-fold rotational symmetry**: three arms 120 degrees apart round the centre |
| A2 | The board just **stands on pegs**. No screws through its holes, so the hole positions do not matter |
| A3 | Printer is a **Bambu Lab P2S** (256 mm cube bed) |
| A4 | Mostly **PLA**, plus **translucent PETG** for over the LEDs |
| A5 | Heatsink is **finned**, with a **hole in the bottom that has no thread** |

## Approach (v1, built in `mechanical/lamp_stand.py`)

- **Tooling.** The model is a parametric Python script run headless by FreeCAD 1.1
  (`freecadcmd`, installed at `/usr/bin`). It writes one STL per part plus a STEP
  assembly. Every dimension is a named constant at the top, so a measurement change is a
  one-line edit. OpenSCAD, CadQuery and build123d are not installed, and adding them
  needs approval (no new dependencies rule).
- **Previews.** FreeCAD's GUI renderer does not work headless, so previews are drawn
  from the tessellated mesh with matplotlib (numpy and matplotlib are installed for
  system python). Lars checks the real thing by opening the STEP in the FreeCAD GUI.
- **Base.** A round cup, 124 mm across and 48 mm tall with the lid. Four corner pegs
  hold the board 12 mm off the ground, each with an L-shaped lip that keeps the board
  in place. There is 31 mm clear above the board. Barrel jack hole under arm 0, two vent
  groups, and three lid screws on bosses placed clear of the board edges and corners.
- **Leafs.** Three flat arms 22 x 6 mm in section, 130 mm from pivot to tip, at 0, 120 and
  240 degrees. Each is hinged on an ear standing up from the lid, 38 mm from the centre,
  and leans in or out along its own radial line.
- **Joints are Hirth (radial serrated) faces, not friction or lockline.** Two toothed
  discs about 20 mm across, clamped by one M3 bolt and a printed knob with a captive nut.
  Teeth give fixed steps (24 teeth = 15 degrees) that cannot creep or wear soft the way
  lockline does. Loosen the knob, reposition, tighten.
- **Height.** Each leaf has a long slot. A carriage keyed into the slot slides along it
  and locks with the same bolt that holds the head, so one knob sets both height and
  head tilt.
- **Head.** A cup the heatsink sits in, with a screw from below into the heatsink's bottom
  hole (A5), and a toothed tab on the side. It tilts in the same plane as its leaf, so each
  spot moves along a line through the middle of the ceiling. That is enough to overlap
  all three or pull them apart. The head touches the heatsink, so print it in PETG.
- **Diffuser.** A translucent PETG cap that slides over the top 8 mm of the fins (A4).
- **Wires.** A clip-in channel along the outer edge of each leaf, the opening narrower
  than the wire, then a 10 mm hole in the lid next to each hinge into the base.

### v1 numbers (from the script, 2026-11-15)

- Every part is a valid single solid. Printing it all takes about 205 cm3 of plastic.
- Light height: heatsink top about 150 to 235 mm above the shelf, depending on slot position.
- Footprint with every head at the top of its slot: 124 x 124 mm upright and 137 x 133 at
  5 degrees outward lean. At 10 degrees it is 156 x 150, just over. **Leaning outward is
  limited to about 8 degrees.** Leaning inward and head tilt are not limited by the footprint.
  With the heads lower in their slots, the arms can lean further out.
- Hardware: 3 x M3x20 and 3 x M3x25 socket heads, 6 x M3 nuts, 3 x M3x8 lid screws,
  3 heatsink screws of unknown size. Details are in `mechanical/README.md`.

## Steps

- [x] Lars confirms the concept and answers the first questions (A1 to A5)
- [x] Script v1 in `mechanical/`: base, lid, leaf, carriage, slider, head, knob, diffuser
- [x] Assembly preview images and a footprint check against 200 x 150
- [ ] Lars prints a test joint (one Hirth pair plus a knob) before the full set
- [ ] Revise from the test print: tooth size, bolt fit, hole tolerances
- [ ] Full print and fit with the real board and heatsinks

## Decisions

- Hirth joints over lockline or plain friction hinges, because lockline lost its grip
  over time (Q8) and a plain friction joint will slowly creep under a heatsink's weight.
- FreeCAD scripting over hand drawing, because the hardware is not measured yet and every
  dimension has to stay editable.
- Lid-mounted hinge ears rather than ears on the walls, because insetting the pivots is what
  lets a leaf tilt outward and still stay inside the 200 x 150 footprint.
- Round base over a box, because three arms 120 degrees apart sit evenly on a circle.
- Board held by corner pegs with locating lips, not screws (A2). It works with any board
  that measures 90 x 70.
- One arm points along the long side of the footprint. Turning it 90 degrees made no real
  difference to the outward lean, because the heads sit to the side of their leaves.
- Heatsink held by a screw in its bottom hole, not a clamp round the fins (A5).
- Knobs hold the bolt head, and the far side of each joint holds a nut in a hex pocket, so
  every joint can be adjusted by hand without tools.
- Generated STL/STEP files are not committed (`mechanical/out/` is ignored). The script is
  the source of truth.

## Open questions

- Which screws are on hand? v1 assumes M3 bolts and nuts.
- Diameter and depth of the heatsink's bottom hole. That decides the screw (self-tapping
  into the aluminium, or tap a thread). `CUP_SCREW_CLEAR` is a placeholder.
- Is 8 degrees of outward lean enough, or is the 200 x 150 footprint the softer limit?
- Should each head also swivel sideways (a second axis), so a spot can leave its line?
- Power jack type and panel hole size. `JACK_HOLE_D` = 8 mm is a placeholder.
- Does the ESP32 devkit's USB port need to be reachable from outside the base?
- Heatsink: is it smooth or finned on the outside, and does it have a screw hole in the
  bottom? A bottom screw would mount it better than a clamp collar.
- How hot do the heatsinks get at the real drive current? PLA softens around 55 to 60 C.
