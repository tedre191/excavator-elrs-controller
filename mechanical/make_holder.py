"""Make the excavator holder for the custom board from the old ESC holder STL.

usage: python make_holder.py <old holder.stl> <new holder.stl>     (needs numpy)

Keeps the battery box, the floor, the two mount screw holes and the receiver pocket.
Removes the ESC dividers and walls. Adds board standoffs, two posts under the XT60 and a
zip tie cradle for a RadioMaster XR2 Nano receiver.
All sizes in mm, in the coordinates of the old STL.
"""
import bisect, collections, math, struct, sys
import numpy as np

FLOOR = 2.0
STANDOFF_HEIGHT = 5.0
STANDOFF_DIAMETER = 6.5
PILOT_DIAMETER = 2.7              # M3 screws straight into the plastic, M3 x 6
STANDOFFS = [(-1.5, -6), (-1.5, -48), (74, -14.5), (74.45, -95.9), (33.5, -89)]
XT60_POST_DIAMETER = 4.0          # plain posts either side of the XT60 pins
XT60_POSTS = [(3.2, -18.7), (3.2, -30.7)]
BATTERY_BOX_MAX_X = -7.5          # everything left of this stays as it was
RECEIVER_POCKET_MAX_Y = -101.5    # pocket walls stay below this line, 1 mm clear of the board

# Receiver cradle. Solder pads face the board, antenna at the far end, pointing up.
# The zip tie runs through a tunnel under the receiver and crosses between antenna and button.
RX_CENTRE_X = 64.6                # in line with the RECEIVER plug
RX_INSIDE = 13.2                  # width; the receiver is listed as 16 x 12 x 6
RX_OUTSIDE = 16.4
RX_END_WALL = 21.0
RX_FAR, RX_NEAR = -122.0, -101.5  # outer ends
RX_POCKET_FAR, RX_POCKET_NEAR = -120.4, -102.9
RX_WIRE_OPENING = 9.2             # width of the gap for the wires
RX_TIE = (-115.4, -111.4)         # 4 mm, for a 2.5 to 3.6 mm wide tie
RX_TUNNEL_TOP, RX_SEAT, RX_WALL_TOP = 4.0, 5.2, 8.2

TOP = FLOOR + STANDOFF_HEIGHT


def receiver_cradle(x, y, low, high):
    """Is this spot, between heights low and high, part of the cradle?"""
    across = abs(x - RX_CENTRE_X)
    if RX_FAR < y < RX_POCKET_FAR:          # end wall, joins the pocket's old corners
        return across < RX_END_WALL / 2 and high <= RX_WALL_TOP
    if across > RX_OUTSIDE / 2 or not RX_FAR < y < RX_NEAR or high > RX_WALL_TOP:
        return False
    if RX_TIE[0] < y < RX_TIE[1]:
        return low >= RX_TUNNEL_TOP and high <= RX_SEAT and across < RX_INSIDE / 2
    if high <= RX_SEAT:
        return True
    if RX_POCKET_FAR < y < RX_POCKET_NEAR:
        return across > RX_INSIDE / 2
    return across > RX_WIRE_OPENING / 2


def read_stl(path):
    data = open(path, "rb").read()
    count = struct.unpack("<I", data[80:84])[0]
    rows = [struct.unpack("<12f", data[84 + 50 * i:132 + 50 * i]) for i in range(count)]
    return np.array(rows)[:, 3:].reshape(-1, 3, 3)


def write_stl(path, tris):
    with open(path, "wb") as f:
        f.write(b"Excavator holder for the custom board".ljust(80, b" ") + struct.pack("<I", len(tris)))
        for a, b, c in tris:
            n = np.cross(np.subtract(b, a), np.subtract(c, a))
            f.write(struct.pack("<12fH", *(n / np.linalg.norm(n)), *a, *b, *c, 0))


def slice_at(tris, z):
    """Outline of the part at height z, as directed segments with the solid on the left."""
    segs = []
    for t in tris:
        if t[:, 2].min() >= z or t[:, 2].max() <= z:
            continue
        pts = []
        for i in range(3):
            a, b = t[i], t[(i + 1) % 3]
            if (a[2] < z) != (b[2] < z):
                k = (z - a[2]) / (b[2] - a[2])
                pts.append(tuple(np.round((a + k * (b - a))[:2], 4)))
        n = np.cross(t[1] - t[0], t[2] - t[0])
        d = (pts[1][0] - pts[0][0], pts[1][1] - pts[0][1])
        if d == (0, 0):
            continue
        if d[1] * n[0] - d[0] * n[1] < 0:
            pts.reverse()
        segs.append((pts[0], pts[1]))
    return join_straight(segs)


def join_straight(segs):
    """Drop points in the middle of straight runs."""
    changed = True
    while changed:
        changed = False
        starts, ends = collections.defaultdict(list), collections.defaultdict(list)
        for s in segs:
            starts[s[0]].append(s); ends[s[1]].append(s)
        for p in starts:
            if len(starts[p]) == 1 and len(ends[p]) == 1:
                a, b = ends[p][0][0], starts[p][0][1]
                length = math.dist(a, b)
                if length < 1e-6:
                    continue
                off = abs((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])) / length
                ahead = (p[0] - a[0]) * (b[0] - p[0]) + (p[1] - a[1]) * (b[1] - p[1]) > 0
                if off < 0.002 and ahead:
                    segs.remove(ends[p][0]); segs.remove(starts[p][0]); segs.append((a, b))
                    changed = True
                    break
    return segs


def circle(x, y, diameter, sides=64):
    pts = [(round(x + diameter / 2 * math.cos(2 * math.pi * (i + .5) / sides), 4),
            round(y + diameter / 2 * math.sin(2 * math.pi * (i + .5) / sides), 4)) for i in range(sides)]
    return list(zip(pts, pts[1:] + pts[:1]))


def inside(segs, x, y):
    """Winding number test, so overlapping bodies in the old STL count as solid."""
    w = 0
    for (x1, y1), (x2, y2) in segs:
        if (x1 <= x) != (x2 <= x) and y1 + (x - x1) / (x2 - x1) * (y2 - y1) < y:
            w += 1 if x2 > x1 else -1
    return w != 0


def build(old):
    flat = [t[0, 2] for t in old if np.ptp(t[:, 2]) < 1e-4]
    levels = sorted({round(float(z), 2) for z in flat} | {TOP, RX_TUNNEL_TOP, RX_SEAT, RX_WALL_TOP})
    layers = [((a, b), slice_at(old, (a + b) / 2)) for a, b in zip(levels, levels[1:])]
    posts = [circle(x, y, STANDOFF_DIAMETER) for x, y in STANDOFFS] + [circle(x, y, XT60_POST_DIAMETER) for x, y in XT60_POSTS]
    pilots = [circle(x, y, PILOT_DIAMETER) for x, y in STANDOFFS]

    def solid(layer, x, y):
        (low, high), outline = layer
        if high <= FLOOR:
            return inside(outline, x, y)
        kept = x < BATTERY_BOX_MAX_X or y < RECEIVER_POCKET_MAX_Y
        if kept and inside(outline, x, y):
            return True
        if receiver_cradle(x, y, low, high):
            return True
        return high <= TOP and any(inside(p, x, y) for p in posts) and not any(inside(p, x, y) for p in pilots)

    # Cut the plan into vertical strips, and each strip into cells that no outline crosses.
    edges = {tuple(sorted(s)) for _, o in layers for s in o} | {tuple(sorted(s)) for p in posts + pilots for s in p}
    rows = (RECEIVER_POCKET_MAX_Y, RX_FAR, RX_NEAR, RX_POCKET_FAR, RX_POCKET_NEAR) + RX_TIE
    edges |= {((-200., y), (200., y)) for y in rows}
    edges = list(edges)
    xs = {p[0] for e in edges for p in e if abs(p[0]) < 199} | {BATTERY_BOX_MAX_X}
    xs |= {round(RX_CENTRE_X + side * w / 2, 4) for side in (-1, 1) for w in (RX_INSIDE, RX_OUTSIDE, RX_END_WALL, RX_WIRE_OPENING)}
    slant = [e for e in edges if e[1][0] - e[0][0] > 1e-9]
    at = lambda e, x: e[0][1] + (x - e[0][0]) / (e[1][0] - e[0][0]) * (e[1][1] - e[0][1])
    for i, e in enumerate(slant):
        for f in slant[i + 1:]:
            lo, hi = max(e[0][0], f[0][0]), min(e[1][0], f[1][0])
            if hi - lo > 1e-6:
                d0, d1 = at(e, lo) - at(f, lo), at(e, hi) - at(f, hi)
                if d0 * d1 < 0 and min(abs(d0), abs(d1)) > 1e-3:
                    xs.add(round(lo + (hi - lo) * d0 / (d0 - d1), 4))
    merged = []
    for x in sorted(xs):
        if not merged or x - merged[-1] > 2e-3:
            merged.append(x)
    xs = merged

    column = collections.defaultdict(list)      # every corner height on each vertical line

    def snap(i, y):
        ys = column[i]; k = bisect.bisect_left(ys, y)
        for j in (k - 1, k):
            if 0 <= j < len(ys) and abs(ys[j] - y) < 3e-3:
                return ys[j]
        ys.insert(k, y); return y

    cells = []
    for i, (x0, x1) in enumerate(zip(xs, xs[1:])):
        mid, lines = (x0 + x1) / 2, set()
        for e in slant:
            if e[0][0] < mid < e[1][0]:
                lines.add((snap(i, at(e, min(max(x0, e[0][0]), e[1][0]))), snap(i + 1, at(e, min(max(x1, e[0][0]), e[1][0])))))
        lines = sorted(lines, key=lambda q: q[0] + q[1])
        for lo, hi in zip(lines, lines[1:]):
            y = (sum(lo) + sum(hi)) / 4
            cells.append((i, lo, hi, tuple(solid(l, mid, y) for l in layers)))

    # Triangulate the cells, sharing every corner with the neighbours.
    flat_tris = []
    for i, lo, hi, fill in cells:
        if not any(fill):
            continue
        left = [(xs[i], y) for y in column[i] if lo[0] <= y <= hi[0]]
        right = [(xs[i + 1], y) for y in column[i + 1] if lo[1] <= y <= hi[1]]
        a = b = 0
        while a < len(left) - 1 or b < len(right) - 1:
            if b == len(right) - 1 or (a < len(left) - 1 and left[a + 1][1] - lo[0] <= right[b + 1][1] - lo[1]):
                flat_tris.append(((left[a], right[b], left[a + 1]), fill)); a += 1
            else:
                flat_tris.append(((left[a], right[b], right[b + 1]), fill)); b += 1

    neighbour = {}
    for t, fill in flat_tris:
        for k in range(3):
            neighbour[(t[k], t[(k + 1) % 3])] = fill
    empty = (False,) * len(layers)
    out = []
    for (p, q, r), fill in flat_tris:
        for k in range(len(layers) + 1):
            below, above = k > 0 and fill[k - 1], k < len(layers) and fill[k]
            z = levels[k]
            if above and not below:
                out.append(((*p, z), (*r, z), (*q, z)))
            if below and not above:
                out.append(((*p, z), (*q, z), (*r, z)))
        for a, b in ((p, q), (q, r), (r, p)):
            other = neighbour.get((b, a), empty)
            for k, f in enumerate(fill):
                if f and not other[k]:
                    z0, z1 = levels[k], levels[k + 1]
                    out += [((*a, z0), (*b, z0), (*b, z1)), ((*a, z0), (*b, z1), (*a, z1))]
    return out


if __name__ == "__main__":
    result = build(read_stl(sys.argv[1]))
    write_stl(sys.argv[2], result)
    print("triangles", len(result))
