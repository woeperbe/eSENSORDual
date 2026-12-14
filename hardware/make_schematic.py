"""Draws hardware/schematic.svg of the eSensorDual32: ESP32 + two DS18B20 on one 1-Wire bus (GPIO5)."""
W, H = 980, 720
RED, YEL, BLK, GRY = '#d62f1f', '#c98f00', '#1d1d1f', '#777777'
o = []
a = o.append
a(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" font-family="Helvetica,Arial,sans-serif">')
a('<rect width="100%" height="100%" fill="#ffffff"/>')
a('<style>.t{font-size:15px;fill:#1d1d1f}.s{font-size:12.5px;fill:#555}.b{font-weight:700}.pin{font-size:13px;fill:#1d1d1f;font-weight:600}</style>')
a('<text x="40" y="44" class="t b" font-size="22">eSensorDual32 – schematic</text>')
a('<text x="40" y="68" class="s">ESP32 with two DS18B20 temperature sensors on one 1-Wire bus (GPIO5)</text>')

y3, yd, yg = 150, 270, 390
col = {y3: RED, yd: YEL, yg: BLK}


def wire(d, c, w=2.6, extra=''):
    a(f'<path d="{d}" stroke="{c}" stroke-width="{w}" fill="none" {extra}/>')


def dot(x, y, c):
    a(f'<circle cx="{x}" cy="{y}" r="5" fill="{c}"/>')


def hop(x, y, c):
    """A vertical wire of colour c jumps over the horizontal rail at y (no connection)."""
    a(f'<path d="M{x} {y + 9}V{y - 9}" stroke="#fff" stroke-width="7"/>')
    wire(f'M{x} {y + 9}A9 9 0 0 1 {x} {y - 9}', c)


# ESP32 board
a('<rect x="40" y="100" width="250" height="340" rx="10" fill="#f3f5f7" stroke="#1d1d1f" stroke-width="2.2"/>')
a('<text x="165" y="215" text-anchor="middle" class="t b">ESP32 DevKit</text>')
a('<text x="165" y="236" text-anchor="middle" class="s">ESP32-WROOM-32, 4 MB flash</text>')
a('<text x="165" y="300" text-anchor="middle" class="s">Power: USB 5 V</text>')
a('<text x="165" y="318" text-anchor="middle" class="s">(on-board 3.3 V regulator)</text>')
a('<rect x="22" y="290" width="20" height="40" rx="3" fill="#d9dde2" stroke="#1d1d1f" stroke-width="2"/>')
a('<text x="14" y="310" text-anchor="middle" class="s" transform="rotate(-90 14 310)">USB</text>')
for y, lbl in ((y3, '3V3'), (yd, 'GPIO5'), (yg, 'GND')):
    a(f'<text x="278" y="{y + 5}" text-anchor="end" class="pin">{lbl}</text>')
    a(f'<circle cx="290" cy="{y}" r="4" fill="{BLK}"/>')

xs = [600, 810]
sp = 40									# pin spacing of a sensor
wire(f'M290 {y3}H{xs[-1] - sp}', RED)
wire(f'M290 {yd}H{xs[-1]}', YEL)
wire(f'M290 {yg}H{xs[-1] + sp}', BLK)
a(f'<text x="300" y="{y3 - 10}" class="s" fill="{RED}">+3.3 V</text>')
a(f'<text x="300" y="{yd - 10}" class="s">DQ (1-Wire data)</text>')
a(f'<text x="300" y="{yg - 10}" class="s">GND</text>')

# R1 pull-up
xr = 410
dot(xr, y3, RED)
dot(xr, yd, YEL)
wire(f'M{xr} {y3}V178l10 6-20 12 20 12-20 12 20 12-20 12 10 6V{yd}', BLK, 2.2)
a(f'<text x="{xr + 18}" y="208" class="t b">R1</text><text x="{xr + 18}" y="227" class="t">4.7 kΩ</text>'
  f'<text x="{xr + 18}" y="244" class="s">pull-up</text>')

# C1 optional decoupling, near the sensors
xc = 500
dot(xc, y3, RED)
dot(xc, yg, BLK)
wire(f'M{xc} {y3}V{yd + 46}M{xc - 14} {yd + 46}H{xc + 14}M{xc - 14} {yd + 56}H{xc + 14}M{xc} {yd + 56}V{yg}', GRY, 2,
     'stroke-dasharray="5 4"')
hop(xc, yd, GRY)
a(f'<text x="{xc - 22}" y="{yd + 48}" text-anchor="end" class="s">C1 100 nF</text>'
  f'<text x="{xc - 22}" y="{yd + 66}" text-anchor="end" class="s">(optional)</text>')

# sensors
by = 450
for i, x in enumerate(xs):
    a(f'<rect x="{x - 70}" y="{by}" width="140" height="70" rx="8" fill="#eef4fb" stroke="#1d1d1f" stroke-width="2.2"/>')
    a(f'<text x="{x}" y="{by + 32}" text-anchor="middle" class="t b">DS18B20</text>')
    a(f'<text x="{x}" y="{by + 52}" text-anchor="middle" class="s">U{i + 1}</text>')
    a(f'<text x="{x}" y="{by + 95}" text-anchor="middle" class="t b">Sensor {i}</text>')
    for dx, y, c, lbl in ((-sp, y3, RED, 'VDD'), (0, yd, YEL, 'DQ'), (sp, yg, BLK, 'GND')):
        wire(f'M{x + dx} {by}V{y}', c)
        dot(x + dx, y, c)
        a(f'<text x="{x + dx}" y="{by + 14}" text-anchor="middle" class="s" font-size="10.5">{lbl}</text>')
    hop(x - sp, yd, RED)
    hop(x - sp, yg, RED)
    hop(x, yg, YEL)

notes = ['Both sensors share the same three wires (in parallel), normal power (not parasite power).',
         'Waterproof probes: red = VDD, yellow (or white) = DQ, black = GND.',
         'The firmware finds both sensors by their 1-Wire address and reads them at 12-bit resolution.',
         'Which probe is Sensor 0 and which is Sensor 1: "Swap sensors" in Setup.',
         'Long cables (more than about 5 m): use 2.2 kΩ for R1.']
a('<text x="40" y="600" class="t b">Notes</text>')
for k, n in enumerate(notes):
    a(f'<text x="40" y="{623 + k * 20}" class="s">• {n}</text>')
a('</svg>')
open('schematic.svg', 'w').write('\n'.join(o) + '\n')
