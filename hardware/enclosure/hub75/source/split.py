"""Two-piece version for Bambu P2S: tongue-and-groove seam at x=160, glued (no bolt ears)."""
import numpy as np
from box import *

XS = MW/2
PW = 10.0
COL = 3.0
TONGUE = 8.0
CL = 0.2

S = build()
post = box(XS-PW, XS+PW, by0, RIM, 0, D)
col_b = box(XS-PW, XS+PW, RIM, RIM+COL, T_FLANGE, D-T_BACK+0.5)
col_back = box(XS-PW, XS+PW, RIM, by1-T_WALL, D-T_BACK-COL, D-T_BACK+0.5)
col_top = box(XS-PW, XS+PW, by1-T_WALL-COL, by1-T_WALL+0.5, T_FLANGE, D-T_BACK+0.5)
S = S + post
S = S + (col_b + col_back + col_top)


def tongue_boxes(c, x0, x1):
    return [box(x0, x1, by0+2-c, RIM-2+c, 2-c, D-2+c),
            box(x0, x1, by0+2-c, by1-2+c, D-T_BACK-1-c, D-T_BACK+1+c),
            box(x0, x1, by1-T_WALL-1-c, by1-T_WALL+1+c, 2-c, D-2+c)]


def ubox(bs):
    s = bs[0]
    for b in bs[1:]:
        s = s + b
    return s


tongue = ubox(tongue_boxes(0.0, XS-1, XS+TONGUE))
groove = ubox(tongue_boxes(CL, XS-1, XS+TONGUE+0.5))
left = (S - box(XS, 400, -50, 250, -50, 100)) + tongue
right = (S - box(-100, XS, -50, 250, -50, 100)) - groove

for name, s in (("left", left), ("right", right)):
    V, T = export(s, name)
    np.save(f"{name}_V.npy", V); np.save(f"{name}_T.npy", T)
    # print orientation: back plate on the bed
    R = V.copy(); R[:, 1] = -V[:, 1]; R[:, 2] = -V[:, 2]; R -= R.min(0)
    meshout.write_stl(f"hub75-box-{name}-half.stl", R, T)
    meshout.write_3mf(f"hub75-box-{name}-half.3mf", R, T)
