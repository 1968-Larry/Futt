"""Pole bracket for a 26 mm pole (snow stake): hump with a D30 blind hole.
The pole goes in from below and stops against the closed top. Bolted to the box back with 4 x M5.
Local coords: x across, y along the pole (up), z out from the box back. Base plate z 0..PLATE.
"""
import math
import numpy as np
from csg import *
import meshout

HOLE_D = 30.0
WALL = 5.0
PLATE = 5.0
GAP = 2.0          # material between hole and plate top
L = 110.0          # length along the pole
TOP = 5.0          # stop wall at the top
BASE_W = 126.0
RF = 25.0          # fillet radius
BOLT_U = 55.0      # bolt pattern 110 x 80 mm
BOLT_Y = [L/2-40, L/2+40]
M5_D = 5.6
CH = 8.0           # plate corner chamfer

rh = HOLE_D/2
ro = rh + WALL
hc = PLATE + GAP + rh


def cyl_y(u, w, r, y0, y1, n=64):
    return extrude([(u + r*math.cos(2*math.pi*i/n), y0, w + r*math.sin(2*math.pi*i/n)) for i in range(n)], (0, y1-y0, 0))


hw = BASE_W/2
plate = prism_z([(-hw+CH, 0), (hw-CH, 0), (hw, CH), (hw, L-CH), (hw-CH, L), (-hw+CH, L), (-hw, L-CH), (-hw, CH)], 0, PLATE)
boss = cyl_y(0, hc, ro, 0, L, 72)
dz = PLATE + RF - hc
uf = math.sqrt((ro+RF)**2 - dz**2)
tw = hc + (PLATE+RF-hc)*ro/(ro+RF)
fill = []
for sgn in (1, -1):
    blk = box(min(0, sgn*uf), max(0, sgn*uf), 0, L, PLATE-0.5, tw)
    fill.append(blk - cyl_y(sgn*uf, PLATE+RF, RF, -1, L+1, 96))
S = plate + boss
S = S + fill[0]
S = S + fill[1]
cut = [cyl_y(0, hc, rh, -1, L-TOP, 72), cyl_y(0, hc, rh+1.5, -1, 1.5, 72)]
for u in (-BOLT_U, BOLT_U):
    for y in BOLT_Y:
        cut.append(cyl_z(u, y, M5_D/2, -1, PLATE+1, 24))
S = S - cut[0]
S = S - group(cut[1:])

if __name__ == "__main__":
    V, F = meshout.polys_to_mesh(S.polys); F = meshout.fix_tjunctions(V, F); V, T = meshout.triangulate(V, F)
    bad, vol, _ = meshout.check(V, T)
    print("bracket tris", len(T), "bad", bad, "vol", round(vol/1000, 1))
    np.save("bracket_V.npy", V); np.save("bracket_T.npy", T)
    # print orientation: closed end on the bed, hole pointing up
    P = np.stack([V[:, 0], V[:, 2], L - V[:, 1]], 1); P -= P.min(0)
    meshout.write_3mf("pole-bracket-26mm.3mf", P, T); meshout.write_stl("pole-bracket-26mm.stl", P, T)
