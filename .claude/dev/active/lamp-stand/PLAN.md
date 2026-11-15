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

## Approach (first concept, not yet confirmed by Lars)

- **Tooling.** The model is a parametric Python script run headless by FreeCAD 1.1
  (`freecadcmd`, installed at `/usr/bin`). It writes one STL per part plus a STEP
  assembly. Every dimension is a named constant at the top, so a measurement change is a
  one-line edit. OpenSCAD, CadQuery and build123d are not installed, and adding them
  needs approval (no new dependencies rule).
- **Previews.** FreeCAD's GUI renderer does not work headless, so previews are drawn
  from the tessellated mesh with matplotlib (numpy and matplotlib are installed for
  system python). Lars checks the real thing by opening the STEP in the FreeCAD GUI.
- **Base.** A box about 106 x 86 mm outside, 100 x 80 inside, so the 90 x 70 board has
  5 mm around it. Four standoffs put the board's underside 12 mm above the ground.
  Inside height gives at least 30 mm above the board top before the lid. Panel hole for a
  DC barrel jack on the back wall, vent slots on the sides. The lid screws onto four
  bosses that sit on the long walls, clear of the board corners.
- **Leafs.** Three flat arms about 22 x 6 mm in section and 120 mm long, hinged on ears
  that stand up from the lid. Left and right leafs swing outward in the left/right plane,
  the back leaf swings backward. Hinge ears are inset from the lid edge so a leaf can
  tilt about 25 degrees outward before it leaves the 200 x 150 footprint.
- **Joints are Hirth (radial serrated) faces, not friction or lockline.** Two toothed
  discs about 20 mm across, clamped by one M3 bolt and a printed knob with a captive nut.
  Teeth give fixed steps (24 teeth = 15 degrees) that cannot creep or wear soft the way
  lockline does. Loosen the knob, reposition, tighten.
- **Height.** Each leaf has a long slot. A carriage keyed into the slot slides along it
  and locks with the same bolt that holds the head, so one knob sets both height and
  head tilt.
- **Head.** A split collar clamps round the heatsink (one M3 screw), with a toothed tab on
  the side. The heatsink can also slide in the collar for fine height. Head tilt is in the
  same plane as its leaf, so each spot moves along a line through the middle of the
  ceiling, which is enough to overlap all three or pull them apart.
- **Wires.** Zip-tie slots along the leaf edges, and a grommet hole in the lid next to
  each hinge ear into the base.

## Steps

- [ ] Lars confirms the concept (especially what "trifold" means to him) and the open questions below
- [ ] Script v1 in `mechanical/`: base, lid, leaf, carriage, head collar, knob
- [ ] Assembly preview images and a footprint check against 200 x 150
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

## Open questions

- What does "trifold" mean here: three arms around the base (current concept), or panels
  hinged along vertical edges like a trifold mirror?
- Perf board mounting holes: where are they (distance from the edges) and what diameter?
  Default assumption is 2.5 mm in from each corner, for M2 or M3.
- Which screws are on hand? Default assumption is M3 bolts and nuts.
- Printer bed size and material (PLA or PETG). PETG is the better choice near warm heatsinks.
- Power jack type and panel hole size. Default is an 8 mm hole, a placeholder.
- Does the ESP32 devkit's USB port need to be reachable from outside the base?
- Heatsink: is it smooth or finned on the outside, and does it have a screw hole in the
  bottom? A bottom screw would mount it better than a clamp collar.
- How hot do the heatsinks get at the real drive current? PLA softens around 55 to 60 C.
