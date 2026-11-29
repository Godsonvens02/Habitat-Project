"""SOS bio-powered bracelet - concept CAD model (Habitat Project, Group 4).

All dimensions in mm. Concept/prototype geometry, not a manufacturing drawing.
Layout of the capsule (48 x 30 x 14 mm):
  left half  : coin supercap (1 F) under a 22 x 24 mm PCB with tact switch + LoRa module
  right half : thermoelectric plate (TEG, 20 x 20 x 3.4) skin side, aluminium fin block on top
Parts: bottom_shell (skin side, strap lugs, TEG window, snap pockets), top_cover (4 snap-fit hooks,
button hole, LED window, fin window), button_cap, led_pipe, teg, heatsink, pcb, lora_module,
supercap, strap.
"""
import cadquery as cq
import math, os

OUT = os.path.join(os.path.dirname(__file__), "out")
os.makedirs(OUT, exist_ok=True)

L, Wd = 48.0, 30.0          # capsule footprint
R_CORNER = 6.0
BOT_H = 3.0                 # bottom shell thickness (skin side)
COV_H = 11.0                # top cover height
WALL = 1.6
TEG_X = 11.0                # TEG centre (x)
TEG_S, TEG_T = 20.0, 3.4
ELEC_X = -12.0              # electronics centre (x)

def rounded_box(l, w, h, r):
    return cq.Workplane("XY").rect(l, w).extrude(h).edges("|Z").fillet(r)

# ---------------------------------------------------------------- bottom shell (skin side)
bottom = rounded_box(L, Wd, BOT_H, R_CORNER).edges("<Z").fillet(1.0)
# TEG window, through: the TEG touches the skin directly
bottom = bottom.cut(cq.Workplane("XY").center(TEG_X, 0).rect(TEG_S + 0.4, TEG_S + 0.4).extrude(BOT_H))
# snap-fit pockets (receive the 4 hooks of the cover), 2 mm deep from the top face
HOOK_XS = (-14.0, 14.0)
for hx in HOOK_XS:
    for sy in (1, -1):
        y = sy * (Wd / 2 - WALL - 0.9)
        pocket = cq.Workplane("XY").workplane(offset=BOT_H - 2.0).center(hx, y).rect(6.4, 1.8).extrude(2.0)
        bottom = bottom.cut(pocket)
# strap lugs at both short ends: a block with a 1.6 mm spring-bar hole along y
for sx in (1, -1):
    lug = (cq.Workplane("XY").center(sx * (L / 2 + 2.0), 0).rect(5.0, 24.0).extrude(BOT_H + 2.0)
           .edges("|Y").fillet(1.2))
    bar_hole = cq.Workplane("XZ").center(sx * (L / 2 + 2.0), (BOT_H + 2.0) / 2).circle(0.8).extrude(15, both=True)
    bottom = bottom.union(lug).cut(bar_hole)

# ---------------------------------------------------------------- top cover
cover_outer = rounded_box(L, Wd, COV_H, R_CORNER).edges(">Z").fillet(2.5)
cover_inner = rounded_box(L - 2 * WALL, Wd - 2 * WALL, COV_H - WALL, R_CORNER - WALL)
cover = cover_outer.cut(cover_inner).translate((0, 0, BOT_H))
top_z = BOT_H + COV_H
# button hole, LED window, fin window
cover = cover.cut(cq.Workplane("XY").workplane(offset=top_z - 3).center(ELEC_X, -3).circle(5.6).extrude(4))
LED_X, LED_Y = -3.5, 8.5
cover = cover.cut(cq.Workplane("XY").workplane(offset=top_z - 3).center(LED_X, LED_Y).circle(1.7).extrude(4))
cover = cover.cut(cq.Workplane("XY").workplane(offset=top_z - 3).center(TEG_X, 0).rect(TEG_S + 0.4, TEG_S + 0.4).extrude(4))
# 4 cantilever snap-fit hooks on the long inner walls, pointing down into the bottom shell pockets
for hx in HOOK_XS:
    for sy in (1, -1):
        y_wall = sy * (Wd / 2 - WALL - 0.6)
        beam = cq.Workplane("XY").workplane(offset=BOT_H - 2.0).center(hx, y_wall).rect(6.0, 1.2).extrude(2.0 + 3.0)
        lip = (cq.Workplane("XY").workplane(offset=BOT_H - 2.0).center(hx, y_wall - sy * 0.6)
               .rect(6.0, 0.6).extrude(0.8))
        cover = cover.union(beam).union(lip)
# small engraved SOS mark next to the button
cover = cover.cut(cq.Workplane("XY").workplane(offset=top_z - 0.4).center(ELEC_X + 0.5, -11.0)
                  .text("SOS", 3.2, 0.6, combine=False, halign="center", valign="center"))

# ---------------------------------------------------------------- internal parts
teg = (cq.Workplane("XY").center(TEG_X, 0).rect(TEG_S, TEG_S).extrude(TEG_T)
       .edges("|Z").fillet(0.4))
heatsink_base = cq.Workplane("XY").workplane(offset=TEG_T).center(TEG_X, 0).rect(TEG_S, TEG_S).extrude(top_z - TEG_T - 0.2)
fins = cq.Workplane("XY")
FIN_N, FIN_T, FIN_H = 5, 1.4, 4.0
for i in range(FIN_N):
    x = TEG_X - TEG_S / 2 + FIN_T / 2 + i * (TEG_S - FIN_T) / (FIN_N - 1)
    fins = fins.union(cq.Workplane("XY").workplane(offset=top_z - 0.2).center(x, 0).rect(FIN_T, TEG_S).extrude(FIN_H)
                      .edges(">Z").fillet(0.6))
heatsink = heatsink_base.union(fins)

supercap = cq.Workplane("XY").workplane(offset=BOT_H).center(ELEC_X, 0).circle(6.75).extrude(5.5)
pcb_z = BOT_H + 5.8
pcb = cq.Workplane("XY").workplane(offset=pcb_z).center(ELEC_X, 0).rect(22, 24).extrude(1.2).edges("|Z").fillet(1.0)
lora = cq.Workplane("XY").workplane(offset=pcb_z + 1.2).center(ELEC_X - 2.0, 7.0).rect(13, 9.0).extrude(2.4)
switch = cq.Workplane("XY").workplane(offset=pcb_z + 1.2).center(ELEC_X, -3).rect(6, 6).extrude(3.2)
button_cap = (cq.Workplane("XY").workplane(offset=pcb_z + 1.2 + 3.2).center(ELEC_X, -3).circle(5.2)
              .extrude(top_z + 1.0 - (pcb_z + 1.2 + 3.2)).faces(">Z").edges().fillet(1.0))
led_pipe = cq.Workplane("XY").workplane(offset=pcb_z + 1.2).center(LED_X, LED_Y).circle(1.5).extrude(top_z + 0.3 - (pcb_z + 1.2))

# ---------------------------------------------------------------- strap (wraps around the wrist)
# circle through both spring bars (x = +/-26, z = 2.5) and 55 mm below the capsule (wrist depth)
STRAP_W, STRAP_T = 22.0, 2.4
LUG_X, LUG_Z, DEPTH = L / 2 + 2.0, (BOT_H + 2.0) / 2, 55.0
RC = (LUG_X ** 2 + (LUG_Z + DEPTH) ** 2) / (2 * (LUG_Z + DEPTH))
cz = -DEPTH + RC
outer = cq.Workplane("XZ").center(0, cz).circle(RC + STRAP_T / 2).extrude(STRAP_W / 2, both=True)
inner = cq.Workplane("XZ").center(0, cz).circle(RC - STRAP_T / 2).extrude(STRAP_W / 2 + 1, both=True)
ring = outer.cut(inner)
ang = math.atan2(LUG_X, LUG_Z - cz)          # angle of the spring bars from the top of the circle
far = RC + 20
wedge_pts = [(0, cz), (far * math.sin(ang), cz + far * math.cos(ang)), (0, cz + far * 1.5),
             (-far * math.sin(ang), cz + far * math.cos(ang))]
strap = ring.cut(cq.Workplane("XZ").polyline(wedge_pts).close().extrude(20, both=True))

parts = {
    "bottom_shell": (bottom, (0.20, 0.22, 0.25)),
    "top_cover": (cover, (0.93, 0.93, 0.91)),
    "button_cap": (button_cap, (0.91, 0.57, 0.18)),
    "led_pipe": (led_pipe, (0.20, 0.70, 0.35)),
    "teg_plate": (teg, (0.85, 0.45, 0.35)),
    "heatsink": (heatsink, (0.72, 0.75, 0.78)),
    "supercap_1F": (supercap, (0.35, 0.50, 0.75)),
    "pcb": (pcb, (0.18, 0.50, 0.30)),
    "lora_module": (lora, (0.75, 0.75, 0.75)),
    "tact_switch": (switch, (0.15, 0.15, 0.15)),
    "strap_hemp": (strap, (0.55, 0.42, 0.24)),
}

if __name__ == "__main__":
    os.makedirs(os.path.join(OUT, "mesh"), exist_ok=True)
    assy = cq.Assembly(name="sos_bracelet")
    for name, (wp, col) in parts.items():
        assy.add(wp, name=name, color=cq.Color(*col))
    assy.save(os.path.join(OUT, "SOS_bracelet_assembly.step"))
    for name in ("bottom_shell", "top_cover", "button_cap"):
        cq.exporters.export(parts[name][0], os.path.join(OUT, f"{name}.stl"), tolerance=0.02, angularTolerance=0.15)
        cq.exporters.export(parts[name][0], os.path.join(OUT, f"{name}.step"))
    for name, (wp, col) in parts.items():
        cq.exporters.export(wp, os.path.join(OUT, "mesh", f"{name}.stl"), tolerance=0.02, angularTolerance=0.15)
    print("ok")
