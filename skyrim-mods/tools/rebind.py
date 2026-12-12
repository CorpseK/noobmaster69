"""Make SMP cloth usable without SMP: rebind cloth bones to body bones.

An SMP mesh is skinned to extra bones (cloth chains) that only the physics plugin moves. Without it they are not in
the skeleton, so the cloth hangs stiff and does not follow the body. rebind_bones() points every such bone of every
skinned shape at the nearest fitting body bone (by height: spine, pelvis, thighs) with that bone's own bind
transform. Vertices and weights stay as they are, the standing pose does not change.

Cloth that should swing goes to the XPMSSE skirt bones instead (SkirtB/F/L/RBone01-03, nearest by bind position):
they are in the skeleton, so CBPC can move them. write_cbpc() writes the CBPC config, only for the given actor bases.
"""
import math
import os
import struct

import niftex

SPINE2, SPINE1, PELVIS = "NPC Spine2 [Spn2]", "NPC Spine1 [Spn1]", "NPC Pelvis [Pelv]"
L_THIGH, R_THIGH = "NPC L Thigh [LThg]", "NPC R Thigh [RThg]"
ENTRY = 70  # NiSkinData bone: rotation 36, translation 12, scale 4, sphere 16, vertex count 2


def node_name(nif, i):
    return nif.string(struct.unpack_from("<i", nif.blocks[i], 0)[0]) if i >= 0 else None


def mul(a, b):
    return [sum(a[r * 3 + k] * b[k * 3 + c] for k in range(3)) for r in range(3) for c in range(3)]


def compose(a, b):
    """Transform a after b; both (9 rotation, 3 translation, scale)."""
    t = [a[12] * sum(a[r * 3 + c] * b[9 + c] for c in range(3)) + a[9 + r] for r in range(3)]
    return (*mul(a[:9], b[:9]), *t, a[12] * b[12])


def inverse(a):
    r = [a[c * 3 + k] for k in range(3) for c in range(3)]
    t = [-sum(r[k * 3 + c] * a[9 + c] for c in range(3)) / a[12] for k in range(3)]
    return (*r, *t, 1 / a[12])


class Skeleton(dict):
    """{bone name: world transform} of a skeleton nif."""
    def __init__(self, path):
        super().__init__()
        nif = niftex.Nif(path)
        local, parent = {}, {}
        for i in range(len(nif.blocks)):
            if nif.type_of(i) in ("NiNode", "BSFadeNode"):
                b = nif.blocks[i]
                o = 16 + 4 * struct.unpack_from("<I", b, 4)[0]
                v = struct.unpack_from("<13f", b, o)
                local[i] = (*v[3:12], *v[:3], v[12])
                n, = struct.unpack_from("<I", b, o + 56)
                for c in struct.unpack_from(f"<{n}i", b, o + 60):
                    parent[c] = i
        for i in local:
            xf, p = local[i], parent.get(i)
            while p is not None:
                xf, p = compose(local[p], xf), parent.get(p)
            self[node_name(nif, i)] = xf


def add_node(nif, name, world):
    """Append a NiNode below the root (block 0). -> block number"""
    r = niftex.Reader(nif.after_sizes)
    r.u32(); r.u32()
    for _ in nif.strings:
        r.sized()
    nif.strings.append(name)
    enc = [s.encode("cp1252") for s in nif.strings]
    nif.after_sizes = (struct.pack("<II", len(enc), max(map(len, enc)))
                       + b"".join(struct.pack("<I", len(e)) + e for e in enc) + nif.after_sizes[r.p:])
    new = len(nif.blocks)
    pos = nif.prefix.index(b"\n") + 10  # version 4, endian 1, user version 4
    nif.prefix = (nif.prefix[:pos] + struct.pack("<I", new + 1) + nif.prefix[pos + 4:]
                  + struct.pack("<H", nif.block_types.index("NiNode")))
    nif.type_index.append(nif.block_types.index("NiNode"))
    b = bytearray(struct.pack("<iIiI", len(enc) - 1, 0, -1, 14) + struct.pack("<13f", *world[9:12], *world[:9], world[12])
                  + struct.pack("<iII", -1, 0, 0))
    nif.blocks.append(b)
    nif.sizes.append(len(b))
    root = nif.blocks[0]
    o = 16 + 4 * struct.unpack_from("<I", root, 4)[0] + 56
    n, = struct.unpack_from("<I", root, o)
    struct.pack_into("<I", root, o, n + 1)
    root[o + 4 + 4 * n:o + 4 + 4 * n] = struct.pack("<i", new)
    nif.sizes[0] = len(root)
    return new


def to_skin(xf, v):
    """Point in bone space -> skin space (xf: 9 rotation, 3 translation, scale; skin -> bone)."""
    r, t, s = xf[:9], xf[9:12], xf[12]
    d = [v[k] - t[k] for k in range(3)]
    return [sum(r[k * 3 + c] * d[k] for k in range(3)) / s for c in range(3)]


def to_bone(xf, v):
    r, t, s = xf[:9], xf[9:12], xf[12]
    return [s * sum(r[k * 3 + c] * v[c] for c in range(3)) + t[k] for k in range(3)]


def targets(pos):
    """Body bones for a cloth bone at this bind position, best first (feet at z 0, left side x < 0)."""
    x, _, z = pos
    if z >= 88:
        return [SPINE2, SPINE1, PELVIS]
    if z >= 78:
        return [SPINE1, SPINE2, PELVIS]
    if z >= 70 or abs(x) < 3.5:
        return [PELVIS, SPINE1, SPINE2]
    return [L_THIGH if x < 0 else R_THIGH, PELVIS, SPINE2]


def rebind_bones(path, skeleton, swing=()):
    """Rebind in place. skeleton: Skeleton of the actor; swing: prefixes of the cloth bones that go to the skirt bones.
    -> {cloth bone: body bone}, {} = file not changed."""
    nif = niftex.Nif(path)
    nodes = {}
    for i in range(len(nif.blocks)):
        if nif.type_of(i) == "NiNode":
            nodes.setdefault(node_name(nif, i), i)
    skins, bind = [], {}
    for i in range(len(nif.blocks)):
        if not nif.type_of(i).endswith("SkinInstance"):
            continue
        data, _, _, count = struct.unpack_from("<iiiI", nif.blocks[i])
        refs = struct.unpack_from(f"<{count}i", nif.blocks[i], 16)
        sd = nif.blocks[data]
        n, has_weights = struct.unpack_from("<IB", sd, 52)
        if n != count:
            raise ValueError(f"{path}: bone counts differ")
        off = 57
        for k in range(n):
            xf = struct.unpack_from("<13f", sd, off)
            name = node_name(nif, refs[k])
            skins.append((i, k, sd, off, xf, name))
            if name in skeleton:
                bind.setdefault(name, xf)
            off += ENTRY + (6 * struct.unpack_from("<H", sd, off + 68)[0] if has_weights else 0)
    skirt = [b for b in skeleton if b.startswith("Skirt") and b[-2:].isdigit()]
    done = {}
    for i, k, sd, off, xf, name in skins:
        if name is None or name in skeleton or name.startswith("Bip01"):
            continue
        pos = to_skin(xf, (0, 0, 0))
        new = next((b for b in targets(pos) if b in bind and b in nodes), None)
        if skirt and PELVIS in bind and swing and name.startswith(tuple(swing)) and pos[2] < 80:
            new = min(skirt, key=lambda b: math.dist(skeleton[b][9:12], pos))
            if new not in nodes:
                nodes[new] = add_node(nif, new, skeleton[new])
            if new not in bind:  # skin -> pelvis -> world -> skirt bone
                bind[new] = compose(inverse(skeleton[new]), compose(skeleton[PELVIS], bind[PELVIS]))
        if new is None:
            raise ValueError(f"{path}: no body bone to take over {name}")
        center = to_bone(bind[new], to_skin(xf, struct.unpack_from("<3f", sd, off + 52)))
        struct.pack_into("<13f", sd, off, *bind[new])
        struct.pack_into("<3f", sd, off + 52, *center)
        struct.pack_into("<i", nif.blocks[i], 16 + 4 * k, nodes[new])
        done[name] = new
    if done:
        for i in range(len(nif.blocks)):  # collision-only shapes are of no use without physics
            if nif.type_of(i) == "BSTriShape" and (nif.shape_info(i)[0] or "").lower().startswith("virtual"):
                pos = 8 + 4 * struct.unpack_from("<I", nif.blocks[i], 4)[0] + 4
                struct.pack_into("<I", nif.blocks[i], pos, struct.unpack_from("<I", nif.blocks[i], pos)[0] | 1)
        nif.save(path)
    return done


# the stiff "basic" values: softer ones let the cloth swing into the body
CBPC = {1: (0.06, 0.03, 0.30, 4, 0.10), 2: (0.05, 0.03, 0.25, 6, 0.16), 3: (0.04, 0.02, 0.22, 8, 0.22)}
CBPC_REST = """timetick 12|linearX 0.4|linearY 0.6|linearZ 0.3|linearXspreadforceY 0.0|linearXspreadforceZ 0.0
linearYspreadforceX 0.0|linearYspreadforceZ 0.0|linearZspreadforceX 0.0|linearZspreadforceY 0.0
rotationalX {rot}|rotationalY 0.0|rotationalZ 0.0
linearXrotationX 0.0|linearXrotationY 1.0|linearXrotationZ 0.0|linearYrotationX 1.0|linearYrotationY 0.0
linearYrotationZ 0.0|linearZrotationX 1.0|linearZrotationY 0.0|linearZrotationZ 0.0|timeStep 0.80
collisionFriction 0.8|collisionPenetration 0.0|collisionMultipler 1.0|collisionMultiplerRot 1.0|collisionElastic 1
collisionXmaxOffset 100|collisionXminOffset -100|collisionYmaxOffset 100|collisionYminOffset -100
collisionZmaxOffset 100|collisionZminOffset -100"""


def write_cbpc(out, name, sides, actors):
    """CBPC config for the skirt bones. sides: letters of B F L R; actors: actor bases as "plugin|000000"."""
    folder = os.path.join(out, "SKSE", "Plugins")
    os.makedirs(folder, exist_ok=True)
    cond = " OR ".join(f"IsActorBase({a})" for a in actors)
    maps = [f"# {name}: cloth on the XPMSSE skirt bones, only for the actors that wear it", "[ConfigMap]"]
    vals = [f"# {name}: bounce settings for the aliases in CBPCMasterConfig_{name}.txt"]
    for side in sides:
        maps += ["<"] + [f"Skirt{side}Bone0{i}=SOSkirt{side}{i}={cond}" for i in CBPC] + [">"]
        for i, (st, st2, damp, off, rot) in CBPC.items():
            rows = [f"stiffness {st}", f"stiffness2 {st2}", f"damping {damp}"]
            for ax in "XYZ":
                rows += [f"{ax}maxoffset {off}", f"{ax}minoffset -{off}"]
            rows += CBPC_REST.format(rot=rot).replace("\n", "|").split("|")
            vals += [""] + [f"SOSkirt{side}{i}.{r}" for r in rows]
    for f, rows in ((f"CBPCMasterConfig_{name}.txt", maps), (f"CBPConfig_{name}.txt", vals)):
        with open(os.path.join(folder, f), "w", encoding="ascii", newline="\r\n") as fh:
            fh.write("\n".join(rows) + "\n")


def cloth_step(out, skeleton, cfg, report):
    """Whole post-processing step on a built mod folder: game meshes and the BodySlide sources of the same cloth.
    cfg: [{"meshes": [path parts], "bones": [prefixes], "npc": ["Plugin.esp:000000"]}]"""
    n, sides, actors = 0, set(), []
    for sub in ("meshes", os.path.join("CalienteTools", "BodySlide", "ShapeData")):
        n += rebind_tree(os.path.join(out, sub), skeleton, report, cfg, sides, sub != "meshes")
    for c in cfg:
        actors += [x.replace(":", "|").replace("Skyrim.esm|", "00") for x in c["npc"]]
    if sides:
        write_cbpc(out, "SpouseOutfits", sorted(sides), actors)
    return n


def rebind_tree(root, skeleton, report, cfg=(), sides=None, only_cfg=False):
    n = 0
    for d, _, files in os.walk(root):
        for f in files:
            if f.lower().endswith(".nif"):
                p = os.path.join(d, f)
                rel = os.path.relpath(p, root).lower()
                swing = [b for c in cfg if any(m.lower() in rel for m in c["meshes"]) for b in c["bones"]]
                if only_cfg and not swing:
                    continue
                try:
                    done = rebind_bones(p, skeleton, swing)
                except (ValueError, IndexError, struct.error) as ex:
                    report.append(f"cloth bones not rebound: {os.path.relpath(p, root)}: {ex}")
                    continue
                if done:
                    n += 1
                    if sides is not None:
                        sides.update(b[5] for b in done.values() if b.startswith("Skirt"))
                    report.append(f"cloth bones rebound ({len(done)}): {os.path.relpath(p, root)}")
    return n
