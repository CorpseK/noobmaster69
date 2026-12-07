"""Doc thang file Wintersun + file game de kiem tra / sua WintersunNPCs.ini (khong can mo game).

Ghi ra mot bao cao Markdown:
  1. Moi luat trong INI: gift tim duoc (EditorID, ten, co script khong), dieu kien favor
     (VoicePoints / VoiceRate), dieu kien chi danh cho player; faction/race co ton tai khong,
     neu khong thi goi y EditorID gan dung.
  2. Danh sach moi ability (SPEL), perk (PERK), magic effect (MGEF) cua Wintersun.

Chay (Windows, may nha):
  py -I wintersun_dump.py --plugin "<MO2>\\mods\\Wintersun\\Wintersun - Faiths of Skyrim.esp" --data "<Skyrim>\\Data"
Tuy chon:
  --ini <file>      INI can kiem (mac dinh ../WintersunNPCs/WintersunNPCs.ini)
  --out <file>      bao cao (mac dinh wintersun_report.md canh script)
  --write-ini <f>   ghi ban INI da thay Ability= bang EditorID tim duoc (khong dong vao file goc)
  --extra <esp>     them plugin de tra faction/race (vd USSEP), dung nhieu lan duoc
"""
import argparse
import configparser
import difflib
import os
import re
import struct
import sys
import zlib

# --- Doc plugin ----------------------------------------------------------------------------

ARCHETYPES = [
    "ValueModifier", "Script", "Dispel", "CureDisease", "Absorb", "DualValueModifier", "Calm", "Demoralize",
    "Frenzy", "Disarm", "CommandSummoned", "Invisibility", "Light", "Darkness", "NightEye", "Lock", "Open",
    "BoundWeapon", "SummonCreature", "DetectLife", "Telekinesis", "Paralysis", "Reanimate", "SoulTrap",
    "TurnUndead", "Guide", "WerewolfFeed", "CureParalysis", "CureAddiction", "CurePoison", "Concussion",
    "ValueAndParts", "AccumulateMagnitude", "Stagger", "PeakValueModifier", "Cloak", "Werewolf", "SlowTime",
    "Rally", "EnhanceWeapon", "SpawnHazard", "Etherealize", "Banish", "SpawnScriptedRef", "Disguise",
    "GrabActor", "VampireLord",
]
SPELL_TYPES = {0: "Spell", 1: "Disease", 2: "Power", 3: "LesserPower", 4: "Ability", 5: "Poison", 6: "Addiction", 7: "Voice"}
AV_NAMES = {37: "VoicePoints", 38: "VoiceRate", 24: "Health", 25: "Magicka", 26: "Stamina"}
OPS = ["==", "!=", ">", ">=", "<", "<="]
FUNCS = {14: "GetActorValue", 277: "GetBaseActorValue", 494: "GetPermanentActorValue", 640: "GetActorValuePercent",
         72: "GetIsID", 136: "GetIsReference", 74: "GetGlobalValue", 47: "GetIsRace", 71: "GetInFaction",
         448: "HasPerk", 264: "HasMagicEffect", 182: "GetEquipped", 560: "HasKeyword", 69: "GetIsPlayableRace"}
AV_FUNCS = (14, 277, 494, 640)
# Ham entry point dung actor value: 5 Add AV Mult, 12 Set to AV Mult, 13 Multiply AV Mult, 14 Multiply 1 + AV Mult
AV_MULT_FUNCS = {5: "Add AV*", 12: "Set AV*", 13: "x AV*", 14: "x (1 + AV*"}


def subrecords(data):
    p = 0
    big = None
    while p + 6 <= len(data):
        tag = data[p:p + 4].decode("latin1")
        n, = struct.unpack_from("<H", data, p + 4)
        p += 6
        if tag == "XXXX":
            big, = struct.unpack_from("<I", data, p)
            p += n
            continue
        if big is not None:
            n, big = big, None
        yield tag, data[p:p + n]
        p += n


class Plugin:
    """Doc cac nhom record can thiet cua mot plugin; nhom khac duoc nhay qua (doc Skyrim.esm rat nhanh)."""

    def __init__(self, path, types):
        self.path = path
        self.name = os.path.basename(path)
        self.records = []  # (type, formID, body)
        with open(path, "rb") as f:
            head = f.read(24)
            if head[:4] != b"TES4":
                raise ValueError(f"{path} khong phai plugin")
            hsize, self.flags = struct.unpack_from("<II", head, 4)
            hbody = f.read(hsize)
            self.masters = [d[:-1].decode("cp1252") for t, d in subrecords(hbody) if t == "MAST"]
            while True:
                h = f.read(24)
                if len(h) < 24:
                    break
                tag = h[:4].decode("latin1")
                size, = struct.unpack_from("<I", h, 4)
                if tag == "GRUP":
                    label = h[8:12].decode("latin1")
                    gtype, = struct.unpack_from("<I", h, 12)
                    if gtype == 0 and label not in types:
                        f.seek(size - 24, os.SEEK_CUR)
                    continue
                flags, fid = struct.unpack_from("<II", h, 8)
                body = f.read(size)
                if tag not in types:
                    continue
                if flags & 0x40000:
                    body = zlib.decompress(body[4:])
                self.records.append((tag, fid, body))
        self.localized = bool(self.flags & 0x80)
        self.strings = self._load_strings() if self.localized else {}

    def _load_strings(self):
        base = os.path.splitext(self.name)[0]
        folder = os.path.join(os.path.dirname(self.path), "Strings")
        path = os.path.join(folder, f"{base}_english.STRINGS")
        if not os.path.isfile(path):
            return {}
        data = open(path, "rb").read()
        count, = struct.unpack_from("<I", data, 0)
        start = 8 + count * 8
        out = {}
        for i in range(count):
            sid, off = struct.unpack_from("<II", data, 8 + i * 8)
            end = data.index(b"\0", start + off)
            out[sid] = data[start + off:end].decode("utf-8", "replace")
        return out

    def own(self, fid):
        return (fid >> 24) == len(self.masters)

    def text(self, raw):
        if self.localized and len(raw) == 4:
            sid, = struct.unpack("<I", raw)
            return self.strings.get(sid, f"#str{sid}")
        return raw.split(b"\0")[0].decode("utf-8", "replace")


def vmad_scripts(raw):
    """Ten script dau tien + so script trong VMAD (khong doc het property)."""
    if len(raw) < 6:
        return 0, ""
    count, = struct.unpack_from("<H", raw, 4)
    first = ""
    if count and len(raw) >= 8:
        n, = struct.unpack_from("<H", raw, 6)
        first = raw[8:8 + n].decode("latin1")
    return count, first


class Cond:
    def __init__(self, raw):
        self.op = raw[0] >> 5
        self.flags = raw[0] & 0x1F
        self.is_global = bool(raw[0] & 0x04)
        self.value_f, = struct.unpack_from("<f", raw, 4)
        self.value_id, = struct.unpack_from("<I", raw, 4)
        self.func, = struct.unpack_from("<H", raw, 8)
        self.p1, self.p2 = struct.unpack_from("<II", raw, 12)

    def describe(self, names):
        fn = FUNCS.get(self.func, f"Func#{self.func}")
        if self.func in AV_FUNCS:
            arg = AV_NAMES.get(self.p1, f"AV#{self.p1}")
        elif self.p1:
            arg = names(self.p1)
        else:
            arg = ""
        value = f"global {names(self.value_id)}" if self.is_global else f"{self.value_f:g}"
        op = OPS[self.op] if self.op < len(OPS) else f"op{self.op}"
        return f"{fn}({arg}) {op} {value}"


def conditions(subs):
    return [Cond(d) for t, d in subs if t == "CTDA" and len(d) >= 32]


# --- Mo hinh Wintersun ----------------------------------------------------------------------

class Mod:
    def __init__(self, plugin):
        self.p = plugin
        self.spel, self.perk, self.mgef, self.glob = {}, {}, {}, {}
        for tag, fid, body in plugin.records:
            subs = list(subrecords(body))
            edid = next((d.split(b"\0")[0].decode("latin1") for t, d in subs if t == "EDID"), "")
            full = next((plugin.text(d) for t, d in subs if t == "FULL"), "")
            vm = next((vmad_scripts(d) for t, d in subs if t == "VMAD"), (0, ""))
            rec = {"fid": fid, "edid": edid, "full": full, "scripts": vm, "subs": subs, "own": plugin.own(fid)}
            {"SPEL": self.spel, "PERK": self.perk, "MGEF": self.mgef, "GLOB": self.glob}[tag][fid] = rec
        for rec in self.mgef.values():
            data = next((d for t, d in rec["subs"] if t == "DATA"), b"")
            rec["archetype"] = struct.unpack_from("<I", data, 64)[0] if len(data) >= 72 else -1
            rec["av"] = struct.unpack_from("<i", data, 68)[0] if len(data) >= 72 else -1
            rec["conds"] = conditions(rec["subs"])
        for rec in self.spel.values():
            spit = next((d for t, d in rec["subs"] if t == "SPIT"), b"")
            rec["type"] = struct.unpack_from("<I", spit, 8)[0] if len(spit) >= 12 else -1
            rec["effects"] = []  # (mgef fid, magnitude, conds)
            cur = None
            for t, d in rec["subs"]:
                if t == "EFID":
                    cur = [struct.unpack("<I", d)[0], 0.0, []]
                    rec["effects"].append(cur)
                elif t == "EFIT" and cur is not None:
                    cur[1] = struct.unpack_from("<f", d, 0)[0]
                elif t == "CTDA" and cur is not None and len(d) >= 32:
                    cur[2].append(Cond(d))
        for rec in self.perk.values():
            rec["conds"] = []      # dieu kien cua perk
            rec["entry_conds"] = []
            rec["abilities"] = []  # spell cua entry Ability
            rec["av_mult"] = []    # (entry point, function, actor value) cua entry "... Actor Value Mult"
            in_entry = False
            entry_type = None
            ep_func = None
            for t, d in rec["subs"]:
                if t == "PRKE":
                    in_entry, entry_type, ep_func = True, d[0], None
                elif t == "PRKF":
                    in_entry, entry_type = False, None
                elif t == "DATA" and in_entry and entry_type == 1 and len(d) >= 4:
                    rec["abilities"].append(struct.unpack_from("<I", d, 0)[0])
                elif t == "DATA" and in_entry and entry_type == 2 and len(d) >= 2:
                    ep_func = (d[0], d[1])
                elif t == "EPFD" and in_entry and ep_func and ep_func[1] in AV_MULT_FUNCS and len(d) == 8:
                    av, mult = struct.unpack("<ff", d)
                    rec["av_mult"].append((ep_func[0], ep_func[1], int(av), mult))
                elif t == "CTDA" and len(d) >= 32:
                    (rec["entry_conds"] if in_entry else rec["conds"]).append(Cond(d))

    def name(self, fid):
        for table in (self.spel, self.perk, self.mgef, self.glob):
            if fid in table:
                r = table[fid]
                return r["edid"] or r["full"] or f"{fid:08X}"
        if fid == 0x14:
            return "PlayerRef"
        if fid == 0x7:
            return "Player"
        return f"{fid:08X}"

    def spell_scripted(self, rec):
        why = []
        for mfid, _mag, _c in rec["effects"]:
            m = self.mgef.get(mfid)
            if not m:
                continue
            if m["archetype"] == 1:
                why.append(f"{m['edid']} archetype Script")
            elif m["scripts"][0]:
                why.append(f"{m['edid']} VMAD {m['scripts'][1]}")
        return why

    def perk_scripted(self, rec):
        why = [f"perk VMAD {rec['scripts'][1]}"] if rec["scripts"][0] else []
        for sfid in rec["abilities"]:
            if sfid in self.spel:
                why += self.spell_scripted(self.spel[sfid])
        return why

    def all_conds(self, rec, kind):
        out = []
        if kind == "SPEL":
            for mfid, _mag, conds in rec["effects"]:
                out += conds
                if mfid in self.mgef:
                    out += self.mgef[mfid]["conds"]
        else:
            out += rec["conds"] + rec["entry_conds"]
            for sfid in rec["abilities"]:
                if sfid in self.spel:
                    out += self.all_conds(self.spel[sfid], "SPEL")
        return out

    def find_gift(self, text):
        """Giong logic cua plugin: 0xID, EditorID, ten spell / effect / perk."""
        key = norm(text)
        spells, perks = [], []
        m = re.fullmatch(r"0x([0-9a-fA-F]+)", text.strip())
        if m:
            local = int(m.group(1), 16) & 0xFFFFFF
            for table, out in ((self.spel, spells), (self.perk, perks)):
                out += [r for f, r in table.items() if r["own"] and (f & 0xFFFFFF) == local]
            return spells, perks
        for rec in self.spel.values():
            if not rec["own"] or rec["type"] != 4:
                continue
            names = [rec["edid"], rec["full"]] + [self.mgef[f]["full"] for f, _m, _c in rec["effects"] if f in self.mgef]
            if any(norm(n) == key for n in names):
                spells.append(rec)
        for rec in self.perk.values():
            if rec["own"] and key in (norm(rec["edid"]), norm(rec["full"])):
                perks.append(rec)
        return spells, perks


def norm(s):
    return s.replace("’", "'").replace("‘", "'").replace("ʼ", "'").strip().lower()


def perk_av_lines(rec):
    lines = []
    for ep, fn, av, mult in rec["av_mult"]:
        name = AV_NAMES.get(av, f"AV#{av}")
        lines.append(f"  - entry point {ep}: {AV_MULT_FUNCS[fn]}{name} {mult:g}" + (")" if fn == 14 else ""))
    if any(av == 38 for _e, _f, av, _m in rec["av_mult"]):
        lines.append("  - => scale theo favor qua VoiceRate (Wintersun: VoiceRate = favor x 0.1, toi da 10)")
    return lines


# --- Bao cao --------------------------------------------------------------------------------

def load_ini(path):
    cp = configparser.ConfigParser(strict=False, inline_comment_prefixes=None, interpolation=None)
    cp.optionxform = str
    cp.read(path, encoding="utf-8")
    return cp


def favor_summary(conds, names):
    vp = [c for c in conds if c.func in AV_FUNCS and c.p1 == 37]
    vr = [c for c in conds if c.func in AV_FUNCS and c.p1 == 38]
    # "== 1" la chi player; "== 0" (vd. muc tieu khong phai player) thi khong
    player = [c for c in conds if c.func in (72, 136) and c.p1 in (0x7, 0x14) and not c.is_global and
              ((c.op == 0 and c.value_f != 0) or (c.op == 1 and c.value_f == 0))]
    other = [c for c in conds if c not in vp + vr + player]
    lines = []
    for label, group in (("VoicePoints", vp), ("VoiceRate", vr), ("chi player", player), ("khac", other)):
        if group:
            shown = sorted({c.describe(names) for c in group})
            lines.append(f"  - {label}: " + "; ".join(shown[:12]) + (" ..." if len(shown) > 12 else ""))
    return lines


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plugin", required=True, help="file Wintersun .esp")
    ap.add_argument("--data", required=True, help="thu muc Data cua game (Skyrim.esm, DLC)")
    ap.add_argument("--ini", default=os.path.join(here, "..", "WintersunNPCs", "WintersunNPCs.ini"))
    ap.add_argument("--out", default=os.path.join(here, "wintersun_report.md"))
    ap.add_argument("--write-ini", help="ghi ban INI da thay Ability= bang EditorID")
    ap.add_argument("--extra", action="append", default=[], help="plugin them de tra faction/race")
    args = ap.parse_args()

    mod = Mod(Plugin(args.plugin, {"SPEL", "PERK", "MGEF", "GLOB"}))

    edids = {}  # lower EditorID -> (type, file, EditorID)
    for fname in ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"] + args.extra:
        path = fname if os.path.isabs(fname) else os.path.join(args.data, fname)
        if not os.path.isfile(path):
            print(f"Khong thay {path}", file=sys.stderr)
            continue
        pl = Plugin(path, {"FACT", "RACE"})
        for tag, fid, body in pl.records:
            e = next((d.split(b"\0")[0].decode("latin1") for t, d in subrecords(body) if t == "EDID"), "")
            if e:
                edids.setdefault(e.lower(), (tag, pl.name, e, fid & 0xFFFFFF if pl.own(fid) else fid))

    ini = load_ini(args.ini)
    out = [f"# Bao cao Wintersun cho WintersunNPCs", "",
           f"Plugin: `{mod.p.name}` (masters: {', '.join(mod.p.masters)}; localized: {mod.p.localized}, "
           f"strings doc duoc: {len(mod.p.strings)})", "",
           f"SPEL {sum(r['own'] for r in mod.spel.values())}, PERK {sum(r['own'] for r in mod.perk.values())}, "
           f"MGEF {sum(r['own'] for r in mod.mgef.values())} (record cua chinh Wintersun)", "",
           "## Luat trong INI", ""]
    fixes = {}
    for section in ini.sections():
        if not section.lower().startswith("rule."):
            continue
        s = ini[section]
        enabled = s.get("Enabled", "1").strip() != "0"
        out.append(f"### [{section}] {s.get('Deity', '')}{'' if enabled else ' (Enabled=0)'}")
        ability = s.get("Ability", "").strip()
        spells, perks = mod.find_gift(ability) if ability else ([], [])
        if not spells and not perks:
            out.append(f"- Gift `{ability}`: **KHONG TIM THAY**")
            close = difflib.get_close_matches(norm(ability), [norm(r["full"]) for r in mod.spel.values() if r["full"]] +
                                              [norm(r["full"]) for r in mod.perk.values() if r["full"]], n=5, cutoff=0.5)
            if close:
                out.append(f"  - ten gan dung: {', '.join(close)}")
        chosen = None
        for rec in spells:
            why = mod.spell_scripted(rec)
            out.append(f"- SPEL {rec['fid'] & 0xFFFFFF:06X} `{rec['edid']}` '{rec['full']}' "
                       f"({SPELL_TYPES.get(rec['type'], rec['type'])})" + (f" - **script**: {'; '.join(why)}" if why else " - khong script"))
            for mfid, mag, _c in rec["effects"]:
                m = mod.mgef.get(mfid)
                if m:
                    arche = ARCHETYPES[m["archetype"]] if 0 <= m["archetype"] < len(ARCHETYPES) else m["archetype"]
                    out.append(f"  - effect `{m['edid']}` '{m['full']}' {arche} AV#{m['av']} mag {mag:g}")
                else:
                    out.append(f"  - effect {mfid:08X} (cua plugin khac) mag {mag:g}")
            out += favor_summary(mod.all_conds(rec, "SPEL"), mod.name)
            if not why and chosen is None:
                chosen = rec
        for rec in perks:
            why = mod.perk_scripted(rec)
            out.append(f"- PERK {rec['fid'] & 0xFFFFFF:06X} `{rec['edid']}` '{rec['full']}'" +
                       (f" - **script**: {'; '.join(why)}" if why else " - khong script"))
            out += perk_av_lines(rec)
            out += favor_summary(mod.all_conds(rec, "PERK"), mod.name)
            if not why and chosen is None and not any(not mod.spell_scripted(r) for r in spells):
                chosen = rec
        if chosen is None:
            # Ability Follower (Boon1) co script: thu perk cung bac (WSN_X_Boon1_Spell_Ab -> WSN_X_Boon1_Perk)
            for rec in spells:
                m = re.fullmatch(r"(WSN_.+_Boon\d)_Spell_Ab", rec["edid"])
                perk = next((r for r in mod.perk.values() if r["own"] and m and r["edid"] == m.group(1) + "_Perk"), None)
                if perk and not mod.perk_scripted(perk):
                    out.append(f"- Goi y: perk cung bac `{perk['edid']}` khong script:")
                    out += perk_av_lines(perk)
                    out += favor_summary(mod.all_conds(perk, "PERK"), mod.name)
                    chosen = perk
                    break
        if chosen:
            out.append(f"- => plugin se dung `{chosen['edid']}`")
            if chosen["edid"] and norm(chosen["edid"]) != norm(ability):
                fixes[section] = chosen["edid"]
        elif spells or perks:
            out.append("- => moi ban deu co script, luat se bi bo")
        for key, kind in (("Factions", "FACT"), ("Races", "RACE")):
            for name in [x.strip() for x in s.get(key, "").split(",") if x.strip()]:
                if "|" in name:
                    out.append(f"- {kind} `{name}`: dang FormID, khong kiem")
                    continue
                hit = edids.get(name.lower())
                if hit and hit[0] == kind:
                    out.append(f"- {kind} `{name}` OK ({hit[1]} {hit[3]:06X})")
                else:
                    pool = [v[2] for v in edids.values() if v[0] == kind]
                    close = difflib.get_close_matches(name, pool, n=5, cutoff=0.6)
                    token = re.sub(r"(Faction|Race)$", "", name)[:8].lower()
                    sub = [p for p in pool if token and token in p.lower()][:8]
                    out.append(f"- {kind} `{name}`: **KHONG CO** - goi y: {', '.join(dict.fromkeys(close + sub)) or '(khong co)'}")
        out.append("")

    out += ["## Moi ability cua Wintersun", ""]
    for rec in sorted(mod.spel.values(), key=lambda r: r["edid"]):
        if rec["own"] and rec["type"] == 4:
            why = mod.spell_scripted(rec)
            vp = [c for c in mod.all_conds(rec, "SPEL") if c.func in AV_FUNCS and c.p1 in (37, 38)]
            out.append(f"- {rec['fid'] & 0xFFFFFF:06X} `{rec['edid']}` '{rec['full']}'" + (" [script]" if why else "") +
                       (" [favor]" if vp else ""))
    out += ["", "## Moi perk cua Wintersun", ""]
    for rec in sorted(mod.perk.values(), key=lambda r: r["edid"]):
        if rec["own"]:
            why = mod.perk_scripted(rec)
            vp = [c for c in mod.all_conds(rec, "PERK") if c.func in AV_FUNCS and c.p1 in (37, 38)]
            vp += [x for x in rec["av_mult"] if x[2] in (37, 38)]
            out.append(f"- {rec['fid'] & 0xFFFFFF:06X} `{rec['edid']}` '{rec['full']}'" + (" [script]" if why else "") +
                       (" [favor]" if vp else ""))

    with open(args.out, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")
    print(f"Da ghi {args.out}")

    if args.write_ini:
        text = open(args.ini, encoding="utf-8").read()
        for section, edid in fixes.items():
            pat = re.compile(r"(\[" + re.escape(section) + r"\][^\[]*?^Ability=)[^\r\n]*", re.M | re.S)
            text = pat.sub(lambda m: m.group(1) + edid, text, count=1)
        with open(args.write_ini, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"Da ghi {args.write_ini} ({len(fixes)} Ability= doi sang EditorID)")


if __name__ == "__main__":
    main()
