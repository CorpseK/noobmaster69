"""Fix clipping in outfits whose author left out body sliders (merge.clip_fix in outfits.json).

OBody/BodySlide move every shape with the morphs in the .tri next to the mesh. A plate without the breast sliders stays
put while the body below it grows, so the skin comes through.
- copy_morphs(): gives a shape the morphs it lacks, taken from the nearest vertices of the layer below it.
- tuck(): trouser legs as wide as the boots over them: removes the hidden part, pulls the rest in at the boot top.
Both only touch built files of the merged mod. Standing still at zero sliders, copy_morphs changes nothing.
"""
import math
import os
import struct

import niftex

SHAPES = ("BSTriShape", "BSSubIndexTriShape")


class Tri:
    """BodySlide .tri (PIRT): shapes {name: {morph: {vertex: (x, y, z)}}}; the part after the shapes is kept."""
    def __init__(self, path):
        with open(path, "rb") as f:
            d = f.read()
        if d[:4] != b"PIRT":
            raise ValueError(f"not a BodySlide tri: {path}")
        o = 6
        self.shapes = {}
        for _ in range(struct.unpack_from("<H", d, 4)[0]):
            name, o = self._name(d, o)
            n, = struct.unpack_from("<H", d, o); o += 2
            morphs = self.shapes[name] = {}
            for _ in range(n):
                m, o = self._name(d, o)
                mult, c = struct.unpack_from("<fH", d, o); o += 6
                morphs[m] = {i: (x * mult, y * mult, z * mult) for i, x, y, z in struct.iter_unpack("<H3h", d[o:o + 8 * c])}
                o += 8 * c
        self.tail = d[o:]

    @staticmethod
    def _name(d, o):
        return d[o + 1:o + 1 + d[o]].decode("latin1"), o + 1 + d[o]

    def save(self, path):
        out = bytearray(b"PIRT" + struct.pack("<H", len(self.shapes)))
        for name, morphs in self.shapes.items():
            e = name.encode("latin1")
            out += bytes([len(e)]) + e + struct.pack("<H", len(morphs))
            for m, diff in morphs.items():
                e = m.encode("latin1")
                mult = max((abs(c) for v in diff.values() for c in v), default=0) / 32767 or 1.0
                out += bytes([len(e)]) + e + struct.pack("<fH", mult, len(diff))
                for i, v in diff.items():
                    out += struct.pack("<H3h", i, *(max(-32767, min(32767, round(c / mult))) for c in v))
        with open(path, "wb") as f:
            f.write(out + self.tail)


def partition(nif, shape):
    """-> (block, vertex size, data end, [(local triangles offset, global triangles offset, count)]) or None"""
    b = nif.blocks[shape]
    # name, extra data, controller, flags, translation, rotation, scale, collision, sphere
    skin, = struct.unpack_from("<i", b, 8 + 4 * struct.unpack_from("<I", b, 4)[0] + 4 + 4 + 12 + 36 + 4 + 4 + 16)
    if skin < 0:
        return None
    part, = struct.unpack_from("<i", nif.blocks[skin], 4)
    d = nif.blocks[part]
    n, size, vsize = struct.unpack_from("<III", d, 0)
    o, tris = 20 + size, []
    for _ in range(n):
        nv, nt, nb, strips, wpv = struct.unpack_from("<5H", d, o)
        o += 10 + 2 * nb
        o += 1 + (2 * nv if d[o] else 0)
        o += 1 + (4 * nv * wpv if d[o] else 0)
        if strips:
            raise ValueError("triangle strips are not handled")
        local = o + 1 if d[o] else None
        o += 1 + (6 * nt if d[o] else 0)
        o += 1 + (nv * wpv if d[o] else 0)
        o += 2 + 8
        tris.append((local, o, nt))
        o += 6 * nt
    return part, vsize, 20 + size, tris


def geometry(nif):
    """{shape name: (block, vertices, triangles)} of the skinned shapes"""
    out = {}
    for i in range(len(nif.blocks)):
        p = partition(nif, i) if nif.type_of(i) in SHAPES else None
        if p:
            d = nif.blocks[p[0]]
            verts = [struct.unpack_from("<3f", d, o) for o in range(20, p[2], p[1])]
            out[nif.shape_info(i)[0]] = (i, verts, [t for _, o, n in p[3] for t in struct.iter_unpack("<3H", d[o:o + 6 * n])])
    return out


class Grid:
    def __init__(self, verts, cell=1.5):
        self.v, self.c, self.g = verts, cell, {}
        for i, p in enumerate(verts):
            self.g.setdefault(tuple(int(x // cell) for x in p), []).append(i)

    def near(self, p, radius):
        c = [int(x // self.c) for x in p]
        r = int(radius // self.c) + 1
        return [(d, i) for x in range(c[0] - r, c[0] + r + 1) for y in range(c[1] - r, c[1] + r + 1)
                for z in range(c[2] - r, c[2] + r + 1) for i in self.g.get((x, y, z), ())
                if (d := math.dist(p, self.v[i])) <= radius]

    def nearest(self, p, count, limit=24):
        r = 1.5
        while r <= limit:
            found = self.near(p, r)
            if len(found) >= count:
                return sorted(found)[:count]
            r *= 2
        return []


def copy_morphs(verts, morphs, below, below_morphs, count=6, least=0.02):
    """Add to morphs every morph of the layer below that the shape lacks. -> names added"""
    grid = Grid(below)
    weights = []
    for p in verts:
        found = [(1 / (d + 0.05) ** 2, i) for d, i in grid.nearest(p, count)]
        total = sum(w for w, _ in found)
        weights.append([(w / total, i) for w, i in found])
    added = []
    for name, diff in below_morphs.items():
        if name in morphs:
            continue
        new = {}
        for k, ws in enumerate(weights):
            v = [0.0, 0.0, 0.0]
            for w, i in ws:
                if i in diff:
                    for a in range(3):
                        v[a] += w * diff[i][a]
            if max(map(abs, v)) >= least:
                new[k] = tuple(v)
        if new:
            morphs[name] = new
            added.append(name)
    return added


def normals(verts, tris):
    n = [[0.0, 0.0, 0.0] for _ in verts]
    for a, b, c in tris:
        u = [verts[b][k] - verts[a][k] for k in range(3)]
        w = [verts[c][k] - verts[a][k] for k in range(3)]
        x = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
        for i in (a, b, c):
            for k in range(3):
                n[i][k] += x[k]
    return [tuple(c / (math.hypot(*v) or 1) for c in v) for v in n]


def hide_triangles(nif, shape, drop):
    """Collapse the triangles drop (set of vertex triples) to a point: nothing is drawn, the file layout stays."""
    part, _, _, tris = partition(nif, shape)
    d, n = nif.blocks[part], 0
    for local, glob, count in tris:
        for k in range(count):
            if struct.unpack_from("<3H", d, glob + 6 * k) in drop:
                for base in (local, glob):
                    if base is not None:
                        struct.pack_into("<3H", d, base + 6 * k, *struct.unpack_from("<H", d, base + 6 * k) * 3)
                n += 1
    return n


def tuck(nif, name, cut, top, depth):
    """Trouser legs inside boots: drop the triangles below cut, push the rest in by depth, fading to 0 at top."""
    shape, verts, tris = geometry(nif)[name]
    part, vsize, _, _ = partition(nif, shape)
    d = nif.blocks[part]
    for i, (p, n) in enumerate(zip(verts, normals(verts, tris))):
        f = min(1, (top - p[2]) / (top - cut))
        if f > 0:
            struct.pack_into("<3f", d, 20 + i * vsize, *(p[k] - depth * f * n[k] for k in range(3)))
    return hide_triangles(nif, shape, {t for t in tris if all(verts[i][2] < cut for i in t)}), len(tris)


def clip_step(out, cfg, report):
    """cfg: {"morphs": [{"mesh", "below": mesh or null, "below_shape", "skip": [shape prefixes]}],
             "tuck": [{"mesh", "shape", "cut": z, "top": z, "depth"}],
             "hide": [{"mesh", "shape"}]}; mesh = path below meshes without _0/_1.nif
    hide: every triangle of the shape is collapsed (e.g. the high-heel sole of leg armor worn with other boots)."""
    root, n = os.path.join(out, "meshes"), 0
    for c in cfg.get("morphs", []):
        path, under = os.path.join(root, c["mesh"]), os.path.join(root, c.get("below") or c["mesh"])
        if not os.path.exists(path + ".tri"):
            report.append(f"clip fix: no {c['mesh']}.tri")
            continue
        tri, low = Tri(path + ".tri"), Tri(under + ".tri")
        geo, lowgeo = geometry(niftex.Nif(path + "_1.nif")), geometry(niftex.Nif(under + "_1.nif"))
        for name, (_, verts, _) in geo.items():
            if name == c["below_shape"] and under == path or name.startswith(tuple(c.get("skip", []) or ["\0"])):
                continue
            added = copy_morphs(verts, tri.shapes.setdefault(name, {}), lowgeo[c["below_shape"]][1],
                                low.shapes[c["below_shape"]])
            report.append(f"clip fix: {c['mesh']} {name}: {len(added)} missing slider(s) added")
        tri.save(path + ".tri")
        n += 1
    for c in cfg.get("tuck", []):
        for w in ("_0.nif", "_1.nif"):
            path = os.path.join(root, c["mesh"] + w)
            if not os.path.exists(path):
                report.append(f"clip fix: no {c['mesh']}{w}")
                continue
            nif = niftex.Nif(path)
            gone, total = tuck(nif, c["shape"], c["cut"], c["top"], c["depth"])
            nif.save(path)
            report.append(f"clip fix: {c['mesh']}{w}: {gone} of {total} hidden triangles removed")
            n += 1
    for c in cfg.get("hide", []):
        for w in ("_0.nif", "_1.nif"):
            path = os.path.join(root, c["mesh"] + w)
            if not os.path.exists(path):
                report.append(f"clip fix: no {c['mesh']}{w}")
                continue
            nif = niftex.Nif(path)
            geo = geometry(nif)
            if c["shape"] not in geo:
                report.append(f"clip fix: {c['mesh']}{w}: no shape {c['shape']}")
                continue
            shape, _, tris = geo[c["shape"]]
            gone = hide_triangles(nif, shape, set(tris))
            nif.save(path)
            report.append(f"clip fix: {c['mesh']}{w}: shape {c['shape']} hidden ({gone} triangles)")
            n += 1
    return n
