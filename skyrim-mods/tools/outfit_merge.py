"""Merge outfit mods into one plugin: copy the records an outfit list uses, and their assets.

Used by build_spouse_outfits.py --merge. Given the outfit pieces and items that come from outfit mods,
it copies into the output plugin, with new FormIDs:
  - the ARMO pieces, their ARMA addons, TXST texture sets, mod-defined KYWD keywords,
  - WEAP/STAT/MISC records the outfit mods define (weapons that come with an outfit, 1st person models),
  - the temper recipes (COBJ at the armor table / sharpening wheel) of every copied item.
FormIDs that point into vanilla or any plugin that is not merged stay as they are (that plugin becomes a master).
A reference to a merged plugin's record of a type that is not copied (ENCH, ARTO, sound, ...) is dropped and
reported: the item keeps working without its enchantment or effect.

Record versions: the last plugin in the load order that overrides a record wins (3BA conversion plugins
override the original mod's ARMA this way).

Assets: meshes (ARMO/ARMA/WEAP/STAT models, _0/_1 weight pairs, .tri morph files named inside the NIF) and
textures (TXST, inside the NIF) are looked up through MO2 like the game does: highest-priority enabled mod
first, then overwrite. Only files whose winning mod is one of the "asset mods" (the outfit mods, BodySlide
output, the texture-optimized mod) are copied; files from other mods (body skin, replacers) or from BSA
archives are reported and left alone. BodySlide projects (CalienteTools) of the asset mods are copied too,
so BodySlide still builds the outfits with the original mods disabled.
"""
import html
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bsa  # noqa: E402
import esp  # noqa: E402

VANILLA = {"skyrim.esm", "update.esm", "dawnguard.esm", "hearthfires.esm", "dragonborn.esm"}
TEMPER_BENCHES = {0x0ADB78, 0x088108}  # Skyrim.esm: CraftingSmithingArmorTable, CraftingSmithingSharpeningWheel
COPY_TYPES = ("KYWD", "TXST", "STAT", "MISC", "ARMA", "ARMO", "WEAP", "COBJ")
SCAN_TYPES = set(COPY_TYPES) | {"OTFT"}

# Subrecords holding FormIDs, per record type: "all" = the whole field is FormIDs, int = one FormID at that offset.
REFS = {
    "ARMO": {"EITM": "all", "ETYP": "all", "BIDS": "all", "BAMT": "all", "YNAM": "all", "ZNAM": "all",
             "RNAM": "all", "KWDA": "all", "MODL": "all", "TNAM": "all"},
    "ARMA": {"RNAM": "all", "MODL": "all", "NAM0": "all", "NAM1": "all", "NAM2": "all", "NAM3": "all",
             "SNDD": "all", "ONAM": "all"},
    "WEAP": {"EITM": "all", "ETYP": "all", "BIDS": "all", "BAMT": "all", "YNAM": "all", "ZNAM": "all",
             "KWDA": "all", "INAM": "all", "WNAM": "all", "TNAM": "all", "NAM9": "all", "NAM8": "all",
             "SNAM": "all", "XNAM": "all", "NAM7": "all", "UNAM": "all", "CNAM": "all", "CRDT": 16},
    "STAT": {"DNAM": 4},
    "MISC": {"YNAM": "all", "ZNAM": "all", "KWDA": "all"},
    "COBJ": {"CNTO": 0, "CNAM": "all", "BNAM": "all"},
    "TXST": {}, "KYWD": {},
}
ALT_TEXTURES = {"MO2S", "MO3S", "MO4S", "MO5S", "MODS"}
# a dropped field takes its companion with it
COMPANION = {"EITM": "EAMT"}
# CTDA functions whose parameter 1 is a form
CTDA_FORM_FUNCS = {47, 72, 182, 448, 560, 682}
MESH_PATHS = {"ARMO": ("MOD2", "MOD4"), "ARMA": ("MOD2", "MOD3", "MOD4", "MOD5"), "WEAP": ("MODL",),
              "STAT": ("MODL",), "MISC": ("MODL",)}
TEXTURE_PATHS = {"TXST": tuple(f"TX0{i}" for i in range(8))}
DDS_RE = re.compile(rb"[\w \-\.\\/\(\)\[\]',&+!#~]+\.dds", re.I)
TRI_RE = re.compile(rb"[\w \-\.\\/\(\)\[\]',&+!#~]+\.tri", re.I)


class MergeError(Exception):
    pass


def norm(path):
    return path.replace("/", "\\").strip("\\").lower()


def zstr(s):
    return s.encode("cp1252") + b"\0"


def sub(t, data):
    if len(data) > 0xFFFF:
        return b"XXXX" + struct.pack("<HI", 4, len(data)) + t.encode() + struct.pack("<H", 0) + data
    return t.encode() + struct.pack("<H", len(data)) + data


def record(t, formid, data, flags=0, version=44):
    return t.encode() + struct.pack("<IIIHHHH", len(data), flags & ~0x40000, formid, 0, 0, version, 0) + data


class Rec:
    """One record version: its plugin's master list says which plugin each FormID belongs to."""

    def __init__(self, t, fid, flags, body, plugin, masters, version=44):
        self.version = version  # must be kept: the game reads MODT/BODT by the record's form version
        self.t, self.flags, self.plugin, self.masters = t, flags, plugin, masters
        self.subs = [[st, d] for st, d in esp.subrecords(body)]
        self.key = self.owner(fid)

    def owner(self, fid):
        """FormID as written in this record -> (plugin name lowercased, local id)."""
        i = fid >> 24
        name = self.masters[i] if i < len(self.masters) else self.plugin
        return name.lower(), fid & 0xFFFFFF

    def get(self, st):
        return next((d for s, d in self.subs if s == st), None)

    def edid(self):
        d = self.get("EDID")
        return d.rstrip(b"\0").decode("cp1252", "replace") if d else "?"


class Plugins:
    """Every enabled plugin (MO2 + Data), the load order, and record lookup with overrides resolved."""

    def __init__(self, paths, order):
        self.paths = paths  # name.lower() -> file path
        self.order = order  # enabled plugin names lowercased, load order
        self.names = {k: os.path.basename(v) for k, v in paths.items()}
        self.masters_of = {}
        self.records = {}  # (plugin, local) -> winning Rec

    def masters(self, name):
        if name not in self.masters_of:
            raw = open(self.paths[name], "rb").read(1 << 16)
            hsize, = struct.unpack_from("<I", raw, 4)
            if hsize + 24 > len(raw):
                raw = open(self.paths[name], "rb").read(hsize + 24)
            self.masters_of[name] = [s[:-1].decode("cp1252").lower() for t, s in esp.subrecords(raw[24:24 + hsize])
                                     if t == "MAST"]
        return self.masters_of[name]

    def load(self, merged):
        """Read the merged plugins and every enabled plugin that overrides them, in load order."""
        merged = set(merged)
        readers = [p for p in self.order if p in self.paths and (p in merged or set(self.masters(p)) & merged)]
        for p in readers:
            masters, _, recs = esp.load(self.paths[p])
            versions = esp.versions(self.paths[p])
            for t, fid, flags, body in recs:
                if t not in SCAN_TYPES:
                    continue
                r = Rec(t, fid, flags, body, p, [m.lower() for m in masters], versions[fid])
                if r.key[0] in merged:
                    self.records[r.key] = r  # later in load order wins
        return readers


class Merger:
    def __init__(self, plugins, merged, out_plugin, report):
        self.pl = plugins
        self.merged = {m.lower() for m in merged}
        self.out = out_plugin
        self.report = report  # list of strings
        self.keep = {}  # (plugin, local) -> Rec, in copy order
        self.new_ids = {}  # (plugin, local) -> local id in our plugin
        self.externals = set()

    # ---- which records to copy -------------------------------------------------
    def want(self, key, why):
        """Mark a record of a merged plugin (and what it references) for copying. Returns False if unsupported."""
        if key in self.keep:
            return True
        r = self.pl.records.get(key)
        if r is None:
            raise MergeError(f"{why}: {key[0]} {key[1]:06X} not found")
        if r.t not in COPY_TYPES:
            return False
        self.keep[key] = r
        for st, d in r.subs:
            for fid in self.field_refs(r, st, d):
                k = r.owner(fid)
                if k[0] in self.merged and k not in self.keep:
                    if k in self.pl.records and self.pl.records[k].t in COPY_TYPES:
                        self.want(k, f"{r.edid()} {st}")
        return True

    def field_refs(self, r, st, d):
        spec = REFS.get(r.t, {}).get(st)
        if st in ALT_TEXTURES:
            return [fid for _, fid in alt_entries(d)]
        if spec == "all" and len(d) % 4 == 0:
            return [x for x in struct.unpack(f"<{len(d) // 4}I", d) if x]
        if isinstance(spec, int) and len(d) >= spec + 4:
            x, = struct.unpack_from("<I", d, spec)
            return [x] if x else []
        if st == "CTDA" and len(d) >= 32:
            return [x for x in ctda_forms(d) if x]
        return []

    def add_tempers(self):
        """Temper recipes of every copied item (COBJ in a merged plugin, armor table / sharpening wheel)."""
        items = {k for k, r in self.keep.items() if r.t in ("ARMO", "WEAP")}
        for key, r in list(self.pl.records.items()):
            if r.t != "COBJ":
                continue
            cnam, bnam = r.get("CNAM"), r.get("BNAM")
            if not cnam or not bnam:
                continue
            bench = r.owner(struct.unpack("<I", bnam)[0])
            if bench[0] != "skyrim.esm" or bench[1] not in TEMPER_BENCHES:
                continue
            if r.owner(struct.unpack("<I", cnam)[0]) in items:
                self.want(key, "temper")

    # ---- writing ---------------------------------------------------------------
    def allocate(self, first, old=None):
        """old: {(type, EDID lowercase): local id} of the last build: records it knows keep their id, the rest goes
        to the end (ids of dropped records are not given out again)."""
        order = sorted(self.keep, key=lambda k: (COPY_TYPES.index(self.keep[k].t), k))
        self.keep = {k: self.keep[k] for k in order}
        old, seen, rest = old or {}, {}, []
        for k in order:
            e = (self.keep[k].edid() or "").lower()
            seen[e] = seen.get(e, 0) + 1
            known = old.get((self.keep[k].t, e if seen[e] == 1 else f"{e}_{seen[e]}")) if e else None
            if known is None:
                rest.append(k)
            else:
                self.new_ids[k] = known
        first = max([first - 1, *old.values()]) + 1
        for i, k in enumerate(rest):
            self.new_ids[k] = first + i
        return first + len(rest)

    def mapper(self, midx):
        """(plugin, local) -> FormID in our plugin's numbering. None = unsupported (drop)."""
        own = len(midx) << 24

        def fix(key):
            if key in self.new_ids:
                return own | self.new_ids[key]
            if key[0] in self.merged:
                return None
            if key[0] not in midx:
                raise MergeError(f"master {key[0]} missing from the master list")
            return midx[key[0]] << 24 | key[1]
        return fix

    def external_refs(self):
        """Plugins (not merged) that copied records point at: they become masters."""
        out = set()
        for r in self.keep.values():
            for st, d in r.subs:
                for fid in self.field_refs(r, st, d):
                    k = r.owner(fid)
                    if k[0] not in self.merged:
                        out.add(k[0])
        return out

    def write_record(self, key, fix, heavy_keys, armor_kw):
        r = self.keep[key]
        out, drop = [], set()
        label = f"{r.t} {r.edid()} ({self.pl.names.get(key[0], key[0])} {key[1]:06X})"
        for st, d in r.subs:
            if st == "VMAD":
                self.report.append(f"{label}: scripts (VMAD) dropped")
                continue
            spec = REFS[r.t].get(st)
            if st in ALT_TEXTURES:
                ents = alt_entries(d)
                nd = bytearray(d)
                for pos, fid in ents:
                    v = fix(r.owner(fid)) if fid else 0
                    if v is None:
                        self.report.append(f"{label}: {st} alternate texture dropped (not copied)")
                        v = 0
                    struct.pack_into("<I", nd, pos, v)
                d = bytes(nd)
            elif spec == "all" and len(d) % 4 == 0 and len(d):
                vals = []
                for x in struct.unpack(f"<{len(d) // 4}I", d):
                    v = fix(r.owner(x)) if x else 0
                    if v is None:
                        tgt = self.pl.records.get(r.owner(x))
                        self.report.append(f"{label}: {st} -> {tgt.t if tgt else '?'} "
                                           f"{tgt.edid() if tgt else ''} of a merged plugin, not copied: dropped")
                        continue
                    vals.append(v)
                if not vals:
                    drop.add(st)
                    drop.add(COMPANION.get(st, ""))
                    continue
                d = struct.pack(f"<{len(vals)}I", *vals)
            elif isinstance(spec, int) and len(d) >= spec + 4:
                x, = struct.unpack_from("<I", d, spec)
                v = fix(r.owner(x)) if x else 0
                if v is None:
                    if r.t == "COBJ":
                        self.report.append(f"{label}: component not copied, recipe skipped")
                        return None
                    self.report.append(f"{label}: {st} reference dropped")
                    v = 0
                d = d[:spec] + struct.pack("<I", v) + d[spec + 4:]
            elif st == "CTDA" and len(d) >= 32:
                d = ctda_fix(d, lambda x: fix(r.owner(x)))
                if d is None:
                    self.report.append(f"{label}: condition on a record that is not copied, recipe skipped")
                    return None
            out.append([st, d])
        out = [s for s in out if s[0] not in drop]
        if r.t == "COBJ":  # component count must match the CNTO entries
            for s in out:
                if s[0] == "COCT":
                    s[1] = struct.pack("<I", sum(1 for x in out if x[0] == "CNTO"))
        if "KWDA" in drop or any(s[0] == "KWDA" for s in out):
            n = next((len(s[1]) // 4 for s in out if s[0] == "KWDA"), 0)
            out = [s if s[0] != "KSIZ" else ["KSIZ", struct.pack("<I", n)] for s in out if s[0] != "KSIZ" or n]
        if key in heavy_keys:
            out = make_heavy(out, *armor_kw)
        return out, r.flags

    def build_records(self, midx, heavy_keys, add_slots=None):
        """Bytes of every copied record, grouped by type. heavy_keys: ARMO keys to turn into heavy armor.
        add_slots: {ARMO key: [biped slots, 30-61]} the author forgot (e.g. 37 on armor with shoes: bare feet show);
        a negative number takes the slot away (-37: the piece no longer fills the feet slot, other boots can go on)."""
        fix = self.mapper(midx)
        sky = midx["skyrim.esm"] << 24
        armor_kw = (sky | 0x06BBD3, sky | 0x06BBD2)  # ArmorLight, ArmorHeavy
        groups, seen_edid = {}, {}
        own = len(midx) << 24
        add_slots = dict(add_slots or {})
        for key, nums in list(add_slots.items()):  # a slot taken away goes off the piece's models (ARMA) too,
            r = self.keep.get(key)                  # else the model still fills it and hides other boots; give such
            #                                         a piece another free slot as well: a model with no slot is not drawn
            if r is None or r.t != "ARMO" or not any(n < 0 for n in nums):
                continue
            for st, d in r.subs:
                if st == "MODL" and len(d) == 4:
                    ak = r.owner(struct.unpack("<I", d)[0])
                    if ak in self.keep and self.keep[ak].t == "ARMA":
                        add_slots[ak] = add_slots.get(ak, []) + list(nums)  # the moved-to slot too
        for key in self.keep:
            res = self.write_record(key, fix, heavy_keys, armor_kw)
            if res is None:
                continue
            subs, flags = res
            r = self.keep[key]
            for s in subs:
                if s[0] in ("BOD2", "BODT") and key in (add_slots or {}):
                    bits = struct.unpack_from("<I", s[1])[0]
                    for n in add_slots[key]:
                        if n < 0:
                            bits &= ~(1 << -n - 30)
                        else:
                            bits |= 1 << n - 30
                    s[1] = struct.pack("<I", bits) + s[1][4:]
            for s in subs:  # editor IDs stay unique inside our plugin
                if s[0] == "EDID":
                    e = s[1].rstrip(b"\0").decode("cp1252", "replace")
                    n = seen_edid.get(e.lower(), 0)
                    seen_edid[e.lower()] = n + 1
                    if n:
                        s[1] = zstr(f"{e}_{n + 1}")
            data = b"".join(sub(st, d) for st, d in subs)
            groups.setdefault(r.t, []).append(record(r.t, own | self.new_ids[key], data, flags, r.version))
        return groups

    # ---- assets ----------------------------------------------------------------
    def asset_paths(self):
        meshes, textures = set(), set()
        for r in self.keep.values():
            for st in MESH_PATHS.get(r.t, ()):
                d = r.get(st)
                if d and d.strip(b"\0"):
                    meshes.add(norm(d.rstrip(b"\0").decode("cp1252")))
            for st in TEXTURE_PATHS.get(r.t, ()):
                d = r.get(st)
                if d and d.strip(b"\0"):
                    textures.add(norm(d.rstrip(b"\0").decode("cp1252")))
        return meshes, textures


def alt_entries(d):
    """MO*S / MODS alternate textures: count, then (name len, name, TXST FormID, index). -> [(pos, fid)]"""
    if len(d) < 4:
        return []
    n, = struct.unpack_from("<I", d)
    p, out = 4, []
    for _ in range(n):
        ln, = struct.unpack_from("<I", d, p)
        p += 4 + ln
        out.append((p, struct.unpack_from("<I", d, p)[0]))
        p += 8
    return out


def ctda_forms(d):
    flags = d[0]
    func, = struct.unpack_from("<H", d, 8)
    out = []
    if flags & 0x04:  # compare to a global
        out.append(struct.unpack_from("<I", d, 4)[0])
    if func in CTDA_FORM_FUNCS:
        out.append(struct.unpack_from("<I", d, 12)[0])
    run_on, ref = struct.unpack_from("<II", d, 20)
    if run_on == 2:
        out.append(ref)
    return out


def ctda_fix(d, fix):
    d = bytearray(d)
    flags = d[0]
    func, = struct.unpack_from("<H", d, 8)
    spots = []
    if flags & 0x04:
        spots.append(4)
    if func in CTDA_FORM_FUNCS:
        spots.append(12)
    if struct.unpack_from("<I", d, 20)[0] == 2:
        spots.append(24)
    for pos in spots:
        x, = struct.unpack_from("<I", d, pos)
        if x:
            v = fix(x)
            if v is None:
                return None
            struct.pack_into("<I", d, pos, v)
    return bytes(d)


def make_heavy(subs, light, heavy):
    """BOD2 armor type -> Heavy, keyword ArmorLight -> ArmorHeavy."""
    out = []
    for st, d in subs:
        if st == "BOD2" and len(d) >= 8:
            d = d[:4] + struct.pack("<I", 1) + d[8:]
        elif st == "BODT" and len(d) >= 12:  # older layout: slots, flags, armor type
            d = d[:8] + struct.pack("<I", 1) + d[12:]
        out.append([st, d])
    kw = next((s for s in out if s[0] == "KWDA"), None)
    ids = [x for x in (struct.unpack(f"<{len(kw[1]) // 4}I", kw[1]) if kw else ()) if x not in (light, heavy)]
    ids.append(heavy)
    if kw:
        kw[1] = struct.pack(f"<{len(ids)}I", *ids)
        for s in out:
            if s[0] == "KSIZ":
                s[1] = struct.pack("<I", len(ids))
    else:
        i = next((i for i, s in enumerate(out) if s[0] in ("DESC", "MODL", "DATA")), len(out))
        out[i:i] = [["KSIZ", struct.pack("<I", 1)], ["KWDA", struct.pack("<I", heavy)]]
    return out


# ---- MO2 virtual file system ----------------------------------------------------------

class VFS:
    """Files as the game sees them through MO2: loose files (overwrite, then enabled mods by priority) win over
    files packed in a mod's .bsa archives (higher-priority mod's archive wins among archives)."""

    def __init__(self, mo2, profile):
        self.mo2 = mo2
        self.mods = []  # (name, dir), highest priority first
        lines = open(os.path.join(mo2, "profiles", profile, "modlist.txt"), encoding="utf-8").read().splitlines()
        for line in lines:
            if line.startswith("+"):
                d = os.path.join(mo2, "mods", line[1:])
                if os.path.isdir(d):
                    self.mods.append((line[1:], d))
        self.lines = lines
        self.index = None

    def separator_mods(self, separator):
        """Enabled mods under an MO2 separator (modlist.txt lists them above the separator line)."""
        out, cur = [], []
        for line in self.lines:
            if line.endswith("_separator"):
                if line[1:-len("_separator")] == separator:
                    return [m[1:] for m in cur if m.startswith("+")]
                cur = []
            elif line[:1] in "+-":
                cur.append(line)
        raise MergeError(f"MO2 separator not found: {separator}")

    def plugin_mods(self, plugins):
        """Enabled mods that hold one of these plugins (lowercase names), wherever they sit in the mod list."""
        return [name for name, root in self.mods if any(f.lower() in plugins for f in os.listdir(root))]

    def build(self, prefixes=("meshes", "textures")):
        """relative path (lowercase) -> (mod name, real path); highest priority wins."""
        self.index = {}
        roots = [("overwrite", os.path.join(self.mo2, "overwrite"))] + self.mods
        for name, root in reversed(roots):  # lowest first, higher priority overwrites
            for top in os.listdir(root) if os.path.isdir(root) else ():
                if top.lower() not in prefixes:
                    continue
                for dp, _, files in os.walk(os.path.join(root, top)):
                    rel = os.path.relpath(dp, root)
                    for f in files:
                        self.index[norm(os.path.join(rel, f))] = (name, os.path.join(dp, f))
        self.roots = dict(roots)
        self.archives = {}
        for name, root in reversed(self.mods):
            for f in sorted(os.listdir(root)):
                if not f.lower().endswith(".bsa"):
                    continue
                path = os.path.join(root, f)
                try:
                    _, _, _, entries = bsa.read_bsa(path)
                except (AssertionError, OSError, struct.error):
                    continue
                for e in entries:
                    rel = norm(e[0] + "\\" + e[1])
                    if rel.split("\\", 1)[0] in prefixes and not (rel in self.index and
                                                                   not isinstance(self.index[rel][1], tuple)):
                        self.index[rel] = (name, (path, e))

    def find(self, rel):
        if self.index is None:
            self.build()
        return self.index.get(norm(rel))

    def real_rel(self, mod, real):
        """Path of a file inside its mod, with the mod's own letter case."""
        if isinstance(real, tuple):  # (archive, entry)
            e = real[1]
            return os.path.join(*(e[0] + "\\" + e[1]).split("\\"))
        return os.path.relpath(real, self.roots[mod])

    @staticmethod
    def read(real):
        if isinstance(real, tuple):
            path, e = real
            f, compressed, embed, _ = bsa.read_bsa(path)
            with f:
                f.seek(0)
                return bsa.get(f, compressed, embed, e)
        return open(real, "rb").read()


def mesh_variants(rel):
    """meshes\\a\\b_1.nif -> also b_0.nif (and the reverse): the engine uses both for the weight slider."""
    base, ext = os.path.splitext(rel)
    out = {rel}
    if base.endswith(("_0", "_1")):
        out |= {base[:-2] + "_0" + ext, base[:-2] + "_1" + ext}
    return out


def sized_strings(raw, rx):
    """Matches of rx that are whole NIF strings (u32 length right before the text); the character class
    could also take in a length byte, so the start is where the length prefix fits."""
    out = set()
    for m in rx.finditer(raw):
        e = m.end()
        for s in range(max(m.start(), 4), e - 4):
            if struct.unpack_from("<I", raw, s - 4)[0] == e - s:
                out.add(norm(raw[s:e].decode("cp1252", "replace")))
                break
    return out


def nif_assets(raw):
    return sized_strings(raw, DDS_RE), sized_strings(raw, TRI_RE)


def with_prefix(rel, top):
    rel = norm(rel)
    i = rel.find(top + "\\")
    if i > 0:  # "data\textures\..." or absolute
        rel = rel[i:]
    return rel if rel.startswith(top + "\\") else f"{top}\\{rel}"


def game_files(data):
    """Relative paths (lowercase) packed in the game's own .bsa archives."""
    out = set()
    for f in sorted(os.listdir(data)):
        if f.lower().endswith(".bsa"):
            try:
                entries = bsa.read_bsa(os.path.join(data, f))[3]
            except (AssertionError, OSError, struct.error):
                continue
            out |= {norm(e[0] + "\\" + e[1]) for e in entries}
    return out


def collect_assets(vfs, mesh_paths, texture_paths, asset_mods, report, game=frozenset()):
    """-> {relative path (lowercase, backslashes): (source file, path inside its mod)} to copy; reports the rest.
    Paths in `game` (the game's own files: body, vanilla armor) are never copied: a copy would hide the user's
    replacers and later BodySlide builds of them."""
    copy, skipped, missing, own = {}, {}, set(), set()

    def take(rel):
        hit = vfs.find(rel)
        if hit is None:
            missing.add(rel)
            return None
        mod, real = hit
        if mod not in asset_mods:
            skipped.setdefault(mod, set()).add(rel)
            return None
        if rel in game:
            own.add(rel)
            return None
        copy[rel] = (real, vfs.real_rel(mod, real))
        return real

    textures = {with_prefix(t, "textures") for t in texture_paths}
    for m in sorted(mesh_paths):
        for rel in sorted(mesh_variants(with_prefix(m, "meshes"))):
            real = take(rel)
            if real and rel.endswith(".nif"):
                tex, tri = nif_assets(vfs.read(real))
                textures |= {with_prefix(t, "textures") for t in tex}
                for t in tri:
                    take(with_prefix(t, "meshes"))
    for t in sorted(textures):
        take(t)
    for mod, files in sorted(skipped.items()):
        report.append(f"assets from {mod} (not an asset mod) left out: {len(files)} file(s), e.g. {sorted(files)[0]}")
    if own:
        report.append(f"{len(own)} file(s) at a path of the base game left out: " + ", ".join(sorted(own)))
    if missing:
        report.append(f"{len(missing)} file(s) not found loose (vanilla/BSA, or missing): "
                      + ", ".join(sorted(missing)[:8]) + (" ..." if len(missing) > 8 else ""))
    return copy


def used_slider_sets(osp, used):
    """Text of a .osp with only the sets whose output mesh is in used (paths, lowercase) -> (text, data folders)"""
    folders = set()

    def keep(m):
        tag = {t: html.unescape(v) for t, v in re.findall(r"<(DataFolder|OutputPath|OutputFile)\b[^>]*>([^<]*)<", m[0])}
        base = norm(tag.get("OutputPath", "") + "\\" + tag.get("OutputFile", ""))
        if not any(base + x in used for x in ("_1.nif", "_0.nif", ".nif")):
            return ""
        folders.add(tag.get("DataFolder", "").lower())
        return m[0]
    return re.sub(r"[ \t]*<SliderSet name=.*?</SliderSet>\s*?\n", keep, osp, flags=re.S), folders


def copy_bodyslide(vfs, asset_mods, out_dir, skip_words=(), only_used=(), used=frozenset()):
    """CalienteTools (BodySlide projects + shape data) of every asset mod -> out_dir. Files or folders whose
    name holds one of skip_words (other body types: BHUNP, UBE...) are left out. From the mods in only_used (big
    sets with many variants) only the projects of the meshes in used are copied. Returns file count."""
    n = 0
    skip = [w.lower() for w in skip_words]
    for name, root in vfs.mods:
        if name not in asset_mods:
            continue
        src = next((os.path.join(root, d) for d in os.listdir(root) if d.lower() == "calientetools"), None)
        if not src:
            continue
        if name in only_used:
            base, folders = os.path.join(src, "BodySlide"), set()
            out = os.path.join(out_dir, "CalienteTools", "BodySlide")
            os.makedirs(os.path.join(out, "SliderSets"), exist_ok=True)
            for f in os.listdir(os.path.join(base, "SliderSets")):
                with open(os.path.join(base, "SliderSets", f), encoding="utf-8-sig", newline="") as fh:
                    text, found = used_slider_sets(fh.read(), used)
                if found:
                    folders |= found
                    with open(os.path.join(out, "SliderSets", f), "w", encoding="utf-8", newline="") as fh:
                        fh.write(text)
                    n += 1
            for d in os.listdir(os.path.join(base, "ShapeData")):
                if d.lower() in folders:
                    for f in os.listdir(os.path.join(base, "ShapeData", d)):
                        if f.lower().endswith((".nif", ".osd", ".bsd")):
                            os.makedirs(os.path.join(out, "ShapeData", d), exist_ok=True)
                            shutil.copy2(os.path.join(base, "ShapeData", d, f), os.path.join(out, "ShapeData", d, f))
                            n += 1
            continue
        for dp, dirs, files in os.walk(src):
            dirs[:] = [d for d in dirs if not any(w in d.lower() for w in skip)]
            files = [f for f in files if not any(w in f.lower() for w in skip)]
            dst = os.path.join(out_dir, "CalienteTools", os.path.relpath(dp, src))
            os.makedirs(dst, exist_ok=True)
            for f in files:
                shutil.copy2(os.path.join(dp, f), os.path.join(dst, f))
                n += 1
    return n


# ---- textures ------------------------------------------------------------------------

DXGI = {71: "BC1_UNORM", 72: "BC1_UNORM_SRGB", 74: "BC2_UNORM", 75: "BC2_UNORM_SRGB", 77: "BC3_UNORM",
        78: "BC3_UNORM_SRGB", 80: "BC4_UNORM", 81: "BC4_SNORM", 83: "BC5_UNORM", 84: "BC5_SNORM",
        95: "BC6H_UF16", 98: "BC7_UNORM", 99: "BC7_UNORM_SRGB", 28: "R8G8B8A8_UNORM", 87: "B8G8R8A8_UNORM",
        88: "B8G8R8X8_UNORM"}
FOURCC = {b"DXT1": "BC1_UNORM", b"DXT3": "BC2_UNORM", b"DXT5": "BC3_UNORM", b"ATI1": "BC4_UNORM",
          b"BC4U": "BC4_UNORM", b"ATI2": "BC5_UNORM", b"BC5U": "BC5_UNORM"}


def dds_info(path):
    """-> (width, height, mip count, texconv format name or None)."""
    h = open(path, "rb").read(148)
    if h[:4] != b"DDS ":
        return None
    height, width = struct.unpack_from("<II", h, 12)
    mips, = struct.unpack_from("<I", h, 28)
    pf_flags, = struct.unpack_from("<I", h, 80)
    fourcc = h[84:88]
    fmt = None
    if pf_flags & 0x4:
        fmt = DXGI.get(struct.unpack_from("<I", h, 128)[0]) if fourcc == b"DX10" else FOURCC.get(fourcc)
    elif pf_flags & 0x40:
        bits, rmask = struct.unpack_from("<II", h, 88)
        if bits == 32:
            fmt = "R8G8B8A8_UNORM" if rmask == 0xFF else "B8G8R8A8_UNORM"
    return width, height, max(mips, 1), fmt


CACHE_NAME = "asset_cache.json"


def source_ident(src, vfs):
    """What a copied file was made from: loose path + size + mtime, or the archive it sits in + its entry."""
    if isinstance(src, tuple):
        arc = src[0] if isinstance(src[0], str) and os.path.exists(src[0]) else None
        st = os.stat(arc) if arc else None
        return ["bsa", repr(src), st.st_size if st else 0, st.st_mtime_ns if st else 0]
    st = os.stat(src)
    return [os.path.normcase(os.path.abspath(src)), st.st_size, st.st_mtime_ns]


def load_asset_cache(folder, cfg):
    """{inside path lowercase: source ident} of an earlier build, if its texture settings were the same."""
    import json
    try:
        d = json.load(open(os.path.join(folder, CACHE_NAME), encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return d.get("files", {}) if d.get("texture_settings") == cfg else {}


def save_asset_cache(folder, cfg, files):
    import json
    json.dump({"texture_settings": cfg, "files": files}, open(os.path.join(folder, CACHE_NAME), "w", encoding="utf-8"))


def shrink_textures(files, out_dir, texconv, limit, small_limit, small_words, report):
    """Shrink copied .dds files bigger than the limit (keeps format, full mip chain)."""
    done = 0
    for rel, (_, inside) in sorted(files.items()):
        if not rel.endswith(".dds"):
            continue
        path = os.path.join(out_dir, inside)
        info = dds_info(path)
        if not info:
            continue
        w, h, _, fmt = info
        cap = small_limit if any(k in os.path.basename(rel) for k in small_words) else limit
        if max(w, h) <= cap:
            continue
        if fmt is None:
            report.append(f"texture format not handled, left at {w}x{h}: {rel}")
            continue
        scale = cap / max(w, h)
        nw, nh = max(1, int(w * scale)), max(1, int(h * scale))
        mips = max(nw, nh).bit_length()  # texconv -m 0 fails on files that already have mips
        with tempfile.TemporaryDirectory() as tmp:
            # -sepalpha: resize alpha apart from color; otherwise color goes black where alpha (gloss) is near 0
            cmd = [texconv, "-nologo", "-y", "-sepalpha", "-w", str(nw), "-h", str(nh), "-m", str(mips), "-f", fmt,
                   "-o", tmp, path]
            res = subprocess.run(cmd, capture_output=True, text=True)
            out = os.path.join(tmp, os.path.basename(path))
            if res.returncode or not os.path.exists(out):
                report.append(f"texconv failed on {rel}: {res.stdout.strip()[-200:]} {res.stderr.strip()[-200:]}")
                continue
            shutil.move(out, path)
        done += 1
    return done


# ---- high heels ----------------------------------------------------------------------

def nif_heel(path):
    """Height RaceMenu's high-heel system lifts the actor by for this mesh: NiFloatExtraData "HH_OFFSET"
    or NiStringExtraData "SDTA" (JSON with "pos": [x, y, z]). 0.0 = flat."""
    import json
    import niftex
    nif = niftex.Nif(path)
    best = 0.0
    for i in range(len(nif.blocks)):
        t = nif.type_of(i)
        if t not in ("NiFloatExtraData", "NiStringExtraData"):
            continue
        name_idx, = struct.unpack_from("<i", nif.blocks[i], 0)
        name = (nif.string(name_idx) or "").lower()
        if t == "NiFloatExtraData" and name == "hh_offset":
            best = max(best, struct.unpack_from("<f", nif.blocks[i], 4)[0])
        elif t == "NiStringExtraData" and name == "sdta":
            val = nif.string(struct.unpack_from("<i", nif.blocks[i], 4)[0]) or ""
            try:
                for e in json.loads(val):
                    if isinstance(e, dict) and e.get("pos"):
                        best = max(best, float(e["pos"][2]))
            except (ValueError, TypeError, IndexError):
                pass
    return best


def strip_heels(path):
    """Neutralise RaceMenu high-heel markers in a .nif in place. The header string "HH_OFFSET" / "SDTA" is renamed to
    "XX_OFFSET" / "XDTA" (same length, so nothing else moves) and HH_OFFSET values are set to 0. Blocks keep valid
    names: an unnamed extra data block (string index -1) is unusual and may not be safe in the game.
    Returns the heel height that was removed (0.0 = nothing to do)."""
    import re
    import niftex
    try:
        with open(path, "rb") as f:
            up = f.read().upper()
        if b"HH_OFFSET" not in up and b"SDTA" not in up:
            return 0.0
        h = nif_heel(path)
        nif = niftex.Nif(path)
    except (ValueError, OSError, struct.error):
        return 0.0
    for i in range(len(nif.blocks)):
        if nif.type_of(i) == "NiFloatExtraData":
            name = (nif.string(struct.unpack_from("<i", nif.blocks[i], 0)[0]) or "").lower()
            if name == "hh_offset":
                struct.pack_into("<f", nif.blocks[i], 4, 0.0)
    hdr = bytes(nif.after_sizes)
    hdr2 = re.sub(rb"(?i)\x09\x00\x00\x00HH_OFFSET", b"\x09\x00\x00\x00XX_OFFSET", hdr)
    hdr2 = re.sub(rb"(?i)\x04\x00\x00\x00SDTA", b"\x04\x00\x00\x00XDTA", hdr2)
    if hdr2 == hdr:
        return 0.0
    nif.after_sizes = hdr2
    nif.save(path)
    return h


def strip_heels_tree(root, report):
    """strip_heels on every .nif under root; one report line per mesh that had a heel."""
    n = 0
    for d, _, fs in os.walk(root):
        for fn in fs:
            if fn.lower().endswith(".nif"):
                p = os.path.join(d, fn)
                h = strip_heels(p)
                if h:
                    n += 1
                    report.append(f"heel removed ({h:.2f}): {os.path.relpath(p, root)}")
    return n


def smp_meshes(root, report):
    """Report every .nif under root that carries HDT-SMP physics (no SMP in this setup: such pieces hang stiff)."""
    n = 0
    for d, _, fs in os.walk(root):
        for fn in fs:
            if fn.lower().endswith(".nif"):
                p = os.path.join(d, fn)
                with open(p, "rb") as f:
                    if b"HDT Skinned Mesh Physics Object" in f.read():
                        n += 1
                        report.append(f"SMP mesh: {os.path.relpath(p, root)}")
    return n


def fix_links(out_dir, cfg, report):
    """Repair links authors left wrong in built meshes. -> meshes changed
    - cfg: [{"mesh": path below meshes without _0/_1.nif, "shape", "from", "to"}]: texture paths of a shape.
    - BODYTRI pointing to a .tri that is not there, while the mesh has its own: without it OBody does not move the shape."""
    import niftex
    root, n = os.path.join(out_dir, "meshes"), 0
    for dp, _, files in os.walk(root):
        for f in files:
            if not f.lower().endswith(("_0.nif", "_1.nif")):
                continue
            path = os.path.join(dp, f)
            rel = os.path.relpath(path, root)[:-6]
            todo = [c for c in cfg if norm(c["mesh"]) == norm(rel)]
            own = rel + ".tri"
            with open(path, "rb") as fh:
                if not todo and b"BODYTRI" not in fh.read():
                    continue
            nif = niftex.Nif(path)
            bad = [i for i, s in enumerate(nif.strings) if s.lower().endswith(".tri") and s.lower() != own.lower()
                   and not os.path.exists(os.path.join(root, norm(s).removeprefix("meshes\\")))]
            if not os.path.exists(os.path.join(root, own)):
                bad = []
            for i in bad:
                report.append(f"slider file link repaired: {os.path.relpath(path, root)}: {nif.strings[i]}")
                nif.set_string(i, own)
            hits = 0
            for c in todo:
                for i in range(len(nif.blocks)):
                    if nif.type_of(i) in ("BSTriShape", "BSSubIndexTriShape") and nif.shape_info(i)[0] == c["shape"]:
                        ts = nif.shader_texture_set(nif.shape_info(i)[1])
                        old = nif.texture_set(ts)
                        new = [c["to"] + p[len(c["from"]):] if norm(p).startswith(norm(c["from"])) else p for p in old]
                        if new != old:
                            nif.set_texture_set(ts, new)
                            hits += 1
                            report.append(f"texture path repaired: {os.path.relpath(path, root)} {c['shape']}")
            if bad or hits:
                nif.save(path)
                n += 1
    return n


def outfit_heels(merger, vfs, outfits):
    """[(outfit edid, piece edid, heel height)] for every merged piece whose female mesh lifts the actor."""
    out = []
    for edid, pieces in outfits:
        for p, l in pieces:
            r = merger.keep.get((p.lower(), l))
            if r is None or r.t != "ARMO" or not r.get("MODL"):
                continue
            best = 0.0
            for x in struct.unpack(f"<{len(r.get('MODL')) // 4}I", r.get("MODL")):
                a = merger.keep.get(r.owner(x))
                d = a.get("MOD3") if a else None
                hit = vfs.find(with_prefix(d.rstrip(b"\0").decode("cp1252"), "meshes")) if d and d.strip(b"\0") else None
                if not hit:
                    continue
                with tempfile.NamedTemporaryFile(suffix=".nif", delete=False) as t:
                    t.write(vfs.read(hit[1]))
                try:
                    best = max(best, nif_heel(t.name))
                except (ValueError, struct.error, IndexError):
                    pass
                finally:
                    os.unlink(t.name)
            if best > 0:
                out.append((edid, r.edid(), best))
    return out


def scan_heels(folder):
    """Every .nif in a mod folder (loose and inside its .bsa) that lifts the actor: [(path, height)]."""
    out = []

    def check(name, data):
        up = data.upper()
        if b"HH_OFFSET" not in up and b"SDTA" not in up:
            return
        with tempfile.NamedTemporaryFile(suffix=".nif", delete=False) as t:
            t.write(data)
        try:
            h = nif_heel(t.name)
        except (ValueError, struct.error, IndexError):
            h = -1.0
        finally:
            os.unlink(t.name)
        if h:
            out.append((name, h))

    for dp, _, files in os.walk(folder):
        for f in files:
            p = os.path.join(dp, f)
            if f.lower().endswith(".nif"):
                check(os.path.relpath(p, folder), open(p, "rb").read())
            elif f.lower().endswith(".bsa"):
                fh, comp, embed, entries = bsa.read_bsa(p)
                with fh:
                    for e in entries:
                        if e[1].lower().endswith(".nif"):
                            check(f"{f}: {e[0]}\\{e[1]}", bsa.get(fh, comp, embed, e))
    return out


if __name__ == "__main__":
    # py -I outfit_merge.py heels "<mod folder>" [...]: list meshes with high heels (HH_OFFSET / SDTA)
    if len(sys.argv) < 3 or sys.argv[1] != "heels":
        sys.exit('usage: py -I outfit_merge.py heels "<mod folder>" [...]')
    for folder in sys.argv[2:]:
        found = scan_heels(folder)
        print(f"{folder}: " + ("flat (no high-heel mesh)" if not found else f"{len(found)} high-heel mesh(es)"))
        for name, h in sorted(found):
            print(f"  {h:5.1f}  {name}")
