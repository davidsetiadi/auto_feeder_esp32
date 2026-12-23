"""Generate docs/wiring.svg - diagram wiring Auto Feeder bergaya breadboard (Fritzing-like).
Jalankan: python docs/make_wiring.py
"""
import os

W, H = 1600, 1180
BG = "#f7f8fa"
out = []
wires = []


def add(s):
    out.append(s)


def text(x, y, s, size=14, fill="#1d2530", anchor="start", weight=400, family="Segoe UI, Roboto, Arial, sans-serif", extra=""):
    add(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" font-weight="{weight}" font-family="{family}" {extra}>{s}</text>')


MONO = "Consolas, 'DejaVu Sans Mono', monospace"


def header_pin(x, y):
    add(f'<rect x="{x-5}" y="{y-5}" width="10" height="10" rx="1.5" fill="#222"/>')
    add(f'<rect x="{x-2.5}" y="{y-2.5}" width="5" height="5" fill="#d9b34a"/>')


def wire(pts, color, width=4.5):
    wires.append((pts, color, width))


def path_d(pts, r=12):
    d = f"M{pts[0][0]},{pts[0][1]}"
    for i in range(1, len(pts) - 1):
        (x0, y0), (x1, y1), (x2, y2) = pts[i - 1], pts[i], pts[i + 1]

        def toward(ax, ay, bx, by, dist):
            L = max(((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5, 1e-6)
            dd = min(dist, L / 2)
            return ax + (bx - ax) * dd / L, ay + (by - ay) * dd / L
        p1 = toward(x1, y1, x0, y0, r)
        p2 = toward(x1, y1, x2, y2, r)
        d += f" L{p1[0]:.1f},{p1[1]:.1f} Q{x1},{y1} {p2[0]:.1f},{p2[1]:.1f}"
    d += f" L{pts[-1][0]},{pts[-1][1]}"
    return d


# ---------------- warna kabel ----------------
RED, ORG3, BLK = "#e03b3b", "#f29a2e", "#2b2b2b"
C_SDA, C_SCL = "#2f80ed", "#27ae60"
C_CLK, C_DIO = "#9b51e0", "#d6489b"
C_TRIG, C_ECHO = "#16a5a5", "#c79a00"
C_SERVO, C_BUZ = "#ff7a1a", "#8d6e63"
C_BTN = "#8bc34a"

add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">')
add(f'<rect width="{W}" height="{H}" fill="{BG}"/>')
text(40, 52, "Auto Feeder · Wiring ESP32-C3 SuperMini", 28, weight=700)
text(40, 80, "github.com/davidsetiadi/auto_feeder_esp32  ·  semua GND disatukan  ·  ECHO lewat pembagi tegangan 1k/2k", 15, "#5b6572")

# ---------------- legenda ----------------
lx, ly = 1250, 30
add(f'<rect x="{lx}" y="{ly}" width="310" height="92" rx="10" fill="#fff" stroke="#dde1e6"/>')
leg = [(RED, "5V"), (ORG3, "3V3"), (BLK, "GND"), (C_SDA, "SDA"), (C_SCL, "SCL"), (C_CLK, "CLK"), (C_DIO, "DIO"),
       (C_TRIG, "TRIG"), (C_ECHO, "ECHO"), (C_SERVO, "Servo"), (C_BUZ, "Buzzer"), (C_BTN, "Tombol")]
for i, (c, n) in enumerate(leg):
    cx, cy = lx + 16 + (i % 4) * 74, ly + 22 + (i // 4) * 26
    add(f'<line x1="{cx}" y1="{cy}" x2="{cx+22}" y2="{cy}" stroke="{c}" stroke-width="5" stroke-linecap="round"/>')
    text(cx + 28, cy + 5, n, 13)

# ---------------- rel daya (power strip breadboard) ----------------
add('<rect x="40" y="1030" width="1520" height="112" rx="10" fill="#f1efe8" stroke="#d8d3c4"/>')
RAIL = {"5V": 1058, "3V3": 1087, "GND": 1116}
for name, y, c in (("5V", 1058, RED), ("3V3", 1087, ORG3), ("GND", 1116, "#2d5fd3")):
    add(f'<line x1="120" y1="{y}" x2="1540" y2="{y}" stroke="{c}" stroke-width="2" opacity=".55"/>')
    for x in range(132, 1540, 18):
        add(f'<rect x="{x-3}" y="{y-3}" width="6" height="6" rx="1" fill="#b9b3a3"/>')
    text(60, y + 5, name, 14, c, weight=700)
text(1545, 1170, "power rail breadboard", 12, "#8a8f98", anchor="end")


def rail_dot(x, rail):
    y = RAIL[rail]
    add(f'<circle cx="{x}" cy="{y}" r="5" fill="#3a3a3a"/>')


# ---------------- ESP32-C3 SuperMini ----------------
bx, by, bw, bh = 620, 360, 200, 310
LP = ["5V", "GND", "3V3", "4", "3", "2", "1", "0"]
RP = ["5", "6", "7", "8", "9", "10", "20", "21"]
pin_y = [by + 62 + i * 32 for i in range(8)]
PAD_L, PAD_R = bx + 18, bx + bw - 18
P = {}
for i, n in enumerate(LP):
    P["L" + n] = (PAD_L, pin_y[i])
for i, n in enumerate(RP):
    P["R" + n] = (PAD_R, pin_y[i])

text(bx + bw / 2, by - 50, "ESP32-C3 SuperMini", 17, anchor="middle", weight=700)
# USB-C
add(f'<rect x="{bx+bw/2-40}" y="{by-26}" width="80" height="44" rx="12" fill="#c9cdd3" stroke="#9aa0a8" stroke-width="2"/>')
add(f'<rect x="{bx+bw/2-26}" y="{by-14}" width="52" height="12" rx="6" fill="#4b5058"/>')
# PCB
add(f'<rect x="{bx}" y="{by}" width="{bw}" height="{bh}" rx="12" fill="#14161c" stroke="#05060a" stroke-width="2"/>')
# tombol BOOT / RST
for i, lab in enumerate(("BOOT", "RST")):
    x = bx + 52 + i * 70
    add(f'<rect x="{x}" y="{by+26}" width="26" height="20" rx="3" fill="#c4c8ce"/>')
    add(f'<circle cx="{x+13}" cy="{by+36}" r="6" fill="#2a2d33"/>')
    text(x + 13, by + 58, lab, 9, "#e9e9e9", anchor="middle", family=MONO)
# chip ESP32-C3
cx0, cy0 = bx + 58, by + 120
add(f'<rect x="{cx0}" y="{cy0}" width="84" height="84" rx="4" fill="#2b2e35" stroke="#40444c"/>')
for k in range(7):
    for side in range(4):
        t = cy0 + 10 + k * 11 if side < 2 else cx0 + 10 + k * 11
        if side == 0:
            add(f'<rect x="{cx0-4}" y="{t}" width="4" height="5" fill="#b9bdc3"/>')
        elif side == 1:
            add(f'<rect x="{cx0+84}" y="{t}" width="4" height="5" fill="#b9bdc3"/>')
        elif side == 2:
            add(f'<rect x="{t}" y="{cy0-4}" width="5" height="4" fill="#b9bdc3"/>')
        else:
            add(f'<rect x="{t}" y="{cy0+84}" width="5" height="4" fill="#b9bdc3"/>')
text(cx0 + 42, cy0 + 38, "ESP32-C3", 12, "#d0d3d8", anchor="middle", weight=700, family=MONO)
text(cx0 + 42, cy0 + 55, "FH4", 10, "#9a9ea6", anchor="middle", family=MONO)
# kristal, LDO, LED
add(f'<rect x="{bx+66}" y="{by+222}" width="30" height="18" rx="3" fill="#cfd3d9"/>')
add(f'<rect x="{bx+106}" y="{by+222}" width="26" height="18" rx="2" fill="#26282d"/>')
add(f'<rect x="{bx+80}" y="{by+92}" width="10" height="6" fill="#ff4d4d"/>')
add(f'<rect x="{bx+108}" y="{by+92}" width="10" height="6" fill="#4da3ff"/>')
# antena keramik
add(f'<rect x="{bx+68}" y="{by+262}" width="64" height="20" rx="2" fill="#c98a3a" stroke="#9c6626"/>')
text(bx + 100, by + 297, "antenna", 9, "#8d939b", anchor="middle", family=MONO)
# pad castellated + label silkscreen
USED = {"L5V", "LGND", "L3V3", "L4", "L3", "L1", "R5", "R6", "R7", "R8", "R9", "R10"}
for key, (x, y) in P.items():
    used = key in USED
    add(f'<circle cx="{x}" cy="{y}" r="9" fill="#d9b34a" stroke="{"#ffffff" if used else "#8c7330"}" stroke-width="{2.5 if used else 1}"/>')
    add(f'<circle cx="{x}" cy="{y}" r="4" fill="#14161c"/>')
    lab = key[1:]
    if key[0] == "L":
        text(x + 15, y + 4, lab, 11, "#ffffff", family=MONO, weight=700 if used else 400)
    else:
        text(x - 15, y + 4, lab, 11, "#ffffff", anchor="end", family=MONO, weight=700 if used else 400)

# ---------------- JSN-SR04T ----------------
sx, sy = 160, 470
text(sx, sy - 14, "JSN-SR04T", 16, weight=700)
add(f'<rect x="{sx}" y="{sy}" width="240" height="130" rx="8" fill="#1d3b2a" stroke="#0f2418" stroke-width="2"/>')
add(f'<rect x="{sx+30}" y="{sy+30}" width="60" height="46" rx="3" fill="#25272c"/>')
add(f'<circle cx="{sx+140}" cy="{sy+65}" r="24" fill="#2f2f35" stroke="#888" stroke-width="2"/>')
text(sx + 140, sy + 70, "T", 13, "#bbb", anchor="middle")
add(f'<rect x="{sx+6}" y="{sy+52}" width="18" height="30" rx="3" fill="#f2f2f2"/>')  # konektor probe
SR = {"GND": sy + 25, "ECHO": sy + 50, "TRIG": sy + 75, "5V": sy + 100}
for n, y in SR.items():
    header_pin(sx + 240, y)
    text(sx + 228, y + 4, n, 11, "#ffffff", anchor="end", family=MONO)
# kabel + probe waterproof
add(f'<path d="M{sx+6},{sy+67} C{sx-60},{sy+80} {sx-40},{sy+220} {sx+10},{sy+250}" fill="none" stroke="#111" stroke-width="7" stroke-linecap="round"/>')
add(f'<circle cx="{sx+50}" cy="{sy+262}" r="42" fill="#1a1a1a"/>')
add(f'<circle cx="{sx+50}" cy="{sy+262}" r="30" fill="#9ea4ac" stroke="#d8dbe0" stroke-width="3"/>')
text(sx + 105, sy + 266, "probe waterproof", 12, "#5b6572")
text(sx + 105, sy + 284, "(menghadap ke pakan)", 12, "#5b6572")

# ---------------- resistor ----------------
def resistor(x, y, vertical, bands, label):
    if vertical:
        add(f'<line x1="{x}" y1="{y-34}" x2="{x}" y2="{y+34}" stroke="#9ba1a8" stroke-width="2.5"/>')
        add(f'<rect x="{x-8}" y="{y-20}" width="16" height="40" rx="7" fill="#e7cf9c" stroke="#b79b62"/>')
        for k, c in enumerate(bands):
            add(f'<rect x="{x-8}" y="{y-13+k*8}" width="16" height="4" fill="{c}"/>')
        text(x + 14, y + 4, label, 12, "#3b4350", weight=600)
    else:
        add(f'<line x1="{x-34}" y1="{y}" x2="{x+34}" y2="{y}" stroke="#9ba1a8" stroke-width="2.5"/>')
        add(f'<rect x="{x-20}" y="{y-8}" width="40" height="16" rx="7" fill="#e7cf9c" stroke="#b79b62"/>')
        for k, c in enumerate(bands):
            add(f'<rect x="{x-13+k*8}" y="{y-8}" width="4" height="16" fill="{c}"/>')
        text(x, y - 14, label, 12, "#3b4350", anchor="middle", weight=600)


R1K = ["#7a4a1e", "#111", "#d33", "#c9a227"]
R2K = ["#d33", "#111", "#d33", "#c9a227"]
resistor(470, SR["ECHO"], False, R1K, "1kΩ")
resistor(520, 760, True, R2K, "2kΩ")
add(f'<circle cx="520" cy="{SR["ECHO"]}" r="5" fill="{C_ECHO}"/>')

# ---------------- DC jack 5V ----------------
dx, dy = 150, 880
text(dx, dy - 12, "Adaptor 5V 3A", 15, weight=700)
add(f'<rect x="{dx}" y="{dy}" width="150" height="90" rx="8" fill="#2a4f8f" stroke="#1b3561" stroke-width="2"/>')
add(f'<rect x="{dx+14}" y="{dy+18}" width="60" height="54" rx="6" fill="#151515"/>')
add(f'<circle cx="{dx+44}" cy="{dy+45}" r="12" fill="#333" stroke="#777"/>')
add(f'<circle cx="{dx+44}" cy="{dy+45}" r="4" fill="#ccc"/>')
add(f'<path d="M{dx+14},{dy+45} C{dx-40},{dy+45} {dx-60},{dy+10} {dx-90},{dy+5}" fill="none" stroke="#111" stroke-width="8" stroke-linecap="round"/>')
text(dx + 112, dy + 36, "+", 18, "#fff", anchor="middle", weight=700)
text(dx + 112, dy + 74, "−", 18, "#fff", anchor="middle", weight=700)
header_pin(dx + 130, dy + 30)
header_pin(dx + 130, dy + 68)

# ---------------- Buzzer driver (mini breadboard) ----------------
zx, zy = 1000, 150
text(zx, zy - 12, "Buzzer aktif + S8050", 16, weight=700)
add(f'<rect x="{zx}" y="{zy}" width="300" height="150" rx="8" fill="#ffffff" stroke="#cfd3d9" stroke-width="2"/>')
for gx in range(zx + 14, zx + 300, 16):
    for gy in range(zy + 14, zy + 150, 16):
        add(f'<rect x="{gx-2}" y="{gy-2}" width="4" height="4" fill="#e3e6ea"/>')
resistor(zx + 70, zy + 60, False, R1K, "1kΩ")
# transistor TO-92
tx, ty = zx + 150, zy + 60
add(f'<path d="M{tx-18},{ty-18} h36 v18 a18 18 0 0 1 -36 0 z" fill="#1d1d1d"/>')
text(tx, ty - 2, "S8050", 9, "#ddd", anchor="middle", family=MONO)
for k, lab in enumerate(("E", "B", "C")):
    lx2 = tx - 12 + k * 12
    add(f'<line x1="{lx2}" y1="{ty+16}" x2="{lx2}" y2="{ty+52}" stroke="#9ba1a8" stroke-width="2.5"/>')
    text(lx2, ty + 66, lab, 11, "#3b4350", anchor="middle", family=MONO)
# buzzer
ux, uy = zx + 240, zy + 62
add(f'<circle cx="{ux}" cy="{uy}" r="36" fill="#141414"/>')
add(f'<circle cx="{ux}" cy="{uy}" r="7" fill="#333"/>')
text(ux - 18, uy - 14, "+", 16, "#fff", anchor="middle", weight=700)
# jumper internal: R -> B, C -> buzzer(-), buzzer(+) -> 5V, E -> GND
add(f'<path d="M{zx+104},{zy+60} L{tx-4},{zy+60} L{tx},{ty+40}" fill="none" stroke="{C_BUZ}" stroke-width="3"/>')
add(f'<path d="M{tx+12},{ty+46} L{ux+6},{ty+46} L{ux+6},{uy+34}" fill="none" stroke="#555" stroke-width="3"/>')
BZ_IN = (zx, zy + 60)
BZ_5V = (zx + 300, zy + 100)
BZ_GND = (zx + 300, zy + 128)
add(f'<path d="M{ux-14},{uy+30} L{ux-14},{BZ_5V[1]} L{BZ_5V[0]},{BZ_5V[1]}" fill="none" stroke="{RED}" stroke-width="3"/>')
add(f'<path d="M{tx-12},{ty+52} L{tx-12},{BZ_GND[1]} L{BZ_GND[0]},{BZ_GND[1]}" fill="none" stroke="{BLK}" stroke-width="3"/>')
for p in (BZ_IN, BZ_5V, BZ_GND):
    add(f'<circle cx="{p[0]}" cy="{p[1]}" r="4.5" fill="#555"/>')

# ---------------- TM1637 ----------------
mx, my = 1060, 340
text(mx, my - 12, "TM1637 4 digit", 16, weight=700)
add(f'<rect x="{mx}" y="{my}" width="360" height="140" rx="8" fill="#1c4f9c" stroke="#113266" stroke-width="2"/>')
add(f'<rect x="{mx+60}" y="{my+22}" width="280" height="96" rx="4" fill="#121212"/>')


def seg_digit(x, y, ch, s=1.0):
    segs = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "5": "afgcd", "P": "abefg"}
    on = segs.get(ch, "")
    w, h, t = 36 * s, 60 * s, 7 * s
    geo = {"a": (x + t, y, w - 2 * t, t), "g": (x + t, y + h / 2 - t / 2, w - 2 * t, t), "d": (x + t, y + h - t, w - 2 * t, t),
           "f": (x, y + t, t, h / 2 - t), "b": (x + w - t, y + t, t, h / 2 - t),
           "e": (x, y + h / 2, t, h / 2 - t), "c": (x + w - t, y + h / 2, t, h / 2 - t)}
    for k, (gx, gy, gw, gh) in geo.items():
        col = "#ff3b30" if k in on else "#3a1513"
        add(f'<rect x="{gx:.1f}" y="{gy:.1f}" width="{gw:.1f}" height="{gh:.1f}" rx="2" fill="{col}"/>')


for k, ch in enumerate("P 75"):
    seg_digit(mx + 80 + k * 62, my + 40, ch)
add(f'<circle cx="{mx+191}" cy="{my+58}" r="4" fill="#3a1513"/><circle cx="{mx+191}" cy="{my+82}" r="4" fill="#3a1513"/>')
TM = {"CLK": my + 25, "DIO": my + 55, "VCC": my + 85, "GND": my + 115}
for n, y in TM.items():
    header_pin(mx, y)
    text(mx + 14, y + 4, n, 11, "#ffffff", family=MONO)

# ---------------- DS3231 ----------------
rx_, ry = 1060, 560
text(rx_, ry - 12, "RTC DS3231 (ZS-042)", 16, weight=700)
add(f'<rect x="{rx_}" y="{ry}" width="340" height="170" rx="8" fill="#1f5fa8" stroke="#123e70" stroke-width="2"/>')
add(f'<rect x="{rx_+70}" y="{ry+40}" width="96" height="64" rx="3" fill="#202227"/>')
text(rx_ + 118, ry + 77, "DS3231", 12, "#cfd3d8", anchor="middle", weight=700, family=MONO)
add(f'<rect x="{rx_+80}" y="{ry+118}" width="56" height="30" rx="2" fill="#202227"/>')
text(rx_ + 108, ry + 137, "AT24C32", 9, "#aab", anchor="middle", family=MONO)
add(f'<circle cx="{rx_+260}" cy="{ry+85}" r="58" fill="#c7cbd1" stroke="#8d939b" stroke-width="3"/>')
add(f'<circle cx="{rx_+260}" cy="{ry+85}" r="46" fill="#dfe2e6"/>')
text(rx_ + 260, ry + 82, "CR2032", 13, "#5b6572", anchor="middle", weight=700)
text(rx_ + 260, ry + 100, "+", 16, "#5b6572", anchor="middle")
RT = {"GND": ry + 22, "VCC": ry + 47, "SDA": ry + 72, "SCL": ry + 97, "SQW": ry + 122, "32K": ry + 147}
for n, y in RT.items():
    header_pin(rx_, y)
    text(rx_ + 14, y + 4, n, 11, "#ffffff", family=MONO)

# ---------------- Servo ----------------
vx, vy = 1180, 790
text(vx, vy - 18, "Servo (SG90 / MG996R)", 16, weight=700)
add(f'<rect x="{vx-20}" y="{vy+28}" width="280" height="18" rx="4" fill="#1f4fae"/>')  # telinga
add(f'<rect x="{vx}" y="{vy}" width="240" height="110" rx="10" fill="#2a63cf" stroke="#173d86" stroke-width="2"/>')
add(f'<circle cx="{vx+180}" cy="{vy+38}" r="26" fill="#2556b5" stroke="#173d86"/>')
add(f'<rect x="{vx+120}" y="{vy+28}" width="120" height="20" rx="10" fill="#f4f4f4" stroke="#bbb"/>')
add(f'<circle cx="{vx+180}" cy="{vy+38}" r="7" fill="#cfcfcf" stroke="#999"/>')
text(vx + 60, vy + 82, "SERVO", 14, "#e6ecff", anchor="middle", weight=700)
# kabel servo ke konektor
kx, ky = 1100, 800
for k, c in enumerate(("#ff8c1a", "#e03b3b", "#6b3e22")):
    y = ky + 12 + k * 22
    add(f'<path d="M{kx+24},{y} C{kx+60},{y} {vx-30},{vy+60+k*8} {vx},{vy+60+k*8}" fill="none" stroke="{c}" stroke-width="5"/>')
add(f'<rect x="{kx}" y="{ky}" width="24" height="70" rx="3" fill="#1a1a1a"/>')
SV = {"SIG": ky + 12, "5V": ky + 34, "GND": ky + 56}
for n, y in SV.items():
    add(f'<circle cx="{kx+6}" cy="{y}" r="4" fill="#d9b34a"/>')
text(kx - 6, ky - 8, "S  +  −", 12, "#5b6572", family=MONO)

# kapasitor 1000uF di rel
capx = 1260
add(f'<line x1="{capx-8}" y1="1000" x2="{capx-8}" y2="{RAIL["5V"]}" stroke="#9ba1a8" stroke-width="2.5"/>')
add(f'<line x1="{capx+8}" y1="1000" x2="{capx+8}" y2="{RAIL["GND"]}" stroke="#9ba1a8" stroke-width="2.5"/>')
add(f'<rect x="{capx-20}" y="935" width="40" height="66" rx="8" fill="#22356b"/>')
add(f'<rect x="{capx+6}" y="935" width="10" height="66" fill="#b9c3d9"/>')
text(capx + 28, 960, "1000µF", 13, "#3b4350", weight=600)
text(capx + 28, 977, "dekat servo", 12, "#5b6572")
rail_dot(capx - 8, "5V")
rail_dot(capx + 8, "GND")

# ---------------- Tombol test (push button taktil) ----------------
btx, bty = 720, 800
text(btx, bty - 44, "Tombol test", 15, weight=700, anchor="middle")
for lx3, ly3 in ((btx - 24, bty - 12), (btx + 24, bty - 12), (btx - 24, bty + 12), (btx + 24, bty + 12)):
    add(f'<line x1="{btx}" y1="{ly3}" x2="{lx3}" y2="{ly3}" stroke="#9ba1a8" stroke-width="3"/>')
add(f'<rect x="{btx-22}" y="{bty-22}" width="44" height="44" rx="4" fill="#2b2b2b" stroke="#111"/>')
add(f'<rect x="{btx-18}" y="{bty-18}" width="36" height="36" rx="3" fill="#c9cdd3"/>')
add(f'<circle cx="{btx}" cy="{bty}" r="12" fill="#1e1e1e"/>')
text(btx, bty + 50, "GPIO1 ↔ GND", 12, "#5b6572", anchor="middle", family=MONO)
BTN_A, BTN_B = (btx - 24, bty - 12), (btx + 24, bty + 12)

# ================= KABEL =================
# Daya board
wire([P["L5V"], (600, P["L5V"][1]), (600, RAIL["5V"])], RED)
wire([P["LGND"], (585, P["LGND"][1]), (585, RAIL["GND"])], BLK)
wire([P["L3V3"], (570, P["L3V3"][1]), (570, RAIL["3V3"])], ORG3)
# Adaptor
wire([(dx + 130, dy + 30), (330, dy + 30), (330, RAIL["5V"])], RED)
wire([(dx + 130, dy + 68), (345, dy + 68), (345, RAIL["GND"])], BLK)
# SR04T
wire([P["L4"], (552, P["L4"][1]), (552, SR["ECHO"]), (504, SR["ECHO"])], C_ECHO)
wire([(436, SR["ECHO"]), (sx + 240, SR["ECHO"])], C_ECHO)
wire([(520, SR["ECHO"]), (520, 726)], C_ECHO, 3.5)
wire([(520, 794), (520, RAIL["GND"])], BLK)
wire([P["L3"], (sx + 240, SR["TRIG"])], C_TRIG) if False else wire([P["L3"], (540, P["L3"][1]), (540, SR["TRIG"]), (sx + 240, SR["TRIG"])], C_TRIG)
wire([(sx + 240, SR["GND"]), (422, SR["GND"]), (422, RAIL["GND"])], BLK)
wire([(sx + 240, SR["5V"]), (408, SR["5V"]), (408, RAIL["5V"])], RED)
# Tombol test (GPIO1, pull-up internal)
wire([P["L1"], (610, P["L1"][1]), (610, BTN_A[1]), BTN_A], C_BTN)
wire([BTN_B, (770, BTN_B[1]), (770, RAIL["GND"])], BLK)
# Buzzer (GPIO5)
wire([P["R5"], (870, P["R5"][1]), (870, BZ_IN[1]), BZ_IN], C_BUZ)
wire([BZ_5V, (1500, BZ_5V[1]), (1500, RAIL["5V"])], RED)
wire([BZ_GND, (1528, BZ_GND[1]), (1528, RAIL["GND"])], BLK)
# TM1637
wire([P["R6"], (895, P["R6"][1]), (895, TM["CLK"]), (mx, TM["CLK"])], C_CLK)
wire([P["R7"], (920, P["R7"][1]), (920, TM["DIO"]), (mx, TM["DIO"])], C_DIO)
wire([(mx, TM["VCC"]), (1040, TM["VCC"]), (1040, RAIL["3V3"])], ORG3)
wire([(mx, TM["GND"]), (1025, TM["GND"]), (1025, RAIL["GND"])], BLK)
# DS3231
wire([P["R8"], (990, P["R8"][1]), (990, RT["SDA"]), (rx_, RT["SDA"])], C_SDA)
wire([P["R9"], (965, P["R9"][1]), (965, RT["SCL"]), (rx_, RT["SCL"])], C_SCL)
wire([(rx_, RT["VCC"]), (1010, RT["VCC"]), (1010, RAIL["3V3"])], ORG3)
wire([(rx_, RT["GND"]), (1050, RT["GND"]), (1050, RAIL["GND"])], BLK)
# Servo
wire([P["R10"], (940, P["R10"][1]), (940, SV["SIG"]), (kx + 6, SV["SIG"])], C_SERVO)
wire([(kx + 6, SV["5V"]), (1080, SV["5V"]), (1080, RAIL["5V"])], RED)
wire([(kx + 6, SV["GND"]), (1065, SV["GND"]), (1065, RAIL["GND"])], BLK)

# gambar kabel: halo dulu (efek kabel menyilang), lalu warnanya
for pts, c, w in wires:
    d = path_d(pts)
    add(f'<path d="{d}" fill="none" stroke="{BG}" stroke-width="{w+5}" stroke-linecap="round" stroke-linejoin="round"/>')
    add(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>')
# ujung kabel ke rel
for pts, c, w in wires:
    ex, ey = pts[-1]
    for rn, ry2 in RAIL.items():
        if ey == ry2:
            add(f'<circle cx="{ex}" cy="{ey}" r="5" fill="{c}" stroke="#fff" stroke-width="1.5"/>')
# gambar ulang resistor di atas kabel
resistor(470, SR["ECHO"], False, R1K, "1kΩ")
resistor(520, 760, True, R2K, "2kΩ")
add(f'<circle cx="520" cy="{SR["ECHO"]}" r="5" fill="{C_ECHO}" stroke="#fff" stroke-width="1.5"/>')

# catatan pin
nx, ny = 40, 180
add(f'<rect x="{nx}" y="{ny}" width="420" height="240" rx="10" fill="#fff" stroke="#dde1e6"/>')
text(nx + 16, ny + 30, "Pin ESP32-C3 SuperMini", 15, weight=700)
rows = [("GPIO8 / GPIO9", "SDA / SCL  → DS3231"), ("GPIO6 / GPIO7", "CLK / DIO  → TM1637"), ("GPIO3", "TRIG  → JSN-SR04T"),
        ("GPIO4", "ECHO ← JSN-SR04T (via 1k/2k)"), ("GPIO10", "Signal servo"), ("GPIO5", "Basis S8050 (via 1k) → buzzer"), ("GPIO1", "Tombol test ke GND"),
        ("5V / GND", "dari adaptor 5V 3A"), ("3V3", "VCC DS3231 &amp; TM1637")]
for i, (a, b) in enumerate(rows):
    text(nx + 16, ny + 58 + i * 20, a, 13, "#1d2530", weight=700, family=MONO)
    text(nx + 150, ny + 58 + i * 20, b, 13, "#3b4350")

add("</svg>")

here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "wiring.svg"), "w", encoding="utf-8") as f:
    f.write("\n".join(out))
print("docs/wiring.svg ditulis")
