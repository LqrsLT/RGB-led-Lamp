P   = 26          # hole pitch
X0, Y0 = 95, 170  # centre of col 1, row 1
COLS, ROWS = 24, 18

def cx(c): return X0 + (c - 1) * P
def cy(r): return Y0 + (r - 1) * P

BOARD = (62, 128, 660, 520)          # x, y, w, h
# Outputs, not colours. Which star ends up on which is a Kconfig setting,
# decided once the lamp is lit. The greys keep the drawing from implying one.
LANES = [("A", 4,  "GPIO 12", "#7f8c8d"),
         ("B", 10, "GPIO 13", "#7f8c8d"),
         ("C", 16, "GPIO 14", "#7f8c8d")]
ESP_COL = {"A": 22, "B": 23, "C": 24}
ROUTE_Y = {"A": 469, "B": 495, "C": 521}

o = []
a = o.append

a('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1190 900" width="1190" height="900">')
a('''<!--
  RGB LED Lamp - perfboard layout, 2026-09-09
  ===========================================
  Board: 24 columns x 18 rows of isolated pads (7 x 9 cm double sided).
  Grid maths:  x = 95 + (col-1)*26     y = 170 + (row-1)*26
  Change X0/Y0/P in gen_perf.py and regenerate if your board differs.

  ORANGE  = bare wire link on the component side.
  BLUE    = insulated wire on the solder side.
  A wire is soldered at its TWO END DOTS ONLY. Holes it passes over
  stay empty - that is why the long runs are drawn between hole columns.
-->''')
a('''<style>
  .t     { font-family:'DejaVu Sans',Arial,sans-serif; }
  .title { font-size:25px; font-weight:700; fill:#1a1a1a; }
  .sub   { font-size:13.5px; fill:#555; }
  .head  { font-size:14px; font-weight:700; fill:#1a1a1a; }
  .lbl   { font-size:12px; fill:#1a1a1a; }
  .note  { font-size:12px; fill:#444; }
  .warn  { font-size:12px; fill:#b03a2e; font-weight:600; }
  .onbrd { font-size:11px; fill:#eafaf1; }
  .onbrdb{ font-size:11.5px; font-weight:700; fill:#ffffff; }
  .coord { font-size:9.5px; fill:#8fd3ae; }
  .link  { stroke:#e67e22; stroke-width:3.4; fill:none;
           stroke-linecap:round; stroke-linejoin:round; }
  .bus   { stroke:#e67e22; stroke-width:5.5; fill:none; stroke-linecap:round; }
  .uwire { stroke:#5dade2; stroke-width:3.2; fill:none; stroke-dasharray:9 5;
           stroke-linecap:round; stroke-linejoin:round; }
  .sold  { fill:#e67e22; }
  .soldu { fill:#5dade2; }
  .panel { fill:#fafafa; stroke:#bbb; stroke-width:1.5; }
</style>''')
a('<rect x="0" y="0" width="1190" height="900" fill="#ffffff"/>')
a('<text class="t title" x="40" y="46">RGB LED Lamp — perfboard layout</text>')
a('<text class="t sub"   x="40" y="70">24 × 18 pad board. Three PT4115 channels, ESP32-S3 on USB. '
  'The 100 µF goes on each module, not here.</text>')

# board
x, y, w, h = BOARD
a(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="#14683f" stroke="#0d4b2d" stroke-width="2"/>')
for c in (1, COLS):
    for r in (1, ROWS):
        a(f'<circle cx="{cx(c)}" cy="{cy(r)}" r="0"/>')

# holes
for r in range(1, ROWS + 1):
    for c in range(1, COLS + 1):
        a(f'<circle cx="{cx(c)}" cy="{cy(r)}" r="5.6" fill="#dfe6e9" stroke="#7f8c8d" stroke-width="1"/>'
          f'<circle cx="{cx(c)}" cy="{cy(r)}" r="2.1" fill="#14683f"/>')

# coordinate ruler
for c in range(1, COLS + 1):
    a(f'<text class="t coord" x="{cx(c)}" y="{Y0-14}" text-anchor="middle">{c}</text>')
for r in range(1, ROWS + 1):
    a(f'<text class="t coord" x="{X0-17}" y="{cy(r)+4}" text-anchor="middle">{r}</text>')

# ---- buses ----
a(f'<line class="bus" x1="{cx(1)}" y1="{cy(1)}" x2="{cx(COLS)}" y2="{cy(1)}"/>')
a(f'<line class="bus" x1="{cx(1)}" y1="{cy(ROWS)}" x2="{cx(COLS)}" y2="{cy(ROWS)}"/>')
a(f'<text class="t onbrdb" x="{cx(COLS)+10}" y="{cy(1)+4}">+12 V</text>')
a(f'<text class="t onbrdb" x="{cx(COLS)+10}" y="{cy(ROWS)+4}">GND</text>')

def dot(px, py, cls="sold"):
    a(f'<circle class="{cls}" cx="{px}" cy="{py}" r="5"/>')

def link(pts):
    a('<polyline class="link" points="' + ' '.join(f'{p[0]},{p[1]}' for p in pts) + '"/>')
    dot(*pts[0]); dot(*pts[-1])

def uwire(pts):
    a('<polyline class="uwire" points="' + ' '.join(f'{p[0]},{p[1]}' for p in pts) + '"/>')
    dot(*pts[0], "soldu"); dot(*pts[-1], "soldu")

def resistor(col, label):
    px = cx(col); top = cy(6); bot = cy(10); mid = (top + bot) / 2
    a(f'<line class="link" x1="{px}" y1="{top}" x2="{px}" y2="{mid-24}"/>')
    a(f'<line class="link" x1="{px}" y1="{mid+24}" x2="{px}" y2="{bot}"/>')
    a(f'<rect x="{px-9}" y="{mid-24}" width="18" height="48" rx="3" '
      f'fill="#f3e2c7" stroke="#8d6e3a" stroke-width="1.8"/>')
    dot(px, top); dot(px, bot)
    a(f'<text class="t onbrd" x="{px+14}" y="{mid+4}">{label}</text>')

# ---- 12 V input ----
a(f'<rect x="{cx(1)-15}" y="{cy(4)-16}" width="30" height="{cy(6)-cy(4)+32}" rx="4" '
  f'fill="#2c3e50" stroke="#ecf0f1" stroke-width="1.6"/>')
a(f'<text class="t onbrd" x="{cx(1)-22}" y="{cy(5)+4}" text-anchor="end" '
  f'transform="rotate(-90 {cx(1)-22} {cy(5)+4})">12 V IN</text>')
link([(cx(1), cy(4)), (cx(1), cy(1))])
uwire([(cx(1), cy(6)), (cx(1)-13, cy(6)), (cx(1)-13, cy(ROWS)), (cx(1), cy(ROWS))])

# ---- lanes ----
for name, c, gpio, colr in LANES:
    vin, gnd, dim, rs = c, c + 1, c + 2, c + 3
    a(f'<rect x="{cx(vin)-15}" y="{cy(4)-40}" width="{cx(rs)-cx(vin)+30}" height="30" rx="4" '
      f'fill="{colr}" opacity="0.9"/>')
    a(f'<text class="t onbrdb" x="{(cx(vin)+cx(rs))/2}" y="{cy(4)-20}" text-anchor="middle">'
      f'{name} — PT4115</text>')
    for col, tag in ((vin, "V+"), (gnd, "V−"), (dim, "DIM")):
        a(f'<text class="t onbrd" x="{cx(col)}" y="{cy(4)+22}" text-anchor="middle">{tag}</text>')
    link([(cx(vin), cy(4)), (cx(vin), cy(1))])
    uwire([(cx(gnd), cy(4)), (cx(gnd)-13, cy(4)), (cx(gnd)-13, cy(ROWS)), (cx(gnd), cy(ROWS))])
    link([(cx(dim), cy(4)), (cx(dim), cy(6))])
    uwire([(cx(dim), cy(10)), (cx(dim)+13, cy(10)), (cx(dim)+13, cy(ROWS)), (cx(dim), cy(ROWS))])
    link([(cx(dim), cy(4)), (cx(rs), cy(4))])
    link([(cx(rs), cy(4)), (cx(rs), cy(6))])
    resistor(dim, "10 k")
    resistor(rs, "220 Ω")
    ry = ROUTE_Y[name]; ec = ESP_COL[name]
    uwire([(cx(rs), cy(10)), (cx(rs), ry), (cx(ec), ry), (cx(ec), cy(16))])

# ---- ESP header ----
a(f'<rect x="{cx(21)-15}" y="{cy(16)-15}" width="{cx(24)-cx(21)+30}" height="30" rx="4" '
  f'fill="#2c3e50" stroke="#ecf0f1" stroke-width="1.6"/>')
for col, tag in ((21, "G"), (22, "12"), (23, "13"), (24, "14")):
    a(f'<text class="t onbrdb" x="{cx(col)}" y="{cy(16)+4}" text-anchor="middle">{tag}</text>')
a(f'<text class="t onbrd" x="{cx(21)-20}" y="{cy(16)+4}" text-anchor="end">to ESP32</text>')
link([(cx(21), cy(16)), (cx(21), cy(ROWS))])

# ---- side panel ----
PX = 750
a(f'<rect class="panel" x="{PX}" y="128" width="400" height="742" rx="6"/>')
ty = 158
def line(txt, cls="note", dy=19, indent=0):
    global ty
    a(f'<text class="t {cls}" x="{PX+18+indent}" y="{ty}">{txt}</text>')
    ty += dy

line("Legend", "head", 24)
a(f'<line class="bus" x1="{PX+20}" y1="{ty-5}" x2="{PX+56}" y2="{ty-5}"/>')
line("bare wire, component side", "note", 22, 52)
a(f'<line class="uwire" x1="{PX+20}" y1="{ty-5}" x2="{PX+56}" y2="{ty-5}"/>')
line("insulated wire, solder side", "note", 26, 52)
line("A wire is soldered at its two end dots only.", "note")
line("Holes it passes over stay empty.", "note", 28)

line("On each PT4115 module, before fitting", "head", 24)
line("1.  Solder 100 µF across VIN and GND, in the", "note")
line("empty footprint. This is the critical part.", "note", 19, 22)
line("2.  Measure the DIM pad to GND with 12 V on:", "note")
line("under 3 V is fine, ~8 V means lift its pull-up.", "note", 19, 22)
line("3.  LED+ and LED− go straight from the module", "note")
line("to the star. They never touch this board.", "note", 19, 22)
line("4.  Any star on any lane. Light each one, then", "note")
line("set the colour map in menuconfig.", "note", 28, 22)

line("Wires from each module to the board", "head", 24)
line("Three per channel, into the labelled pads:", "note", 22)
line("V+   module VIN  →  col 4 / 10 / 16, row 4", "note")
line("V−   module GND  →  col 5 / 11 / 17, row 4", "note")
line("DIM  module DIM  →  col 6 / 12 / 18, row 4", "note", 28)

line("Build order", "head", 24)
line("1.  Both bus wires first, row 1 and row 18.", "note")
line("2.  The 12 V terminal and its two links.", "note")
line("3.  One channel only: resistors, then links.", "note")
line("4.  Power up with no ESP. The DIM pad must", "note")
line("read under 0.3 V. If it does not, stop.", "note", 19, 22)
line("5.  Only then wire the ESP header.", "note")
line("6.  Repeat for the other two channels.", "note", 28)

line("Not on this board", "head", 24)
line("Fuse — use an inline holder in the 12 V lead.", "note")
line("Buck — run the ESP from USB during bring-up.", "note")
line("Bulk 220 µF — optional, add across the buses", "note")
line("at cols 23–24 if you want it.", "note", 26, 22)

line("Grounds meet at one point: the GND bus.", "warn")
line("Do not daisy-chain module to module.", "warn")

a('</svg>')

open(".claude/docs/perfboard.svg", "w").write("\n".join(o))
print("written")
