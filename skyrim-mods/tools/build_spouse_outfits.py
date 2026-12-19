"""Build SpouseOutfits.esp (ESL-flagged, only OTFT records) and SpouseOutfits_DISTR.ini (SPID)
from skyrim-mods/SpouseOutfits/outfits.json.

Every reference in the JSON is checked against the real plugin found through MO2 (enabled mods,
highest priority wins, then the game's Data folder): it must exist, outfit pieces must be ARMO,
items must be WEAP/ARMO/AMMO, and no outfit piece may take a head/hair slot (30, 31, 41).
An NPC's optional "heavy" list names outfit pieces to turn into heavy armor: the plugin then also carries an
override of those ARMO records (armor type Heavy, keyword ArmorLight -> ArmorHeavy, nothing else changed).

  py -I build_spouse_outfits.py --mo2 "E:\\Skyrim Modding\\MO2" --data "<game>\\Data" --out "<folder>"
  (--check only validates and prints, writes nothing)
"""
import argparse
import json
import os
import shutil
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import esp  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = os.path.join(HERE, "..", "SpouseOutfits", "outfits.json")
VANILLA = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"]
HAIR_SLOTS = {30, 31, 41}


def find_plugins(mo2, profile, data):
    """name.lower() -> path, MO2 priority (modlist.txt top line = highest priority)."""
    found = {}
    ml = os.path.join(mo2, "profiles", profile, "modlist.txt")
    for line in open(ml, encoding="utf-8"):
        line = line.rstrip("\r\n")
        if not line.startswith("+"):
            continue
        d = os.path.join(mo2, "mods", line[1:])
        if not os.path.isdir(d):
            continue
        for f in os.listdir(d):
            if f.lower().endswith((".esp", ".esm", ".esl")) and f.lower() not in found:
                found[f.lower()] = os.path.join(d, f)
    for f in os.listdir(data):
        if f.lower().endswith((".esp", ".esm", ".esl")) and f.lower() not in found:
            found[f.lower()] = os.path.join(data, f)
    return found


def load_order(mo2, profile):
    order = [v.lower() for v in VANILLA]
    p = os.path.join(mo2, "profiles", profile, "plugins.txt")
    for line in open(p, encoding="utf-8", errors="replace"):
        line = line.strip()
        if line and not line.startswith("#"):
            order.append(line.lstrip("*").lower())
    return order


def top_groups(raw, p, labels):
    """Records of the wanted top-level groups only (Skyrim.esm is large)."""
    while p < len(raw):
        size, = struct.unpack_from("<I", raw, p + 4)
        if raw[p:p + 4] == b"GRUP" and raw[p + 8:p + 12].decode("latin1") in labels:
            yield from esp.records(raw[p + 24:p + size])
        p += size if raw[p:p + 4] == b"GRUP" else 24 + size


class Index:
    """Records defined (new) in each referenced plugin: local id -> (type, edid, slots)."""

    def __init__(self, paths):
        self.paths = paths
        self.cache = {}

    def get(self, plugin):
        key = plugin.lower()
        if key not in self.cache:
            if key not in self.paths:
                raise SystemExit(f"plugin not found in MO2 or Data: {plugin}")
            raw = open(self.paths[key], "rb").read()
            hsize, = struct.unpack_from("<I", raw, 4)
            n = sum(1 for t, _ in esp.subrecords(raw[24:24 + hsize]) if t == "MAST")
            table = {}
            for t, fid, fl, body in top_groups(raw, 24 + hsize, {"ARMO", "WEAP", "AMMO", "NPC_", "OTFT"}):
                if (fid >> 24) < n:
                    continue
                sub = {}
                for st, d in esp.subrecords(body):
                    sub.setdefault(st, d)
                slots = set()
                b = sub.get("BOD2") or sub.get("BODT")
                if t == "ARMO" and b:
                    v, = struct.unpack_from("<I", b)
                    slots = {30 + i for i in range(32) if v >> i & 1}
                table[fid & 0xFFFFFF] = (t, sub.get("EDID", b"").rstrip(b"\0").decode("cp1252", "replace"), slots)
            self.cache[key] = table
        return self.cache[key]


def parse_ref(ref):
    plugin, local = ref.rsplit(":", 1)
    return plugin, int(local, 16)


def zstr(s):
    return s.encode("cp1252") + b"\0"


def sub(t, data):
    return t.encode() + struct.pack("<H", len(data)) + data


def record(t, formid, data, flags=0):
    return t.encode() + struct.pack("<IIIHHHH", len(data), flags, formid, 0, 0, 44, 0) + data


ARMOR_LIGHT, ARMOR_HEAVY = 0x06BBD3, 0x06BBD2  # Skyrim.esm keywords
# Outfit fix for saves where another mod already called SetOutfit (SPID then keeps that outfit): SPID gives every NPC
# a hidden ability; its script calls SetOutfit with the planned outfit once per NPC (PapyrusUtil StorageUtil marker,
# version = checksum of the NPC -> outfit table and the outfit pieces, so any change runs it again). Fixed FormIDs, kept clear of the OTFT range 0x800...
FIX_MGEF, FIX_SPEL = 0xF00, 0xF01
FIX_SCRIPT = "SpouseOutfitsFixEffect"
FORMID_SUBS = {"KWDA", "MODL", "EITM", "ETYP", "BIDS", "BAMT", "YNAM", "ZNAM", "RNAM", "TNAM"}


def heavy_override(path, local):
    """Read ARMO `local` from the plugin at `path` and return (masters, flags, subrecords) changed to
    heavy armor: BOD2 armor type -> Heavy, keyword ArmorLight -> ArmorHeavy. Everything else unchanged.
    FormIDs inside still use the source plugin's master indexes (remapped in build_plugin)."""
    masters, _, recs = esp.load(path)
    for t, fid, flags, body in recs:
        if t == "ARMO" and fid & 0xFFFFFF == local and fid >> 24 == len(masters):
            break
    else:
        raise SystemExit(f"heavy: ARMO {local:06X} not found in {path}")
    subs = []
    for st, d in esp.subrecords(body):
        if st == "VMAD":
            raise SystemExit(f"heavy: {path} {local:06X} has scripts (VMAD), not supported")
        if st == "BOD2":
            d = d[:4] + struct.pack("<I", 1) + d[8:]
        subs.append([st, d])
    sky = next((i for i, m in enumerate(masters) if m.lower() == "skyrim.esm"), None)
    if sky is None:
        raise SystemExit(f"heavy: {path} does not have Skyrim.esm as master")
    kw = next((s for s in subs if s[0] == "KWDA"), None)
    ids = list(struct.unpack(f"<{len(kw[1]) // 4}I", kw[1])) if kw else []
    ids = [x for x in ids if x != (sky << 24 | ARMOR_LIGHT) and x != (sky << 24 | ARMOR_HEAVY)]
    ids.append(sky << 24 | ARMOR_HEAVY)
    if kw:
        kw[1] = struct.pack(f"<{len(ids)}I", *ids)
        for s in subs:
            if s[0] == "KSIZ":
                s[1] = struct.pack("<I", len(ids))
    else:
        # field order: ... RNAM, KSIZ, KWDA, DESC, MODL, DATA ...
        i = next((i for i, s in enumerate(subs) if s[0] in ("DESC", "MODL", "DATA")), len(subs))
        subs[i:i] =[["KSIZ", struct.pack("<I", 1)], ["KWDA", struct.pack("<I", ids[0])]]
    return masters, flags & ~0x40000, subs


def remap_subs(subs, src_masters, src_plugin, midx):
    """Rewrite every FormID in the ARMO subrecords from the source plugin's master list to ours."""
    def fix(fid):
        if fid == 0:
            return 0
        i = fid >> 24
        name = src_masters[i] if i < len(src_masters) else src_plugin
        return (midx[name.lower()] << 24) | (fid & 0xFFFFFF)

    out = b""
    for st, d in subs:
        if st in FORMID_SUBS and len(d) % 4 == 0 and not (st == "MODL" and len(d) != 4):
            d = b"".join(struct.pack("<I", fix(x)) for x in struct.unpack(f"<{len(d) // 4}I", d))
        elif st in ("MO2S", "MO3S", "MO4S", "MO5S"):  # alternate textures: count, (len, name, TXST, index)*
            n, = struct.unpack_from("<I", d)
            p, nd = 4, bytearray(d)
            for _ in range(n):
                ln, = struct.unpack_from("<I", d, p)
                p += 4 + ln
                struct.pack_into("<I", nd, p, fix(struct.unpack_from("<I", d, p)[0]))
                p += 8
            d = bytes(nd)
        out += sub(st, d)
    return out


def build_plugin(outfits, masters, overrides=(), merged=None, fix_ids=(FIX_MGEF, FIX_SPEL), mapref=None,
                 next_id=0, otft_ids=None):
    """outfits: list of (edid, [(plugin, local)]); overrides: [(plugin, local, (masters, flags, subs))].
    merged: {type: [record bytes]} copied from outfit mods (--merge); mapref: (plugin, local) -> FormID
    for outfit pieces (default: plugin must be a master). Returns plugin bytes."""
    midx = {m.lower(): i for i, m in enumerate(masters)}
    if mapref is None:
        def mapref(p, local):
            return (midx[p.lower()] << 24) | local
    fix_mgef, fix_spel = fix_ids
    is_merge = bool(merged)
    n_merged = sum(len(v) for v in (merged or {}).values())
    armo = b""
    for plugin, local, (src_masters, flags, subs) in overrides:
        fid = (midx[plugin.lower()] << 24) | local
        armo += record("ARMO", fid, remap_subs(subs, src_masters, plugin, midx), flags)
    recs = b""
    ids = []
    for i, (edid, pieces) in enumerate(outfits):
        local_id = otft_ids[i] if otft_ids else 0x800 + i
        fid = (len(masters) << 24) | local_id
        inam = b"".join(struct.pack("<I", mapref(p, local)) for p, local in pieces)
        recs += record("OTFT", fid, sub("EDID", zstr(edid)) + sub("INAM", inam))
        ids.append(local_id)
    def group(label, data):
        return b"GRUP" + struct.pack("<I", 24 + len(data)) + label.encode() + struct.pack("<iHHI", 0, 0, 0, 0) + data

    # hidden constant-effect ability (given by SPID) whose script sets the NPC's outfit once (see FIX_* below)
    own = len(masters) << 24
    vmad = struct.pack("<hhH", 5, 2, 1) + struct.pack("<H", len(FIX_SCRIPT)) + FIX_SCRIPT.encode() + struct.pack("<BH", 0, 0)
    data = bytearray(152)
    struct.pack_into("<I", data, 0, 0x8000 | 0x200 | 0x400 | 0x800 | 0x8000000 | 0x10000000)  # hide in UI, no
    # duration/magnitude/area, no hit effect, no death dispel
    struct.pack_into("<ii", data, 12, -1, -1)  # magic skill, resist value: none
    struct.pack_into("<Ii", data, 64, 1, -1)  # archetype Script, actor value none
    struct.pack_into("<II", data, 80, 0, 0)  # casting type constant, delivery self
    struct.pack_into("<i", data, 88, -1)  # second actor value none
    struct.pack_into("<f", data, 104, 1.0)  # skill usage mult
    struct.pack_into("<f", data, 112, 1.0)  # dual casting scale
    mgef = record("MGEF", own | fix_mgef, sub("EDID", zstr("SO_FixOutfitEffect")) + sub("VMAD", vmad)
                  + sub("FULL", zstr("SpouseOutfits outfit fix")) + sub("DATA", bytes(data)) + sub("SNDD", b"")
                  + sub("DNAM", zstr("")))
    spit = struct.pack("<IIIfIIffI", 0, 0, 4, 0.0, 0, 0, 0.0, 0.0, 0)  # type Ability, constant, self
    spel = record("SPEL", own | fix_spel, sub("EDID", zstr("SO_FixOutfitAbility")) + sub("OBND", bytes(12))
                  + sub("FULL", zstr("SpouseOutfits outfit fix")) + sub("DESC", zstr("")) + sub("SPIT", spit)
                  + sub("EFID", struct.pack("<I", own | fix_mgef)) + sub("EFIT", struct.pack("<fII", 0.0, 0, 0)))

    merged = merged or {}
    if armo:
        merged = dict(merged, ARMO=merged.get("ARMO", []) + [armo])
    grup = b""
    for t in ("KYWD", "TXST", "MGEF", "SPEL", "STAT", "MISC", "ARMO", "ARMA", "WEAP", "COBJ", "OTFT"):
        data = {"MGEF": mgef, "SPEL": spel, "OTFT": recs}.get(t) or b"".join(merged.get(t, []))
        if data:
            grup += group(t, data)
    count = len(outfits) + len(overrides) + 2 + n_merged
    hedr = struct.pack("<fiI", 1.71, count, max(next_id, fix_mgef + 1, fix_spel + 1))
    head = sub("HEDR", hedr) + sub("CNAM", zstr("SpouseOutfits"))
    head += sub("SNAM", zstr("Outfits for female NPCs, distributed by SpouseOutfits_DISTR.ini (SPID)."
                                + (" Outfit mods merged in." if is_merge else "")))
    for m in masters:
        head += sub("MAST", zstr(m)) + sub("DATA", struct.pack("<Q", 0))
    tes4 = record("TES4", 0, head, flags=0x200)  # ESL flag
    return tes4 + grup, ids


def write_outputs(a, spec, paths, outfits, lines, out_plugin, ids, data, masters, n_heavy,
                  item_ref=lambda p, l: (p, l), fix_spel=FIX_SPEL):
    """Write the plugin, SPID ini, outfit-fix scripts and OBody include. Returns False with --check."""
    def ref(plugin, local):
        return f"0x{local:X}~{plugin}"

    ini = ["; SpouseOutfits: outfits and weapons for female NPCs (SPID).",
           "; Generated by skyrim-mods/tools/build_spouse_outfits.py from SpouseOutfits/outfits.json. Edit the JSON, not this file.",
           ""]
    for e in lines:
        np_, nl, _ = e["npc"]
        ini.append(f"; {e['name']}")
        # comments on their own line: SPID's ini reader does not strip trailing "; ..." from values
        if e["outfit"]:
            if e["outfit"][0] == "new":
                _, i, edid = e["outfit"]
                ini += [f";   {edid}", f"Outfit = {ref(out_plugin, ids[i])}|NONE|{ref(np_, nl)}"]
            else:
                p, l, edid = e["outfit"][1]
                ini += [f";   {edid} ({p})", f"Outfit = {ref(p, l)}|NONE|{ref(np_, nl)}"]
        for (p, l, edid), label, count in e["items"]:
            p, l = item_ref(p, l)
            ini += [f";   {label}", f"Item = {ref(p, l)}|NONE|{ref(np_, nl)}|NONE|NONE|{count}"]
        ini.append("")
    targets = ",".join(ref(*e["npc"][:2]) for e in lines if e["outfit"])
    ini += ["; Hidden ability: its script re-applies the outfit once when another mod already changed it (SetOutfit).",
            f"Spell = {ref(out_plugin, fix_spel)}|NONE|{targets}", ""]

    print(f"{len(outfits)} outfits, {sum(len(e['items']) for e in lines)} item lines, "
          f"{n_heavy} pieces made heavy, {len(masters)} masters:")
    print("  " + ", ".join(masters))
    if a.check or not a.out:
        return False
    os.makedirs(a.out, exist_ok=True)
    open(os.path.join(a.out, out_plugin), "wb").write(data)
    open(os.path.join(a.out, "SpouseOutfits_DISTR.ini"), "w", encoding="utf-8", newline="\r\n").write("\n".join(ini))
    print(f"written {out_plugin} ({len(data)} bytes) and SpouseOutfits_DISTR.ini to {a.out}")

    # Outfit fix scripts (see FIX_* at the top). Compile both .psc with the Creation Kit's PapyrusCompiler
    # into <out>\Scripts (imports: SKSE sources, PapyrusUtil sources, vanilla sources).
    pairs, contents = [], []
    for e in lines:
        if not e["outfit"]:
            continue
        np_, nl, _ = e["npc"]
        if e["outfit"][0] == "new":
            op, ol = out_plugin, ids[e["outfit"][1]]
            contents.append(outfits[e["outfit"][1]][1])
        else:
            op, ol, _ = e["outfit"][1]
            contents.append(None)
        pairs.append((e["name"], np_, nl, op, ol))
    # version = checksum of the NPC -> outfit table and of the pieces in each outfit: any change
    # (another outfit, or a piece swapped inside one) re-applies the outfits once on every NPC
    version = zlib.crc32(repr([(np_, nl, op, ol) for _, np_, nl, op, ol in pairs] + contents).encode()) & 0x7FFFFFFF
    if a.keep_fix_version is not None:
        # Re-running SetOutfit on NPCs that Follower Outfit Unlock released hands them a second,
        # flagged set (duplicates, plain copies instead of the player's). A piece removed from an
        # outfit those NPCs no longer wear does not need it: FOU keeps what they wear.
        print(f"fix version kept at {a.keep_fix_version} (computed {version})")
        version = a.keep_fix_version
    util = ["Scriptname SpouseOutfitsUtil Hidden",
            "; Generated by skyrim-mods/tools/build_spouse_outfits.py. Edit outfits.json, not this file.",
            "",
            "Outfit Function OutfitFor(ActorBase b) global"]
    for i, (name, np_, nl, op, ol) in enumerate(pairs):
        util += [f"	{'If' if i == 0 else 'ElseIf'} b == Game.GetFormFromFile(0x{nl:X}, \"{np_}\")  ; {name}",
                 f"		Return Game.GetFormFromFile(0x{ol:X}, \"{op}\") as Outfit"]
    util += ["	EndIf", "	Return None", "EndFunction", ""]
    effect = [f"Scriptname {FIX_SCRIPT} extends ActiveMagicEffect",
              "; Generated by skyrim-mods/tools/build_spouse_outfits.py. On the hidden ability SO_FixOutfitAbility (SPID).",
              "; Sets the planned outfit once per NPC, also when another mod (follower framework) changed it with SetOutfit.",
              "",
              "Event OnEffectStart(Actor akTarget, Actor akCaster)",
              f"	If !akTarget || StorageUtil.GetIntValue(akTarget, \"SpouseOutfits.FixVersion\") == {version}",
              "		Return",
              "	EndIf",
              "	Outfit o = SpouseOutfitsUtil.OutfitFor(akTarget.GetActorBase())",
              "	If o",
              "		akTarget.SetOutfit(o)",
              "	EndIf",
              f"	StorageUtil.SetIntValue(akTarget, \"SpouseOutfits.FixVersion\", {version})",
              "EndEvent",
              ""]
    src = os.path.join(a.out, "Scripts", "Source")
    os.makedirs(src, exist_ok=True)
    for name, body in (("SpouseOutfitsUtil", util), (FIX_SCRIPT, effect)):
        open(os.path.join(src, name + ".psc"), "w", encoding="utf-8", newline="\r\n").write("\n".join(body))
    print(f"written Scripts\\Source\\SpouseOutfitsUtil.psc, {FIX_SCRIPT}.psc (compile with PapyrusCompiler)")

    ob = spec.get("obody")
    if ob:
        # OBody NG include file: npcFormID wins over faction/random rules. NPCs with their own "obody_presets"
        # always get them; the others get the shared "presets" list only if one is given (else OBody's own config).
        table = {}
        for e in lines:
            presets = e["obody"] or ob.get("presets")
            if not presets or e["name"] in ob.get("skip", []):
                continue
            p, l, _ = e["npc"]
            table.setdefault(os.path.basename(paths[p.lower()]), {})[f"{l:08X}"] = list(presets)
        inc = os.path.join(a.out, "SKSE", "Plugins", "OBody", "obody_includes")
        os.makedirs(inc, exist_ok=True)
        with open(os.path.join(inc, ob["include_file"]), "w", encoding="utf-8") as f:
            json.dump({"npcFormID": table}, f, ensure_ascii=False, indent=2)
        print(f"written OBody include {ob['include_file']}: {sum(len(v) for v in table.values())} NPCs")

    return True


def enabled_order(mo2, profile):
    """Vanilla masters + the plugins enabled in plugins.txt, in load order (lowercase)."""
    order = [v.lower() for v in VANILLA]
    for line in open(os.path.join(mo2, "profiles", profile, "plugins.txt"), encoding="utf-8", errors="replace"):
        line = line.strip()
        if line.startswith("*"):
            order.append(line[1:].lower())
    return order


def main_merge(a, spec, paths, index, outfits, lines, order, out_plugin):
    """--merge: one plugin with the outfit mods' records copied in, plus their assets (see outfit_merge.py)."""
    import outfit_merge as om
    m = spec.get("merge", {})
    vanilla = {v.lower() for v in VANILLA}
    keep_ext = {x.lower() for x in m.get("keep_external", [])} | vanilla
    report = []

    merged = {p.lower() for _, pcs in outfits for p, _ in pcs if p.lower() not in keep_ext}
    merged |= {e["outfit"][1][0].lower() for e in lines
               if e["outfit"] and e["outfit"][0] == "ref" and e["outfit"][1][0].lower() not in keep_ext}
    pl = om.Plugins(paths, enabled_order(a.mo2, a.profile))
    readers = pl.load(merged)
    mg = om.Merger(pl, merged, out_plugin, report)
    try:
        outfits = list(outfits)
        for e in lines:  # an outfit record of a merged mod becomes our own outfit with the same pieces
            if e["outfit"] and e["outfit"][0] == "ref" and e["outfit"][1][0].lower() in merged:
                p, l, edid = e["outfit"][1]
                r = pl.records[(p.lower(), l)]
                inam = r.get("INAM") or b""
                pieces = [r.owner(x) for x in struct.unpack(f"<{len(inam) // 4}I", inam)]
                for k in pieces:
                    t = pl.records.get(k)
                    if k[0] in merged and (t is None or t.t != "ARMO"):
                        raise om.MergeError(f"{e['name']}: outfit {edid} holds {t.t if t else '?'} {k[1]:06X}, "
                                            "only armor pieces can be merged; list the pieces in 'outfit' instead")
                own = "SO_" + "".join(c for c in e["name"].title() if c.isalnum()) + "Outfit"
                outfits.append((own, pieces))
                e["outfit"] = ("new", len(outfits) - 1, own)
        for edid, pieces in outfits:
            for p, l in pieces:
                if p.lower() in merged:
                    mg.want((p.lower(), l), edid)
        for e in lines:
            for (p, l, _), _, _ in e["items"]:
                if p.lower() in merged:
                    mg.want((p.lower(), l), e["name"])
        heavy_keys = set()
        for npc in spec["npcs"]:
            for r in npc.get("heavy", []):
                p, l = parse_ref(r)
                if p.lower() not in merged:
                    raise om.MergeError(f"{npc['name']}: heavy piece {r} is not from a merged mod")
                heavy_keys.add((p.lower(), l))
        mg.add_tempers()
        old = {}
        if a.keep_ids:  # FormIDs of the last build stay: a save or console command made with it keeps working
            for t, f, _, d in esp.load(a.keep_ids)[2]:
                old[t, dict(esp.subrecords(d)).get("EDID", b"").rstrip(b"\0").decode("cp1252").lower()] = f & 0xFFF
            was = [e for _, e in sorted((i, e) for (t, e), i in old.items() if t == "OTFT")]
            # outfits may only be added: the old ones keep their numbers, new ones go after every old record
            if not set(was) <= {e.lower() for e, _ in outfits}:
                raise om.MergeError("--keep-ids: the old plugin has other outfits, so its numbers do not fit")
        nxt = mg.allocate(0x800 + len(outfits), old)
        if old:  # every old record (fix spell included) is below nxt, so appended outfits get fresh numbers
            nxt = max([nxt - 1, *old.values()]) + 1
            otft_ids = [old.get(("OTFT", e.lower())) for e, _ in outfits]
        else:
            otft_ids = [0x800 + i for i in range(len(outfits))]
        for i, v in enumerate(otft_ids):
            if v is None:
                otft_ids[i], nxt = nxt, nxt + 1
        fix_ids = (old.get(("MGEF", "so_fixoutfiteffect"), nxt), old.get(("SPEL", "so_fixoutfitability"), nxt + 1))
        top = max(nxt - 1, *fix_ids)
        if top > 0xFFF:
            raise om.MergeError(f"{top - 0x7FF} records: more than an ESL plugin holds (2048 from 0x800)")

        need = mg.external_refs() | {"skyrim.esm"}
        need |= {p.lower() for _, pcs in outfits for p, _ in pcs if p.lower() not in merged}
        masters = sorted(need, key=lambda x: order.index(x) if x in order else 10_000)
        missing = [x for x in masters if x not in paths]
        if missing:
            raise om.MergeError("masters not found in MO2/Data: " + ", ".join(missing))
        masters = [os.path.basename(paths[x]) for x in masters]
        midx = {x.lower(): i for i, x in enumerate(masters)}
        slots = {}
        for ref, add in m.get("add_slots", {}).items():
            p, l = parse_ref(ref)
            if (p.lower(), l) not in mg.keep:
                raise om.MergeError(f"add_slots: {ref} is not in any outfit")
            slots[p.lower(), l] = add
        groups = mg.build_records(midx, heavy_keys, slots)
    except om.MergeError as ex:
        sys.exit(f"merge: {ex}")
    own = len(masters) << 24

    def mapref(p, l):
        k = (p.lower(), l)
        return own | mg.new_ids[k] if k in mg.new_ids else (midx[p.lower()] << 24) | l

    def item_ref(p, l):
        k = (p.lower(), l)
        return (out_plugin, mg.new_ids[k]) if k in mg.new_ids else (p, l)

    data, ids = build_plugin(outfits, masters, (), groups, fix_ids, mapref, top + 1, otft_ids)
    counts = {t: len(v) for t, v in groups.items()}
    print(f"merged {len(merged)} plugin(s): " + ", ".join(sorted(pl.names.get(x, x) for x in merged)))
    extra = sorted(set(readers) - merged)
    if extra:
        print("  overrides read from: " + ", ".join(pl.names.get(x, x) for x in extra))
    print(f"copied records: {counts}, outfits {len(outfits)}, last FormID {top:03X} (ESL limit FFF)")

    vfs = om.VFS(a.mo2, a.profile)
    asset_mods = set(m.get("asset_mods", []))
    if m.get("asset_separator"):
        asset_mods |= set(vfs.separator_mods(m["asset_separator"]))
    asset_mods |= set(vfs.plugin_mods(merged))  # a new outfit mod may still sit outside the separator
    asset_mods -= set(m.get("not_asset_mods", []))
    meshes, textures = mg.asset_paths()
    files = om.collect_assets(vfs, meshes, textures, asset_mods, report, om.game_files(a.data))
    size = sum(f[1][2] & 0x3FFFFFFF if isinstance(f, tuple) else os.path.getsize(f) for f, _ in files.values())
    print(f"assets: {len(files)} file(s), {size / 2**20:.0f} MB before texture shrinking")

    heels = om.outfit_heels(mg, vfs, outfits)
    for o, piece, h in heels:
        report.append(f"high heels: {o} {piece} lifts {h:.1f} (wants Heels Fix / RaceMenu HH)")
    print(f"{len(heels)} outfit piece(s) with high heels" + "".join(f"\n  {o}: {pc} {h:.1f}" for o, pc, h in heels))

    if a.cache_only:  # mark an existing build (made before the cache existed) as the source of its textures
        cfg = [m.get("max_texture", 1024), m.get("max_small_texture", 512), m.get("small_texture_words", [])]
        om.save_asset_cache(a.out, cfg, {inside.lower(): om.source_ident(src, vfs)
                                         for rel, (src, inside) in files.items() if rel.endswith(".dds")
                                         and os.path.exists(os.path.join(a.out, inside))})
        print(f"written {om.CACHE_NAME} to {a.out}")
        return
    ok = write_outputs(a, spec, paths, outfits, lines, out_plugin, ids, data, masters, len(heavy_keys),
                       item_ref, fix_ids[1])
    if ok:
        out_real = os.path.realpath(a.out)
        # incremental: a texture whose source did not change since the last build is taken already shrunk from it
        tex_cfg = [m.get("max_texture", 1024), m.get("max_small_texture", 512), m.get("small_texture_words", [])]
        reuse_dir = a.reuse
        if reuse_dir is None and a.keep_ids and os.path.exists(os.path.join(os.path.dirname(a.keep_ids), om.CACHE_NAME)):
            reuse_dir = os.path.dirname(a.keep_ids)
        cache = om.load_asset_cache(reuse_dir, tex_cfg) if reuse_dir and a.texconv else {}
        reused, new_cache = set(), {}
        for rel, (src, inside) in sorted(files.items()):
            dst = os.path.join(a.out, inside)
            ident = om.source_ident(src, vfs)
            if rel.endswith(".dds"):
                new_cache[inside.lower()] = ident
                old = cache.get(inside.lower())
                if old and old == ident and os.path.realpath(os.path.join(reuse_dir, inside)) != os.path.realpath(dst):
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copy2(os.path.join(reuse_dir, inside), dst)
                    reused.add(rel)
                    continue
            if isinstance(src, tuple):  # packed in a .bsa
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                with open(dst, "wb") as f:
                    f.write(vfs.read(src))
                continue
            if os.path.realpath(src) == os.path.realpath(dst):
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
        print(f"copied {len(files)} asset file(s) to {a.out}" + (f", {len(reused)} texture(s) taken already shrunk from {reuse_dir}" if reused else ""))
        if any(os.path.realpath(d) == out_real for _, d in vfs.mods if _ in asset_mods):
            print("WARNING: --out is one of the asset mods")
        n = om.copy_bodyslide(vfs, asset_mods, a.out, m.get("bodyslide_skip_words", []),
                              m.get("bodyslide_only_used", []), files.keys())
        print(f"copied {n} BodySlide file(s) (CalienteTools)")
        if m.get("strip_heels", True):
            hn = om.strip_heels_tree(a.out, report)
            print(f"removed heel markers from {hn} mesh(es)")
        skel = vfs.find(r"meshes\actors\character\character assets female\skeleton_female.nif")
        if m.get("rebind_cloth", True) and skel and not isinstance(skel[1], tuple):
            import rebind
            rn = rebind.cloth_step(a.out, rebind.Skeleton(skel[1]), m.get("cbpc_cloth", []), report)
            print(f"rebound cloth bones in {rn} mesh(es)")
        print(f"repaired links in {om.fix_links(a.out, m.get('texture_fix', []), report)} mesh(es)")
        if m.get("clip_fix"):
            import clipfix
            print(f"fixed clipping in {clipfix.clip_step(a.out, m['clip_fix'], report)} file(s)")
        sn = om.smp_meshes(a.out, report)
        if sn:
            print(f"WARNING: {sn} mesh(es) use SMP physics (see merge_report.txt)")
        if a.texconv:
            done = om.shrink_textures({k: v for k, v in files.items() if k not in reused}, a.out, a.texconv,
                                      m.get("max_texture", 1024), m.get("max_small_texture", 512),
                                      m.get("small_texture_words", []), report)
            print(f"shrunk {done} texture(s)")
            om.save_asset_cache(a.out, tex_cfg, new_cache)
        with open(os.path.join(a.out, "merge_report.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(report) + "\n")
    print(f"{len(report)} note(s)" + (" (merge_report.txt)" if ok else ":"))
    if not ok:
        for line in report:
            print("  " + line)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mo2", required=True)
    ap.add_argument("--profile", default="Default")
    ap.add_argument("--data", required=True, help="game Data folder")
    ap.add_argument("--spec", default=SPEC)
    ap.add_argument("--out", help="folder for SpouseOutfits.esp and SpouseOutfits_DISTR.ini")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--keep-ids", help="--merge: last built SpouseOutfits.esp; its records keep their FormIDs")
    ap.add_argument("--merge", action="store_true",
                    help="copy the outfit mods' records and assets into the output (one plugin, outfit mods can be "
                         "disabled); see outfit_merge.py and the 'merge' block of outfits.json")
    ap.add_argument("--texconv", help="texconv.exe: with --merge, shrink copied textures (merge.max_texture)")
    ap.add_argument("--cache-only", action="store_true",
                    help="--merge: only write asset_cache.json into --out (an existing build of the same outfits.json)")
    ap.add_argument("--reuse", help="--merge: an earlier build folder; textures whose source is unchanged are copied "
                                    "from it already shrunk (default: the folder of --keep-ids, if it has "
                                    "asset_cache.json)")
    ap.add_argument("--keep-fix-version", type=int, metavar="N",
                    help="write this fix version instead of the computed one, so the outfit fix does not run again")
    a = ap.parse_args()

    spec = json.load(open(a.spec, encoding="utf-8"))
    paths = find_plugins(a.mo2, a.profile, a.data)
    index = Index(paths)
    errors, used = [], set()

    def check(ref, kinds, label, outfit_piece=False):
        plugin, local = parse_ref(ref)
        table = index.get(plugin)
        if local not in table:
            errors.append(f"{label}: {ref} not defined in {plugin}")
            return None
        t, edid, slots = table[local]
        if t not in kinds:
            errors.append(f"{label}: {ref} is {t} ({edid}), expected {'/'.join(kinds)}")
        if outfit_piece and slots & HAIR_SLOTS:
            errors.append(f"{label}: {ref} ({edid}) uses head/hair slot {sorted(slots & HAIR_SLOTS)}")
        used.add(plugin.lower())
        return plugin, local, edid

    outfits, lines, heavy = [], [], {}
    for npc in spec["npcs"]:
        name = npc["name"]
        nref = check(npc["npc"], {"NPC_"}, name)
        entry = {"name": name, "npc": nref, "outfit": None, "items": [], "obody": npc.get("obody_presets")}
        for r in npc.get("heavy", []):
            # make an outfit piece heavy armor (override record in our plugin)
            if r not in [o[0] for o in npc.get("outfit", [])]:
                errors.append(f"{name}: heavy piece {r} is not in the outfit")
            elif r not in heavy:
                p, l = parse_ref(r)
                heavy[r] = (p, l, heavy_override(paths[p.lower()], l))
        if "outfit" in npc:
            pieces = [check(r, {"ARMO"}, name, True) for r, _ in npc["outfit"]]
            edid = "SO_" + "".join(c for c in name.title() if c.isalnum()) + "Outfit"
            outfits.append((edid, [(p, l) for p, l, _ in filter(None, pieces)]))
            entry["outfit"] = ("new", len(outfits) - 1, edid)
        elif "outfit_ref" in npc:
            r = check(npc["outfit_ref"][0], {"OTFT"}, name)
            if r:
                entry["outfit"] = ("ref", r)
        for it in npc.get("items", []):
            r = check(it[0], {"WEAP", "ARMO", "AMMO"}, name)
            if r:
                entry["items"].append((r, it[1], it[2] if len(it) > 2 else 1))
        lines.append(entry)

    if errors:
        print("ERRORS:")
        for e in errors:
            print("  " + e)
        sys.exit(1)

    order = load_order(a.mo2, a.profile)
    out_plugin = spec["plugin"]
    if a.merge:
        return main_merge(a, spec, paths, index, outfits, lines, order, out_plugin)
    needed = {p for _, pcs in outfits for p, _ in pcs}
    for p, _, (src_masters, _, _) in heavy.values():
        needed |= {p, *src_masters}
    # one spelling per plugin (case-insensitive)
    needed = list({m.lower(): m for m in needed}.values())
    masters = sorted(needed, key=lambda m: order.index(m.lower()) if m.lower() in order else 10_000)
    missing = [m for m in masters if m.lower() not in order]
    if missing:
        print("WARNING: not in load order (plugins.txt): " + ", ".join(missing))
    # keep the master's own spelling from disk
    masters = [os.path.basename(paths[m.lower()]) for m in masters]
    if 0x800 + len(outfits) > FIX_MGEF:
        raise SystemExit("too many outfits for the fixed FIX_MGEF/FIX_SPEL FormIDs")
    data, ids = build_plugin(outfits, masters, list(heavy.values()))

    write_outputs(a, spec, paths, outfits, lines, out_plugin, ids, data, masters, len(heavy))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    main()
