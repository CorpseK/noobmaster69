"""Build ShahveeVoice.esp (ESL-flagged) + xVASynth batch CSV + voice file list from ShahveeVoice/dialogue.json.

  py -I build_shahvee_voice.py ..\\ShahveeVoice\\dialogue.json --out <folder>

Output:
  ShahveeVoice.esp      new quest + dialogue only (no vanilla record is overridden)
  xvasynth_batch.csv    one row per line to synthesize; out_path = the .wav the game expects
  lines.tsv             FormID, voice file, text (for checking)
Voice files: Sound\\Voice\\ShahveeVoice.esp\\FemaleArgonian\\<Quest>_<Topic>_<FormID>_<n>.wav -> .lip/.fuz later.
Pure Python 3.9+, no extra packages.
"""
import argparse, csv, json, os, struct

FUNCS = {  # Skyrim condition function index (checked against vanilla INFO conditions in Skyrim.esm)
    "GetIsID": 72, "GetInFaction": 71, "GetIsRace": 69, "GetPCIsRace": 130, "GetInCurrentLoc": 359,
    "GetRelationshipRank": 403, "GetStageDone": 59, "IsRaining": 62,
}
OPS = {"==": 0, "!=": 1, ">": 2, ">=": 3, "<": 4, "<=": 5}
EMO = {"neutral": 0, "anger": 1, "disgust": 2, "fear": 3, "sad": 4, "happy": 5, "surprise": 6, "puzzled": 7}
TYPES = {"hello": (7, 0x49, b"HELO"), "idle": (7, 0x58, b"IDLE"), "topic": (0, 0, b"CUST")}
MASTERS = ["Skyrim.esm", "Update.esm"]
PLAYER_REF = 0x14
VERSION = 44  # Skyrim SE form version


def zs(s): return s.encode("cp1252") + b"\0"
def sub(t, data): return t.encode() + struct.pack("<H", len(data)) + data
def rec(t, fid, body, flags=0):
    return t.encode() + struct.pack("<IIIIHH", len(body), flags, fid, 0, VERSION, 0) + body
def grup(label, gtype, content):
    lab = label if isinstance(label, bytes) else struct.pack("<I", label)
    return b"GRUP" + struct.pack("<I", 24 + len(content)) + lab + struct.pack("<iHHI", gtype, 0, 0, 0) + content


def form(ref):
    """'Skyrim.esm:0001411A' -> FormID in our plugin's master space; 'PLAYER' -> player ref."""
    if ref == "PLAYER": return PLAYER_REF
    if isinstance(ref, int): return ref
    plugin, hexid = ref.split(":")
    return (MASTERS.index(plugin) << 24) | (int(hexid, 16) & 0xFFFFFF)


def ctda(func, p1, p2, op, value, orflag=False):
    flags = OPS[op] << 5 | (1 if orflag else 0)
    return sub("CTDA", struct.pack("<B3sfHHIIIIi", flags, b"\0" * 3, float(value), FUNCS[func], 0,
                                   form(p1), form(p2), 0, 0, -1))


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("json"); ap.add_argument("--out", required=True)
    ap.add_argument("--xva-voice", default="sk_femaleargonian", help="xVASynth voice id (models/skyrim/<id>.json)")
    ap.add_argument("--pacing", type=float, default=1.15, help="xVASynth pace: >1 = slower (multiplies durations)")
    ap.add_argument("--voice-root", default=".", help="folder that will hold Sound\\Voice; '.' = xVASynth batch output folder")
    a = ap.parse_args()
    cfg = json.load(open(a.json, encoding="utf-8")); os.makedirs(a.out, exist_ok=True)
    plugin, vtype = cfg["plugin"], cfg["voice_type"]
    self_idx = len(MASTERS) << 24
    next_id = [0x800]
    def new_id():
        fid = self_idx | next_id[0]; next_id[0] += 1
        if next_id[0] > 0xFFF: raise SystemExit("too many records for an ESL (max 2048)")
        return fid

    q = cfg["quest"]; qid = new_id()
    quest = rec("QUST", qid, sub("EDID", zs(q["edid"])) + sub("FULL", zs(q["name"]))
                + sub("DNAM", struct.pack("<HBBII", 0x0001, q.get("priority", 50), 0, 0, 0))  # Start Game Enabled
                + sub("NEXT", b"") + sub("ANAM", struct.pack("<I", 0)))
    conds = cfg["conditions"]
    base = [c for c in conds["SHAHVEE"]]
    dials, dlbrs, rows, n_rec = [], [], [], 1
    for t in cfg["topics"]:
        cat, subtype, sname = TYPES[t["type"]]
        did = new_id(); bid = new_id() if t["type"] == "topic" else None
        infos = b""
        for inf in t["infos"]:
            iid = new_id(); body = sub("ENAM", struct.pack("<HH", 0x0002 if t["type"] != "topic" else 0, 0))  # Random
            body += sub("CNAM", b"\0")
            for n, line in enumerate(inf["lines"], 1):
                body += sub("TRDT", struct.pack("<II4sB3sIB3s", EMO[inf.get("emotion", "neutral")], 50, b"\0" * 4, n,
                                                b"\0" * 3, 0, 1, b"\0" * 3))
                body += sub("NAM1", zs(line)) + sub("NAM2", zs(inf.get("note", ""))) + sub("NAM3", b"\0")
                wav = "{}_{}_{:08X}_{}.wav".format(q["edid"][:10], t["edid"][:15], iid & 0xFFFFFF, n)
                rows.append(("%08X" % iid, wav, line, inf.get("pacing", cfg.get("pacing", a.pacing))))
            for c in base:
                body += ctda(*c[:5])
            for name in inf["when"]:
                for c in conds[name]:
                    body += ctda(*c[:5], orflag="OR" in c[5:])
            infos += rec("INFO", iid, body); n_rec += 1
        dbody = sub("EDID", zs(t["edid"]))
        if t["type"] == "topic": dbody += sub("FULL", zs(t["prompt"]))
        dbody += sub("PNAM", struct.pack("<f", 50.0))
        if bid: dbody += sub("BNAM", struct.pack("<I", bid))
        dbody += sub("QNAM", struct.pack("<I", qid)) + sub("DATA", struct.pack("<BBH", 0, cat, subtype))
        dbody += sub("SNAM", sname) + sub("TIFC", struct.pack("<I", len(t["infos"])))
        dials.append(rec("DIAL", did, dbody) + grup(did, 7, infos)); n_rec += 1 + 1
        if bid:
            dlbrs.append(rec("DLBR", bid, sub("EDID", zs(t["edid"] + "Branch")) + sub("QNAM", struct.pack("<I", qid))
                             + sub("TNAM", struct.pack("<I", 0)) + sub("DNAM", struct.pack("<I", 1))  # top-level
                             + sub("SNAM", struct.pack("<I", did)))); n_rec += 1

    groups = grup(b"QUST", 0, quest) + (grup(b"DIAL", 0, b"".join(dials)) if dials else b"")
    groups += grup(b"DLBR", 0, b"".join(dlbrs)) if dlbrs else b""
    n_rec += 3
    head = sub("HEDR", struct.pack("<fII", 1.71, n_rec, next_id[0])) + sub("CNAM", zs(cfg.get("author", "")))
    head += sub("SNAM", zs("Voice expansion for Shahvee. Generated by build_shahvee_voice.py"))
    for m in MASTERS: head += sub("MAST", zs(m)) + sub("DATA", b"\0" * 8)
    data = rec("TES4", 0, head, flags=0x200) + groups  # 0x200 = ESL (light)
    open(os.path.join(a.out, plugin), "wb").write(data)

    vdir = "{}/Sound/Voice/{}/{}/".format(a.voice_root.replace("\\", "/").rstrip("/"), plugin, vtype)
    with open(os.path.join(a.out, "xvasynth_batch.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f); w.writerow(["game_id", "voice_id", "text", "out_path", "pacing"])
        for fid, wav, line, pace in rows: w.writerow(["skyrim", a.xva_voice, line, vdir + wav, pace])
    with open(os.path.join(a.out, "lines.tsv"), "w", encoding="utf-8") as f:
        for r in rows: f.write("\t".join(map(str, r)) + "\n")
    print("{}: {} records, {} voice lines -> {}".format(plugin, n_rec, len(rows), a.out))


if __name__ == "__main__":
    main()
