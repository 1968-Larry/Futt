"""HUB75 320x160 display back box - parametric model.
Coordinates: module outline x 0..320 (x=0 button side, x=320 contact side), y 0..160 (y up),
z = 0 at gasket plane, z = 50 at the back of the box.
"""
import math
from csg import *
import meshout

# ---------------- parameters (mm) ----------------
MW, MH = 320.0, 160.0
BW, BH = 318.0, 158.0
D = 50.0
T_FLANGE = 5.0
T_WALL = 3.0
T_BACK = 3.0
RIM = 19.1
BODY_INSET = RIM - T_WALL
INS_EDGE = 11.0            # long-side rows (top/bottom), centre from module edge
INS_EDGE_SHORT = 11.0      # short-side holes, centre from module edge (cc 298)
INS_LONG = [37.75, 128.5, MW-128.5, MW-37.75]  # cc 90.75 / 63 / 90.75
INS_SHORT = [37.75, MH-37.75]                   # cc 84.5
SCREW_D = 4.0              # M3 with play
CBORE_D = 7.5
PILLAR_D = 16.0
CORNER = 20.0
ZC = (T_FLANGE + D - T_BACK) / 2

# contact side recess: wall moved this much further in (0 = same as other sides)
CONTACT_EXTRA = 10.0
LEDGE_Z0 = 2.0             # underside of the ledge that closes the deeper recess towards the module

# pole bracket mounting (bracket bolted to back, M5 + nut inside)
MOUNT_X = [MW/2-55, MW/2+55]
MOUNT_Y = [MH/2-40, MH/2+40]
BOSS_D = 14.0
BOSS_H = 6.0
M5_D = 5.6
NUT_AF = 8.3
NUT_DEPTH = 4.5
# DC-DC converter WG-1224S0505 (64 x 57 mm, ears 54 mm c/c), button side
DCDC_X = [61.0, 115.0]
DCDC_Y = MH/2
DCDC_BOSS_D = 12.0
DCDC_BOSS_H = 8.0
DCDC_PILOT = 3.5
DCDC_RIB_W = 12.0
DCDC_EDGE = [56.0, 120.0]
DCDC_LEN = 57.0
# PCB 130 x 92 (no holes), 4 posts + 2 clamp bars
PCB_W, PCB_H, PCB_T = 130.0, 92.0, 1.6
PCB_X0 = 128.0
PCB_Y0 = 48.0
PCB_LIFT = 15.0
PCB_CL = 0.5
POST_X = [150.0, 240.0]
POST_WX = 10.0
LEDGE = 3.0
POST_OUT = 6.0
CLAMP_PRESS = 0.2
M3_PILOT = 2.6
# LoRa antenna SMA bulkhead in the top wall
SMA_X = 176.0
SMA_Z = 26.0
SMA_D = 6.5

SP13_D, SP13_FLAT = 13.0, 11.8
SP13_Y = [35.0, 58.0]               # 23 mm c/c (nut 19.8 over corners)
BANANA_D = 5.0
BANANA_Y = [74.0, 89.0, 104.0]       # 15 mm c/c, clear of the display screw at y=122.25
BANANA_DZ = 17.0
BUTTON_D = 16.0
BUTTON_Y = [50.0, 80.0, 110.0]

bx0, bx1 = (MW-BW)/2, (MW+BW)/2
by0, by1 = (MH-BH)/2, (MH+BH)/2


def build():
    E = CONTACT_EXTRA
    flange = box(bx0, bx1, by0, by1, 0, T_FLANGE)
    body = box(BODY_INSET, MW-BODY_INSET-E, BODY_INSET, by1, T_FLANGE-1, D)
    back_lip = box(bx0, bx1, by0, by1, D-T_BACK, D)
    top_wall = box(bx0, bx1, by1-T_WALL, by1, 0, D)
    corners = group([box(bx0, bx0+CORNER, by0, by0+CORNER, 0, D), box(bx1-CORNER, bx1, by0, by0+CORNER, 0, D),
                     box(bx0, bx0+CORNER, by1-CORNER, by1, 0, D), box(bx1-CORNER, bx1, by1-CORNER, by1, 0, D)])
    A = flange + body + back_lip + top_wall + corners
    cav1 = box(RIM, MW-RIM-E, RIM, MH-RIM, -1, D-T_BACK)
    if E > 0:   # keep the old opening over the module below the ledge
        cav1 = cav1 + box(MW-RIM-E-1, MW-RIM, RIM, MH-RIM, -1, LEDGE_Z0)
    cav2 = box(RIM, MW-RIM-E, RIM, by1-T_WALL, T_FLANGE, D-T_BACK)
    S = A - (cav1 + cav2)

    S = S + group([cyl_z(x, y, BOSS_D/2, D-T_BACK-BOSS_H, D-1, 40) for x in MOUNT_X for y in MOUNT_Y])
    S = S + group([cyl_z(x, DCDC_Y, DCDC_BOSS_D/2, D-T_BACK-DCDC_BOSS_H, D-1, 36) for x in DCDC_X])
    # PCB posts
    zl = D - T_BACK - PCB_LIFT
    ztop = zl - PCB_T + CLAMP_PRESS
    posts = []
    for x in POST_X:
        for edge, sgn in ((PCB_Y0, -1), (PCB_Y0 + PCB_H, 1)):
            yin = edge - sgn*LEDGE
            yout = edge + sgn*(PCB_CL + POST_OUT)
            ye = edge + sgn*PCB_CL
            posts.append(box(x-POST_WX/2, x+POST_WX/2, min(yin, yout), max(yin, yout), zl, D-1))
            posts.append(box(x-POST_WX/2, x+POST_WX/2, min(ye, yout), max(ye, yout), ztop, zl+0.5))
    S = S + group(posts[0::2])
    S = S + group(posts[1::2])
    # support ribs under the converter's flanges
    S = S + group([box(DCDC_EDGE[0], DCDC_EDGE[0]+DCDC_RIB_W, DCDC_Y-DCDC_LEN/2, DCDC_Y+DCDC_LEN/2, D-T_BACK-DCDC_BOSS_H, D-1),
                   box(DCDC_EDGE[1]-DCDC_RIB_W, DCDC_EDGE[1], DCDC_Y-DCDC_LEN/2, DCDC_Y+DCDC_LEN/2, D-T_BACK-DCDC_BOSS_H, D-1)])
    ytop = MH - INS_EDGE
    S = S + group([cyl_z(x, ytop, PILLAR_D/2, 2, D-1, 40) for x in INS_LONG])
    if E > 0:   # tie the top-right pillar to the moved wall (no thin slit between them)
        S = S + box(INS_LONG[-1], MW-RIM-E+0.5, ytop-PILLAR_D/2+1, by1-T_WALL+0.5, 2, D-1)

    cut, cut2 = [], []
    for x in INS_LONG:
        cut.append(cyl_z(x, INS_EDGE, SCREW_D/2, -1, T_FLANGE+1, 24))
    for y in INS_SHORT:
        cut.append(cyl_z(INS_EDGE_SHORT, y, SCREW_D/2, -1, T_FLANGE+1, 24))
        cut.append(cyl_z(MW-INS_EDGE_SHORT, y, SCREW_D/2, -1, T_FLANGE+1, 24))
    for x in INS_LONG:
        cut.append(cyl_z(x, ytop, SCREW_D/2, -1, T_FLANGE+0.5, 24))
        cut2.append(cyl_z(x, ytop, CBORE_D/2, T_FLANGE, D+1, 36))

    def dhole(cy, cz, x0, x1):
        r = SP13_D/2
        f = SP13_FLAT - r
        a = math.acos(f/r)
        n = 47
        pts = [(f, r*math.sin(a))]
        for i in range(1, n):
            th = a + (2*math.pi - 2*a) * i / n
            pts.append((r*math.cos(th), r*math.sin(th)))
        pts.append((f, -r*math.sin(a)))
        return prism_x([(cy+u, cz+v) for u, v in pts], x0, x1)

    rx0, rx1 = MW - RIM - E - 1, MW - BODY_INSET - E + 1
    for y in SP13_Y:
        cut2.append(dhole(y, ZC, rx0, rx1))
    for y in BANANA_Y:
        for dz in (-BANANA_DZ/2, BANANA_DZ/2):
            cut2.append(cyl_x(y, ZC+dz, BANANA_D/2, rx0, rx1, 32))
    lx0, lx1 = BODY_INSET - 1, RIM + 1
    for y in BUTTON_Y:
        cut2.append(cyl_x(y, ZC, BUTTON_D/2, lx0, lx1, 64))

    yc = by0 + CORNER
    for xw, xo in ((BODY_INSET, bx0 - 1), (MW - BODY_INSET - E, bx1 + 1)):
        run = abs(xo - xw)
        cut.append(prism_z([(xw, yc + 1), (xw, yc), (xo, yc - run), (xo, yc + 1)], T_FLANGE, D - T_BACK))

    for x in POST_X:
        for edge, sgn in ((PCB_Y0, -1), (PCB_Y0 + PCB_H, 1)):
            ys = edge + sgn*(PCB_CL + POST_OUT/2)
            cut.append(cyl_z(x, ys, M3_PILOT/2, D-T_BACK-PCB_LIFT-PCB_T-1, D-T_BACK-PCB_LIFT+10, 16))
    for x in DCDC_X:
        cut.append(cyl_z(x, DCDC_Y, DCDC_PILOT/2, D-T_BACK-DCDC_BOSS_H-1, D-T_BACK+1, 20))
    for x in MOUNT_X:
        for y in MOUNT_Y:
            cut.append(cyl_z(x, y, M5_D/2, D-T_BACK-BOSS_H-1, D+1, 24))
            rc = NUT_AF/math.sqrt(3)
            hexp = [(x + rc*math.cos(k*math.pi/3), y + rc*math.sin(k*math.pi/3)) for k in range(6)]
            cut2.append(prism_z(hexp, D-T_BACK-BOSS_H-1, D-T_BACK-BOSS_H+NUT_DEPTH))
    S = S - group(cut)
    S = S - group(cut2)
    n = 32
    sma = extrude([(SMA_X + SMA_D/2*math.cos(2*math.pi*i/n), by1 - T_WALL - 1, SMA_Z + SMA_D/2*math.sin(2*math.pi*i/n)) for i in range(n)], (0, T_WALL + 2, 0))
    S = S - sma
    return S


def export(S, name):
    V, F = meshout.polys_to_mesh(S.polys)
    F = meshout.fix_tjunctions(V, F)
    V, T = meshout.triangulate(V, F)
    bad, vol, degen = meshout.check(V, T)
    print(name, "tris", len(T), "bad", bad, "vol cm3", round(vol/1000, 1))
    return V, T


if __name__ == "__main__":
    import numpy as np
    V, T = export(build(), "full")
    np.save("full_V.npy", V); np.save("full_T.npy", T)
    meshout.write_stl("hub75-box-one-piece.stl", V, T)
    meshout.write_3mf("hub75-box-one-piece.3mf", V, T)
