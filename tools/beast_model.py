# Builds the parts (boxes) of a beast standing facing +X, as chickenview's Part, and its look and size.
T = lambda n: "textures/beast_%s.png" % n
X = lambda n: "textures/%s.png" % n
EYE = X("wolf_eye")
DARKEYE = X("chicken_eye")

class Model:
    def __init__(self):
        self.parts = []
    def add(self, off, size, tex, head=False, leg=0):
        self.parts.append((tuple(off), tuple(size), tex, head, leg))
    def pair(self, off, size, tex, head=False, legs=(0, 0)):
        x, y, z = off
        self.add((x, y, z), size, tex, head, legs[0])
        self.add((x, y, -z), size, tex, head, legs[1])

def quad(L, H, W, leg, legT, coat, legTex=None, belly=None, head=(0.3, 0.28, 0.26), headTex=None, neck=0.0, neckUp=0.0, headUp=0.08,
         snout=None, ears=None, tail=None, eyes=EYE, biped=False, hoof=None, extra=(), mane=None, hump=None):
    """L, H, W: the body's length, height and width; leg: leg length; neck: how far the head is out in front (and up, neckUp)."""
    m = Model()
    bodyY = leg + H / 2
    m.add((0, bodyY, 0), (L, H, W), coat)
    if belly:
        m.add((0, leg + H * 0.12, 0), (L * 0.8, H * 0.25, W * 1.02), belly)
    hx, hy, hz = head
    headX = L / 2 + neck + hx * 0.35
    headY = bodyY + H * 0.3 + neckUp + headUp
    if neck > 0 or neckUp > 0:
        m.add((L / 2 + neck * 0.5 - 0.02, bodyY + H * 0.15 + neckUp * 0.5, 0), (max(neck, 0.1) + 0.12, H * 0.45 + neckUp, W * 0.45), mane or coat)
    elif mane:
        m.add((L / 2 - 0.02, bodyY + H * 0.2, 0), (0.18, H * 1.1, W * 1.1), mane)
    if hump:
        m.add((hump[0], bodyY + H / 2 + hump[1] / 2, 0), (hump[2], hump[1], W * 0.7), hump[3])
    m.add((headX, headY, 0), head, headTex or coat, True)
    front = headX + hx / 2
    if snout:
        sl, sh, sw, st = snout
        m.add((front + sl / 2 - 0.01, headY - hy * 0.18, 0), (sl, sh, sw), st, True)
    es = max(0.025, hy * 0.12)
    m.pair((front - 0.012, headY + hy * 0.18, hz * 0.3), (0.03, es, es), eyes, True)
    if ears:
        ex, ey, ez, et = ears
        m.pair((headX - hx * 0.15, headY + hy / 2 + ey / 2 - 0.01, hz * 0.32), (ex, ey, ez), et, True)
    for e in extra:
        anchor, off, size, tex, mirror = e
        if anchor == "head":
            o = (headX + off[0], headY + off[1], off[2])
            h = True
        elif anchor == "front":
            o = (front + off[0], headY + off[1], off[2])
            h = True
        else:
            o = (off[0], bodyY + off[1], off[2])
            h = False
        if mirror:
            m.pair(o, size, tex, h)
        else:
            m.add(o, size, tex, h)
    if tail:
        tl, ty, tz, tex, rise = tail
        m.add((-L / 2 - tl / 2 + 0.02, bodyY + H * 0.2 + rise, 0), (tl, ty, tz), tex)
    lt = legTex or coat
    ly = (leg + H * 0.3) / 2
    lh = leg + H * 0.3
    if biped:
        m.pair((0.0, ly, W * 0.22), (legT, lh, legT), lt, False, (1, -1))
        if hoof:
            m.pair((0.06, 0.02, W * 0.22), (legT * 2.2, 0.04, legT * 1.4), hoof, False, (1, -1))
    else:
        fx, fz = L * 0.34, W * 0.32
        m.pair((fx, ly, fz), (legT, lh, legT), lt, False, (1, -1))
        m.pair((-fx, ly, fz), (legT, lh, legT), lt, False, (-1, 1))
        if hoof:
            m.pair((fx, 0.03, fz), (legT * 1.08, 0.06, legT * 1.08), hoof, False, (1, -1))
            m.pair((-fx, 0.03, fz), (legT * 1.08, 0.06, legT * 1.08), hoof, False, (-1, 1))
    top = max(headY + hy / 2, bodyY + H / 2)
    length = L + neck + hx + (snout[0] if snout else 0)
    radius = round(max(W / 2 + 0.05, min(length / 2, L / 2 + 0.25)), 2)
    height = round(top + 0.05, 2)
    look = dict(pivot=round(bodyY, 3), half=round(W / 2, 3), peckDrop=round(min(0.5, leg * 0.6 + neckUp * 0.4), 3), peckForward=round(0.05 + hx * 0.25, 3),
                swing=round(max(0.04, leg * 0.35), 3), step=round(max(0.2, leg * 1.4), 3), walk=0.5, aimHeight=round(bodyY + 0.05, 3), aimRadius=round(min(1.8, max(0.25, L * 0.55 + 0.05)), 3))
    return m.parts, look, radius, height
