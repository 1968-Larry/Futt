"""Minimal BSP-tree CSG (port of csg.js) + mesh export helpers."""
import math

EPS = 1e-5


def sub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def add(a, b): return (a[0]+b[0], a[1]+b[1], a[2]+b[2])
def mul(a, s): return (a[0]*s, a[1]*s, a[2]*s)
def dot(a, b): return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def lerp(a, b, t): return (a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t, a[2]+(b[2]-a[2])*t)


def norm(a):
    l = math.sqrt(dot(a, a))
    return (a[0]/l, a[1]/l, a[2]/l)


class Plane:
    __slots__ = ("n", "w")

    def __init__(self, n, w):
        self.n, self.w = n, w

    @staticmethod
    def from_points(a, b, c):
        n = norm(cross(sub(b, a), sub(c, a)))
        return Plane(n, dot(n, a))

    def flipped(self):
        return Plane(mul(self.n, -1), -self.w)

    def split(self, poly, cf, cb, f, b):
        ptype = 0
        types = []
        n, w = self.n, self.w
        for v in poly.verts:
            t = dot(n, v) - w
            ty = 2 if t < -EPS else (1 if t > EPS else 0)
            ptype |= ty
            types.append(ty)
        if ptype == 0:
            (cf if dot(n, poly.plane.n) > 0 else cb).append(poly)
        elif ptype == 1:
            f.append(poly)
        elif ptype == 2:
            b.append(poly)
        else:
            fv, bv = [], []
            vs = poly.verts
            k = len(vs)
            for i in range(k):
                j = (i+1) % k
                ti, tj = types[i], types[j]
                vi, vj = vs[i], vs[j]
                if ti != 2: fv.append(vi)
                if ti != 1: bv.append(vi)
                if (ti | tj) == 3:
                    t = (w - dot(n, vi)) / dot(n, sub(vj, vi))
                    v = lerp(vi, vj, t)
                    fv.append(v); bv.append(v)
            if len(fv) >= 3: f.append(Polygon(fv, poly.plane))
            if len(bv) >= 3: b.append(Polygon(bv, poly.plane))


class Polygon:
    __slots__ = ("verts", "plane")

    def __init__(self, verts, plane=None):
        self.verts = verts
        self.plane = plane or Plane.from_points(verts[0], verts[1], verts[2])

    def flipped(self):
        return Polygon(self.verts[::-1], self.plane.flipped())


class Node:
    __slots__ = ("plane", "front", "back", "polys")

    def __init__(self, polys=None):
        self.plane = None; self.front = None; self.back = None; self.polys = []
        if polys: self.build(polys)

    def invert(self):
        stack = [self]
        while stack:
            nd = stack.pop()
            nd.polys = [p.flipped() for p in nd.polys]
            if nd.plane: nd.plane = nd.plane.flipped()
            nd.front, nd.back = nd.back, nd.front
            if nd.front: stack.append(nd.front)
            if nd.back: stack.append(nd.back)

    def clip_polygons(self, polys):
        # iterative
        out = []
        stack = [(self, polys)]
        while stack:
            nd, ps = stack.pop()
            if not nd.plane:
                out.extend(ps); continue
            f, b = [], []
            for p in ps:
                nd.plane.split(p, f, b, f, b)
            if nd.front: stack.append((nd.front, f))
            else: out.extend(f)
            if nd.back: stack.append((nd.back, b))
            # else: back polys discarded
        return out

    def clip_to(self, bsp):
        stack = [self]
        while stack:
            nd = stack.pop()
            nd.polys = bsp.clip_polygons(nd.polys)
            if nd.front: stack.append(nd.front)
            if nd.back: stack.append(nd.back)

    def all_polygons(self):
        out = []
        stack = [self]
        while stack:
            nd = stack.pop()
            out.extend(nd.polys)
            if nd.front: stack.append(nd.front)
            if nd.back: stack.append(nd.back)
        return out

    def build(self, polys):
        stack = [(self, polys)]
        while stack:
            nd, ps = stack.pop()
            if not ps: continue
            if not nd.plane: nd.plane = ps[0].plane
            f, b = [], []
            for p in ps:
                nd.plane.split(p, nd.polys, nd.polys, f, b)
            if f:
                if not nd.front: nd.front = Node()
                stack.append((nd.front, f))
            if b:
                if not nd.back: nd.back = Node()
                stack.append((nd.back, b))


class Solid:
    def __init__(self, polys):
        self.polys = polys

    def union(self, o):
        a, b = Node(list(self.polys)), Node(list(o.polys))
        a.clip_to(b); b.clip_to(a); b.invert(); b.clip_to(a); b.invert()
        a.build(b.all_polygons())
        return Solid(a.all_polygons())

    def subtract(self, o):
        a, b = Node(list(self.polys)), Node(list(o.polys))
        a.invert(); a.clip_to(b); b.clip_to(a); b.invert(); b.clip_to(a); b.invert()
        a.build(b.all_polygons()); a.invert()
        return Solid(a.all_polygons())

    def __add__(self, o): return self.union(o)
    def __sub__(self, o): return self.subtract(o)


def group(solids):
    """Concatenate solids known to be disjoint (no boolean needed)."""
    ps = []
    for s in solids: ps.extend(s.polys)
    return Solid(ps)


# ---------- primitives ----------
def extrude(base, d):
    """Convex planar polygon `base` (3D points) swept along vector d."""
    n = cross(sub(base[1], base[0]), sub(base[2], base[0]))
    if dot(n, d) > 0: base = base[::-1]          # bottom cap faces -d
    top = [add(p, d) for p in base[::-1]]
    polys = [Polygon(list(base)), Polygon(top)]
    k = len(base)
    for i in range(k):
        a, b = base[i], base[(i+1) % k]
        polys.append(Polygon([b, a, add(a, d), add(b, d)]))
    # orientation check against centroid
    c = mul(tuple(sum(p[i] for p in base) for i in range(3)), 1/k)
    c = add(c, mul(d, 0.5))
    fixed = []
    for p in polys:
        pc = mul(tuple(sum(v[i] for v in p.verts) for i in range(3)), 1/len(p.verts))
        fixed.append(p if dot(p.plane.n, sub(pc, c)) > 0 else p.flipped())
    return Solid(fixed)


def box(x0, x1, y0, y1, z0, z1):
    return extrude([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], (0, 0, z1-z0))


def circle_pts(r, n):
    return [(r*math.cos(2*math.pi*i/n), r*math.sin(2*math.pi*i/n)) for i in range(n)]


def cyl_z(cx, cy, r, z0, z1, n=32):
    return extrude([(cx+u, cy+v, z0) for u, v in circle_pts(r, n)], (0, 0, z1-z0))


def cyl_x(cy, cz, r, x0, x1, n=32):
    return extrude([(x0, cy+u, cz+v) for u, v in circle_pts(r, n)], (x1-x0, 0, 0))


def prism_x(profile_yz, x0, x1):
    return extrude([(x0, y, z) for y, z in profile_yz], (x1-x0, 0, 0))


def prism_z(profile_xy, z0, z1):
    return extrude([(x, y, z0) for x, y in profile_xy], (0, 0, z1-z0))
