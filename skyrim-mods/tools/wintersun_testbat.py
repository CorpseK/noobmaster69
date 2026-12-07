"""Tao file bat (lenh console "bat <ten>") de spawn nhanh NPC chac chan nhan gift cua WintersunNPCs.

Doc NPC_/RACE cua Skyrim.esm + DLC (+ --extra, vd USSEP, de lay ban override), lam lai dung bo loc va phep roll
co dinh cua plugin (Mix(FormID ^ HashText(ten luat)) % 100 < Chance), roi chon vai NPC moi luat.

  py -I wintersun_testbat.py --data "<Skyrim>\\Data" --out "<Skyrim>" [--extra "<USSEP.esp>"] [--per-rule 2]

Ghi ra <out>\\wsn_friendly.txt, <out>\\wsn_hostile.txt (de trong thu muc game, canh SkyrimSE.exe) va
<out>\\wsn_test_list.txt (NPC nao, luat nao). Trong game: mo console, go "bat wsn_friendly".
"""
import argparse
import configparser
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wintersun_dump import Plugin, subrecords  # noqa: E402

MASTERS = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"]
ACTOR_TYPE_NPC = 0x013794
POTENTIAL_FOLLOWER, CURRENT_FOLLOWER = 0x05C84D, 0x05C84E
# Phe thuong danh player ngay khi gap
HOSTILE_RULES = {"thalmor", "necromancers", "vampires", "forsworn", "darkbrotherhood"}
M64 = (1 << 64) - 1


def mix(x):
    x = (x + 0x9E3779B97F4A7C15) & M64
    x = ((x ^ (x >> 30)) * 0xBF58476D1CE4E5B9) & M64
    x = ((x ^ (x >> 27)) * 0x94D049BB133111EB) & M64
    return x ^ (x >> 31)


def hash_text(text):
    h = 1469598103934665603
    for b in text.lower().encode("latin1"):
        h = ((h ^ b) * 1099511628211) & M64
    return h


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True, help="thu muc game (canh SkyrimSE.exe)")
    ap.add_argument("--ini", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "WintersunNPCs",
                                                  "WintersunNPCs.ini"))
    ap.add_argument("--extra", action="append", default=[], help="plugin override (vd USSEP)")
    ap.add_argument("--per-rule", type=int, default=2)
    ap.add_argument("--leveled", type=int, default=4, help="so NPC leveled spawn moi luat phe (moi con Chance%% nhan gift)")
    args = ap.parse_args()

    load_index = {n.lower(): i for i, n in enumerate(MASTERS)}
    npcs, races, edid_to_fid = {}, {}, {}
    for fname in MASTERS + args.extra:
        path = fname if os.path.isabs(fname) else os.path.join(args.data, fname)
        if not os.path.isfile(path):
            print(f"Khong thay {path}", file=sys.stderr)
            continue
        pl = Plugin(path, {"NPC_", "RACE", "FACT"})
        names = [m.lower() for m in pl.masters] + [pl.name.lower()]

        def runtime(fid):
            origin = names[min(fid >> 24, len(names) - 1)]
            return None if origin not in load_index else (load_index[origin] << 24) | (fid & 0xFFFFFF)

        for tag, fid, body in pl.records:
            rid = runtime(fid)
            if rid is None:
                continue  # record moi cua plugin --extra: bo qua
            subs = list(subrecords(body))
            get = lambda t: next((d for s, d in subs if s == t), None)  # noqa: E731
            edid = (get("EDID") or b"").split(b"\0")[0].decode("latin1")
            if tag == "FACT":
                edid_to_fid[edid.lower()] = ("FACT", rid)
            elif tag == "RACE":
                edid_to_fid[edid.lower()] = ("RACE", rid)
                kw = get("KWDA") or b""
                kws = {runtime(k) for k in struct.unpack(f"<{len(kw) // 4}I", kw)}
                data = get("DATA") or b""
                flags = struct.unpack_from("<I", data, 32)[0] if len(data) >= 36 else 0
                races[rid] = {"edid": edid, "npc": ACTOR_TYPE_NPC in kws, "child": bool(flags & 0x4)}
            else:
                acbs = get("ACBS") or b"\0" * 24
                flags, = struct.unpack_from("<I", acbs, 0)
                level, cmin, cmax = struct.unpack_from("<HHH", acbs, 8)
                tflags, = struct.unpack_from("<H", acbs, 18)
                facs = [(runtime(struct.unpack_from("<I", d, 0)[0]), struct.unpack_from("<b", d, 4)[0])
                        for s, d in subs if s == "SNAM" and len(d) >= 5]
                rnam, tplt = get("RNAM"), get("TPLT")
                full = get("FULL")
                npcs[rid] = {
                    "edid": edid, "full": pl.text(full) if full else "", "flags": flags, "level": level,
                    "cmax": cmax, "tflags": tflags, "factions": facs,
                    "race": runtime(struct.unpack("<I", rnam)[0]) if rnam else None,
                    "tplt": runtime(struct.unpack("<I", tplt)[0]) if tplt else None,
                }

    def factions_of(rid):
        n = npcs[rid]
        for _ in range(8):
            if not (n["tflags"] & 0x4) or not n["tplt"] or n["tplt"] not in npcs:
                break
            n = npcs[n["tplt"]]
        return {f for f, rank in n["factions"] if rank >= 0}

    ini = configparser.ConfigParser(strict=False, interpolation=None)
    ini.optionxform = str
    ini.read(args.ini, encoding="utf-8")
    g = ini["General"] if ini.has_section("General") else {}
    skip_unique = g.get("bSkipUnique", "0").strip() == "1"
    skip_essential = g.get("bSkipEssential", "1").strip() == "1"
    skip_protected = g.get("bSkipProtected", "0").strip() == "1"
    skip_followers = g.get("bSkipFollowers", "1").strip() == "1"

    rules = []
    for sec in ini.sections():
        if not sec.lower().startswith("rule.") or ini[sec].get("Enabled", "1").strip() == "0":
            continue
        s = ini[sec]
        ids = lambda key, kind: {edid_to_fid[x.strip().lower()][1] for x in s.get(key, "").split(",")  # noqa: E731
                                 if x.strip() and edid_to_fid.get(x.strip().lower(), ("",))[0] == kind}
        rules.append({"name": sec[5:], "deity": s.get("Deity", ""), "factions": ids("Factions", "FACT"),
                      "races": ids("Races", "RACE"), "chance": int(s.get("Chance", "30")),
                      "min": int(s.get("MinLevel", "1")), "hits": [], "leveled": []})

    for rid in sorted(npcs):
        n = npcs[rid]
        race = races.get(n["race"])
        if not race or not race["npc"] or race["child"]:
            continue
        f = n["flags"]
        facs = factions_of(rid)
        if n["tplt"] and n["tflags"] & 0x8:
            # NPC leveled: plugin xet luc load (bLeveledNPCs), theo faction; race thi phu thuoc template nen bo
            if not (f & 0x22) and not facs & {POTENTIAL_FOLLOWER, CURRENT_FOLLOWER}:
                r = next((r for r in rules if facs & r["factions"]), None)
                if r:
                    r["leveled"].append(rid)
            continue
        if (skip_unique and f & 0x20) or (skip_essential and f & 0x2) or (skip_protected and f & 0x800):
            continue
        if skip_followers and facs & {POTENTIAL_FOLLOWER, CURRENT_FOLLOWER}:
            continue
        for r in rules:
            if not (n["race"] in r["races"] or facs & r["factions"]):
                continue
            if r["min"] > 1:
                ok = (n["cmax"] == 0 or n["cmax"] >= r["min"]) if f & 0x80 else n["level"] >= r["min"]
                if not ok:
                    break
            if mix(rid ^ hash_text(r["name"])) % 100 < r["chance"]:
                r["hits"].append(rid)
            break

    def score(rid):  # uu tien NPC khong unique, khong co template, co ten
        n = npcs[rid]
        return (bool(n["flags"] & 0x20), bool(n["tplt"]), not n["full"], n["edid"])

    friendly, hostile, listing = [], [], []
    for r in rules:
        pick = sorted(r["hits"], key=score)[:args.per_rule]
        hostile_rule = r["name"].lower() in HOSTILE_RULES
        listing.append(f"[{r['name']}] {r['deity']}: {len(r['hits'])} base NPC nhan gift"
                       f"{' (thu dich)' if hostile_rule else ''}")
        for rid in pick:
            n = npcs[rid]
            listing.append(f"  {rid:08X}  {n['edid']}  '{n['full']}'{'  [unique]' if n['flags'] & 0x20 else ''}")
            (hostile if hostile_rule else friendly).append(f"player.placeatme {rid:08X} 1")
        if r["leveled"] and args.leveled > 0:
            lv = sorted(r["leveled"], key=lambda x: npcs[x]["edid"])[0]
            listing.append(f"  leveled: {len(r['leveled'])} base, spawn {args.leveled} x {lv:08X} {npcs[lv]['edid']}"
                           f" (moi con {r['chance']}% nhan gift)")
            (hostile if hostile_rule else friendly).append(f"player.placeatme {lv:08X} {args.leveled}")
    for fname, lines in (("wsn_friendly.txt", friendly), ("wsn_hostile.txt", hostile)):
        with open(os.path.join(args.out, fname), "w", encoding="ascii", newline="\r\n") as fh:
            fh.write("\n".join(lines) + "\n")
    with open(os.path.join(args.out, "wsn_test_list.txt"), "w", encoding="utf-8", newline="\r\n") as fh:
        fh.write("\n".join(listing) + "\n")
    print("\n".join(listing))
    print(f"\nDa ghi wsn_friendly.txt ({len(friendly)} NPC), wsn_hostile.txt ({len(hostile)} NPC) vao {args.out}")


if __name__ == "__main__":
    main()
