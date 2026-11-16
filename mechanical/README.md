# Lamp stand (3D printed)

Parametric FreeCAD model of the stand: a round base for the perf board and three arms at
120 degrees, each carrying one LED heatsink. The plan, requirements and open questions
are in `.claude/dev/active/lamp-stand/PLAN.md`.

## Build

From the repo root:

```bash
freecadcmd -c "import runpy; runpy.run_path('mechanical/lamp_stand.py', run_name='__main__')"
```

Takes about 15 s. Writes to `mechanical/out/` (not tracked):

- one STL per part, named with how many to print (`leaf_x3.stl`)
- `assembly.step`, the whole lamp, to open in the FreeCAD GUI
- `assembly_view_only.stl`, the whole lamp as one mesh for viewers like MakerWorld. Not for printing
- `assembly_coloured.3mf`, the whole lamp as a Bambu Studio project on a P2S: one object, every part named and on its own coloured filament. Needs Bambu Studio installed at build time, without it the parts still come out split but uncoloured
- `demo_plate.3mf`, every part for one lamp in print orientation on one P2S plate, each a separate object, plus `demo_plate.png` to check the layout
- `preview.png`, four views with the 200 x 150 footprint drawn in red on the top view

All sizes are constants at the top of `lamp_stand.py`. Change one and rebuild.

## Parts and printing (Bambu P2S)

| Part | Qty | Material | Orientation |
|---|---|---|---|
| base | 1 | PLA | as exported, floor down |
| lid | 1 | PLA | as exported, ears pointing up |
| leaf | 3 | PLA | flat, toothed face up |
| carriage | 3 | PLA | toothed face up, tongue on the plate |
| slider | 3 | PLA | flat face down, tongue up |
| knuckle | 3 | PLA | inner face (nut pocket) down, pan teeth up |
| head | 3 | PETG | on its side, toothed face vertical. It touches the heatsink, PLA softens near 55 C |
| knob | 9 | PLA | bolt-head pocket up |
| diffuser | 3 | translucent PETG | upside down, closed end on the plate |

Use "lay on face" in Bambu Studio to set the orientation.

## Hardware

| Item | Qty | Where |
|---|---|---|
| M3 x 25 socket head | 9 | every joint: hinges, tilt (from behind the slider into the knuckle) and pan (from the head into the knuckle) |
| M3 nut | 9 | pockets in the lid ears and two in each knuckle |
| M3 x 8 screw | 3 | lid to base, self tapping into PLA |

Press each bolt head into its knob, with a drop of CA glue so it cannot spin.

The knuckle's nut pockets are deep, so one bolt length fits every joint. The tilt nut drops
19 mm down the hole in the knuckle's front face, the pan nut 10 mm into its inner face.
Push each one to the bottom with a screwdriver before fitting the bolt. At the hinge the
bolt sticks out about 8 mm past the nut.

## How the joints work

Every joint is a pair of toothed discs (24 teeth, so 15 degree steps) clamped by one bolt.
Loosen the knob, move it, tighten. The teeth hold the angle, so the joint does not creep
or wear soft the way the old lockline did. Each arm has three:

- **hinge**, at the lid, leans the arm in or out
- **tilt**, knob behind the slider. The carriage and slider grip the leaf slot from both
  sides, so this one knob sets the light's height and tips it in the arm's plane
- **pan**, knob on the outer side of the head. Swings the light sideways out of that plane,
  up to 90 degrees away from the leaf. Toward the leaf it hits the leaf after a few degrees

Tilt and pan together let each light point anywhere in the half facing away from its leaf.

The heatsink is glued into its cup, with no screw. The two LED wires run down fin gaps on
opposite sides of the heatsink and leave the cup through the slots in its rim. Line the
gaps up with the slots before gluing.

The leaf has no wire channel. Route the wires down the arm however suits, then into the
base through the hole in the lid next to each hinge.
