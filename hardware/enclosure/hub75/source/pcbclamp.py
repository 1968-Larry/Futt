"""Two clamp bars for the 130 x 92 PCB (no mounting holes).
Each bar lies 3 mm over a long edge of the board and is screwed into the box posts with 2 x M3."""
import numpy as np
from box import *

BAR_T = 3.0
OVER = 3.0
bars = []
x0, x1 = POST_X[0] - 6, POST_X[1] + 6
ztop = D - T_BACK - PCB_LIFT - PCB_T
for edge, sgn in ((PCB_Y0, -1), (PCB_Y0 + PCB_H, 1)):
    yin = edge - sgn*OVER
    yout = edge + sgn*(PCB_CL + POST_OUT)
    b = box(x0, x1, min(yin, yout), max(yin, yout), ztop - BAR_T, ztop)
    holes = group([cyl_z(x, edge + sgn*(PCB_CL + POST_OUT/2), 1.7, ztop-BAR_T-1, ztop+1, 20) for x in POST_X])
    bars.append(b - holes)

if __name__ == "__main__":
    V, T = export(group(bars), "clamp bars")
    np.save("pcbclamp_V.npy", V); np.save("pcbclamp_T.npy", T)
    # print: both bars flat, board-facing side up, packed side by side
    P = V.copy(); P[:, 2] = -P[:, 2]; P[:, 1] = -P[:, 1]
    P -= P.min(0)
    mid = P[:, 1].max()/2
    P[P[:, 1] > mid, 1] -= (P[:, 1].max() - 2*(OVER+PCB_CL+POST_OUT) - 5)
    P -= P.min(0)
    meshout.write_3mf("pcb-clamp-bars.3mf", P, T)
