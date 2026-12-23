"""Mesh post-processing: weld, fix T-junctions, triangulate, check, write STL/3MF."""
import numpy as np
import struct, zipfile
from collections import defaultdict

Q = 1e-4


def polys_to_mesh(polys):
    # weld
    key2idx, verts = {}, []
    faces = []
    for p in polys:
        idx = []
        for v in p.verts:
            k = (round(v[0]/Q), round(v[1]/Q), round(v[2]/Q))
            if k not in key2idx:
                key2idx[k] = len(verts); verts.append(v)
            i = key2idx[k]
            if not idx or idx[-1] != i: idx.append(i)
        if len(idx) > 1 and idx[0] == idx[-1]: idx.pop()
        if len(idx) >= 3: faces.append(idx)
    V = np.array(verts, dtype=np.float64)
    return V, faces


def fix_tjunctions(V, faces, tol=2e-4):
    new_faces = []
    for f in faces:
        out = []
        k = len(f)
        for i in range(k):
            a, b = f[i], f[(i+1) % k]
            out.append(a)
            A, B = V[a], V[b]
            lo = np.minimum(A, B) - tol; hi = np.maximum(A, B) + tol
            m = np.all((V >= lo) & (V <= hi), axis=1)
            m[a] = m[b] = False
            cand = np.nonzero(m)[0]
            if len(cand):
                AB = B - A; L2 = AB @ AB
                t = ((V[cand] - A) @ AB) / L2
                P = A + np.outer(t, AB)
                d = np.linalg.norm(V[cand] - P, axis=1)
                ok = (d < tol) & (t > 1e-6) & (t < 1 - 1e-6)
                for tt, c in sorted(zip(t[ok], cand[ok])):
                    out.append(int(c))
        new_faces.append(out)
    return new_faces


def triangulate(V, faces):
    V = list(map(tuple, V))
    tris = []
    for f in faces:
        if len(f) == 3:
            tris.append(f); continue
        P = np.array([V[i] for i in f])
        k = len(f)
        collinear = False
        for i in range(k):
            a, b, c = P[i-1], P[i], P[(i+1) % k]
            if np.linalg.norm(np.cross(b-a, c-b)) < 1e-9 * max(1, np.linalg.norm(b-a)*np.linalg.norm(c-b)) * 1e3:
                collinear = True; break
        if not collinear:
            for i in range(1, k-1): tris.append([f[0], f[i], f[i+1]])
        else:
            ci = len(V); V.append(tuple(P.mean(axis=0)))
            for i in range(k): tris.append([ci, f[i], f[(i+1) % k]])
    return np.array(V), np.array(tris)


def check(V, T):
    edges = defaultdict(int)
    for t in T:
        for i in range(3):
            edges[(t[i], t[(i+1) % 3])] += 1
    bad = sum(1 for (a, b), c in edges.items() if c != 1 or edges.get((b, a), 0) != 1)
    a = V[T[:, 0]]; b = V[T[:, 1]]; c = V[T[:, 2]]
    vol = np.einsum('ij,ij->i', a, np.cross(b, c)).sum() / 6
    area = np.linalg.norm(np.cross(b-a, c-a), axis=1)
    return bad, vol, int((area < 1e-10).sum())


def write_stl(path, V, T, name=b"box"):
    a = V[T[:, 0]]; b = V[T[:, 1]]; c = V[T[:, 2]]
    n = np.cross(b-a, c-a); ln = np.linalg.norm(n, axis=1); ln[ln == 0] = 1; n /= ln[:, None]
    with open(path, "wb") as fh:
        fh.write(name.ljust(80, b" ")); fh.write(struct.pack("<I", len(T)))
        data = np.zeros(len(T), dtype=[("n", "<f4", 3), ("a", "<f4", 3), ("b", "<f4", 3), ("c", "<f4", 3), ("x", "<u2")])
        data["n"] = n; data["a"] = a; data["b"] = b; data["c"] = c
        fh.write(data.tobytes())


def write_3mf(path, V, T):
    vs = "".join(f'<vertex x="{x:.5f}" y="{y:.5f}" z="{z:.5f}"/>' for x, y, z in V)
    ts = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in T)
    model = ('<?xml version="1.0" encoding="UTF-8"?><model unit="millimeter" xml:lang="en-US" '
             'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"><resources>'
             f'<object id="1" type="model"><mesh><vertices>{vs}</vertices><triangles>{ts}</triangles></mesh></object>'
             '</resources><build><item objectid="1"/></build></model>')
    ct = ('<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
          '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
          '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
    rels = ('<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            '<Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", ct); z.writestr("_rels/.rels", rels); z.writestr("3D/3dmodel.model", model)
