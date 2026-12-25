"""Build GenericFollowerDialogueExpansion.esp (ESL-flagged) and jobs.json for f5gen.py from lines.csv.

usage: python build_esl.py [outdir]
outdir gets:  GenericFollowerDialogueExpansion.esp, Seq/GenericFollowerDialogueExpansion.seq, Scripts/Source/*.psc (copied),
              jobs.json (f5gen.py format: [m, plugin, voicetype, fuz name, text]) and fuz_names.csv.
Only Skyrim.esm is a master. DLC and Survival Mode forms are looked up by the script at run time.
"""
import csv, os, shutil, struct, sys, json

HERE = os.path.dirname(os.path.abspath(__file__))
ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
OUT = ARGS[0] if ARGS else os.path.join(HERE, "build")
# --test=ids.txt: only the line ids listed in the file, and comments on every location change with no cooldown
TEST = next((a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("--test=")), None)
PLUGIN = "GenericFollowerDialogueExpansion.esp"
MASTERS = ["Skyrim.esm"]
QUEST_EDID = "GFDE"          # keep <= 10 chars: voice file names use it untruncated
SK = lambda x: x                # Skyrim.esm forms keep index 00
OWN = len(MASTERS) << 24

VOICES = {"FemaleEvenToned": 0x13ADD, "FemaleYoungEager": 0x13ADC, "FemaleSultry": 0x13AE0,
          "FemaleCommoner": 0x13ADE, "FemaleNord": 0x13AE7, "FemaleElfHaughty": 0x13AF1,
          "FemaleDarkElf": 0x13AF3, "FemaleArgonian": 0x13AEF, "FemaleKhajiit": 0x13AED,
          "FemaleOrc": 0x13AEB, "FemaleCommander": 0x13AE3, "FemaleCondescending": 0x13AE4,
          "FemaleCoward": 0x13AE5, "FemaleOldGrumpy": 0x13AE2, "FemaleOldKindly": 0x13AE1,
          "FemaleShrill": 0x13BC3, "FemaleSoldier": 0x1B560}
EMOTION = {"Neutral": 0, "Anger": 1, "Disgust": 2, "Fear": 3, "Sad": 4, "Happy": 5, "Surprise": 6, "Puzzled": 7}
# condition_note text -> condition function that must be 0
NOTES = [("ulfric alive", 84, 0x1414D),               # GetDeadCount Ulfric
         ("before heart of dibella", 543, 0x23B6C)]    # GetQuestCompleted T01: afterwards the player may enter the sanctum
RACES = {"Altmer": (0x13743, 0x88840), "Dunmer": (0x13742, 0x8883D)}

# context -> how the script triggers it (all FormIDs checked against Skyrim.esm 1.6.1170)
HOLDS = {"Whiterun": 0x16772, "Haafingar": 0x16770, "Falkreath": 0x1676F, "Hjaalmarch": 0x1676E, "Pale": 0x1676D,
         "Rift": 0x1676C, "Winterhold": 0x1676B, "Eastmarch": 0x1676A, "Reach": 0x16769}
PLACES = [  # most specific first: temples and special places sit inside cities and holds
    ("Temple_Dibella", 0x1F317), ("Temple_Kynareth", 0x1F87D), ("Temple_Mara", 0x2264E), ("Temple_Talos", 0x209F6),
    ("Temple_Divines", 0x200A3), ("Special_College", 0x76F3A), ("Special_HighHrothgar", 0x18E34),
    ("Special_Blackreach", 0x18EE8), ("Special_SkyHaven", 0x18E42), ("Special_Azura", 0x92497),
    ("Special_Boethiah", 0xF5BA7), ("Special_Meridia", 0x19260), ("Special_Labyrinthian", 0x19262),
    ("City_Whiterun", 0x18A56), ("City_Solitude", 0x18A5A), ("City_Windhelm", 0x18A57), ("City_Riften", 0x18A58),
    ("City_Markarth", 0x18A59), ("Town_Riverwood", 0x13163), ("Town_Rorikstead", 0x18A47),
    ("Town_Ivarstead", 0x18A4B), ("Town_DragonBridge", 0x18A46)]
TYPES = [("Loc_DwemerRuin", 0x130E3), ("Loc_DraugrCrypt", 0x130E2), ("Loc_FalmerHive", 0x130E4),
         ("Loc_VampireLair", 0x130EB), ("Loc_ForswornCamp", 0x130EE), ("Loc_HagravenNest", 0x130E6),
         ("Loc_BanditCamp", 0x130DF), ("Loc_WarlockLair", 0x130EC), ("Loc_DragonLair", 0x130E0),
         ("Loc_Mine", 0x18EF1), ("Loc_MilitaryFort", 0x130E7), ("Loc_AnimalDen", 0x130DE)]
SINGLE = {"Boss_Start": "BossStartTopic", "Boss_Defeated": "BossDefeatedTopic", "Weather_Rain": "RainTopic",
          "Weather_Snow": "SnowTopic", "Weather_Clear": "ClearTopic", "Time_Night": "NightTopic",
          "Time_Dawn": "DawnTopic", "Survival_Cold": "ColdTopic", "Survival_Warm": "WarmTopic",
          "Survival_Hungry": "HungryTopic", "Survival_Tired": "TiredTopic"}
# (context, quest FormID or 0 for DLC, stage, extra code) -- alternative endings of one quest first
QUESTS = [
    ("Daedric_BlackStar", 0x28AD6, 110, 0), ("Daedric_AzuraStar", 0x28AD6, 100, 0),
    ("Daedric_Boethiah", 0x4D8D6, 40, 0),
    ("Daedric_ClavicusAxe", 0x1BFC4, 155, 0), ("Daedric_ClavicusMasque", 0x1BFC4, 200, 0),
    ("Daedric_HermaeusMora", 0x2D512, 100, 0),
    ("Daedric_HircineRing", 0x2A49A, 105, 0), ("Daedric_HircineHide", 0x2A49A, 100, 0),
    ("Daedric_Malacath", 0x3B681, 200, 0),
    ("Daedric_RazorSpared", 0x240B8, 150, 0), ("Daedric_RazorKilled", 0x240B8, 100, 0),
    ("Daedric_EbonyBlade", 0x4A37B, 80, 0), ("Daedric_Meridia", 0x4E4E1, 500, 0),
    ("Daedric_MolagBal", 0x22F08, 200, 0),
    ("Daedric_NamiraRefused", 0x2C358, 250, 0), ("Daedric_NamiraJoined", 0x2C358, 100, 0),
    ("Daedric_Peryite", 0x8998D, 75, 0), ("Daedric_Sanguine", 0x1BB9B, 200, 0),
    ("Daedric_Sheogorath", 0x2AC68, 200, 0),
    ("Daedric_VaerminaSpared", 0x242AF, 200, 1), ("Daedric_VaerminaKilled", 0x242AF, 200, 2),
    ("Questline_MainAlduin", 0x46EF2, 200, 0), ("Questline_Companions", 0x1CEF6, 200, 0),
    ("Questline_College", 0x1F258, 200, 0), ("Questline_ThievesGuild", 0x21555, 200, 0),
    ("Questline_DarkBrotherhoodDestroyed", 0x934FB, 200, 0), ("Questline_DarkBrotherhood", 0x1EA59, 200, 0),
    ("Questline_CivilWarImperial", 0x29940, 255, 3), ("Questline_CivilWarStormcloak", 0x29940, 255, 4),
    ("Questline_DawnguardHunters", 0, 200, 5), ("Questline_DawnguardVampires", 0, 200, 6),
    ("Questline_Dragonborn", 0, 550, 7)]
BOSS_LCRT, CW_IMP, CW_SONS, ERANDUR = 0x130F7, 0x2BF9A, 0x2BF9B, 0x24280


U32 = lambda v: struct.pack("<I", v)
Z = lambda s: s.encode("cp1252") + b"\0"
def wstr(s): b = s.encode(); return struct.pack("<H", len(b)) + b
def objv(fid): return struct.pack("<HhI", 0, -1, fid)
def p_obj(n, fid): return wstr(n) + bytes([1, 1]) + objv(fid)
def p_float(n, v): return wstr(n) + bytes([4, 1]) + struct.pack("<f", v)
def p_int(n, v): return wstr(n) + bytes([3, 1]) + struct.pack("<i", v)
def p_objs(n, fids): return wstr(n) + bytes([11, 1]) + U32(len(fids)) + b"".join(objv(f) for f in fids)
def p_ints(n, vs): return wstr(n) + bytes([13, 1]) + U32(len(vs)) + b"".join(struct.pack("<i", v) for v in vs)
def ctda(op, val, func, p1=0, p2=0, runon=0, ref=0):
    return ("CTDA", struct.pack("<B3sfH2sIIIIi", op << 5, b"\0\0\0", val, func, b"\0\0", p1, p2, runon, ref, -1))
def sub(s, d):
    if len(d) > 0xFFFF: return b"XXXX" + struct.pack("<HI", 4, len(d)) + s.encode() + struct.pack("<H", 0) + d
    return s.encode() + struct.pack("<H", len(d)) + d
def rec(t, fid, fl, subs):
    b = b"".join(sub(s, d) for s, d in subs); return t.encode() + struct.pack("<IIIIHH", len(b), fl, fid, 0, 44, 0) + b
def grup(label, gtype, content): return b"GRUP" + struct.pack("<I", 24 + len(content)) + label + struct.pack("<iHHI", gtype, 0, 0, 0) + content


def main():
    rows = list(csv.DictReader(open(os.path.join(HERE, "lines.csv"), encoding="utf-8")))
    if TEST:
        keep = {l.strip() for l in open(TEST, encoding="utf-8") if l.strip() and not l.startswith("#")}
        rows = [r for r in rows if r["id"] in keep]
        assert len(rows) == len(keep), keep - {r["id"] for r in rows}
    contexts = list(dict.fromkeys(r["context"] for r in rows))
    known = set(SINGLE) | {"Hold_" + h for h in HOLDS} | {c for c, _ in PLACES} | {c for c, _ in TYPES} | {q[0] for q in QUESTS}
    missing = [c for c in contexts if c not in known]
    assert not missing, f"contexts without a trigger: {missing}"
    assert len(contexts) <= 128, "Papyrus arrays hold at most 128 topics"
    unknown_v = {r["voice"] for r in rows} - set(VOICES)
    assert not unknown_v, unknown_v

    nxt = [0x800]
    def newid():
        f = OWN | nxt[0]; nxt[0] += 1; assert nxt[0] <= 0x1000, "ESL range full"; return f
    quest = newid()
    topic_id, topic_edid = {}, {}
    for i, c in enumerate(contexts):
        topic_id[c] = newid()
        e = f"LC{i:02d}{c.split('_', 1)[1]}"[:15]     # <= 15 chars: voice file names use it untruncated
        topic_edid[c] = e
    tix = {c: i for i, c in enumerate(contexts)}
    used_voices = sorted({r["voice"] for r in rows})

    infos, jobs, names = {c: [] for c in contexts}, [], []
    for r in rows:
        fid = newid(); c = r["context"]
        cond = [ctda(0, 1.0, 426, VOICES[r["voice"]])]                     # GetIsVoiceType == 1 (speaker)
        note = r["condition_note"].lower()
        for race, ids in RACES.items():
            if f"not {race.lower()}" in note:
                cond += [ctda(0, 0.0, 69, rid, 0, 2, 0x14) for rid in ids]  # player GetIsRace == 0
        for key, func, form in NOTES:
            if key in note: cond.append(ctda(0, 0.0, func, form))
        trdt = struct.pack("<IIIB3sIB3s", EMOTION[r["emotion"]], 50, 0, 1, b"\0\0\0", 0, 1, b"\0\0\0")
        infos[c].append(("INFO", fid, 0, [("ENAM", struct.pack("<HH", 0x0002, 0)), ("CNAM", b"\0"), ("TRDT", trdt),
                                          ("NAM1", Z(r["line"])), ("NAM2", b"\0"), ("NAM3", b"\0")] + cond))
        fuz = f"{QUEST_EDID}_{topic_edid[c]}_{fid & 0xFFFFFF:08X}_1.fuz".lower()
        jobs.append([r["id"], PLUGIN.lower(), r["voice"].lower(), fuz, r["line"]])
        names.append([r["id"], r["voice"], fuz, r["line"]])

    # Say() is silent for a custom topic without a dialogue branch, so every topic gets a normal branch.
    # Ids come after the infos: voice file names depend on the info ids.
    branch_id = {c: newid() for c in contexts}

    # quest: start game enabled, player alias with the script
    sc = "GFDE_PlayerAlias"
    props = [p_objs("Topics", [topic_id[c] for c in contexts]),
             p_objs("Voices", [VOICES[v] for v in used_voices])]
    pl = [(c, f) for c, f in PLACES if c in tix]
    props += [p_objs("PlaceLocs", [f for _, f in pl]), p_ints("PlaceTopic", [tix[c] for c, _ in pl])]
    ty = [(c, f) for c, f in TYPES if c in tix]
    props += [p_objs("TypeKeywords", [f for _, f in ty]), p_ints("TypeTopic", [tix[c] for c, _ in ty])]
    ho = [(f"Hold_{h}", f) for h, f in HOLDS.items() if f"Hold_{h}" in tix]
    props += [p_objs("HoldLocs", [f for _, f in ho]), p_ints("HoldTopic", [tix[c] for c, _ in ho])]
    props += [p_obj("BossRefType", BOSS_LCRT)] + [p_int(p, tix[c]) for c, p in SINGLE.items() if c in tix]
    qs = [q for q in QUESTS if q[0] in tix]
    assert len(qs) <= 64
    props += [p_objs("Quests", [q[1] for q in qs]), p_ints("QuestStage", [q[2] for q in qs]),
              p_ints("QuestTopic", [tix[q[0]] for q in qs]), p_ints("QuestExtra", [q[3] for q in qs]),
              p_obj("CWImperialFaction", CW_IMP), p_obj("CWSonsFaction", CW_SONS), p_obj("ErandurRef", ERANDUR)]
    if TEST:
        props += [p_int("ChangesBetweenComments", 1), p_float("CooldownDays", 0.0), p_float("MinGapDays", 0.0)]
    alias_script = wstr(sc) + b"\0" + struct.pack("<H", len(props)) + b"".join(props)
    vmad = (struct.pack("<hhH", 5, 2, 0)                          # no quest script
            + b"\x02" + struct.pack("<H", 0) + wstr("")             # no fragments
            + struct.pack("<H", 1) + struct.pack("<HhI", 0, 0, quest)   # one alias script: alias 0
            + struct.pack("<hhH", 5, 2, 1) + alias_script)
    qrec = ("QUST", quest, 0, [("EDID", Z(QUEST_EDID)), ("VMAD", vmad), ("FULL", Z("Generic Follower Dialogue Expansion")),
                               ("DNAM", struct.pack("<HBBiI", 0x0011, 60, 0, 0, 0)), ("NEXT", b""), ("ANAM", U32(1)),
                               ("ALST", U32(0)), ("ALID", Z("Player")), ("FNAM", U32(0)), ("ALFR", U32(0x14)),
                               ("VTCK", U32(0)), ("ALED", b"")])

    count = 1 + 1   # QUST group + quest
    dial = b""
    for c in contexts:
        d = rec("DIAL", topic_id[c], 0, [("EDID", Z(topic_edid[c])), ("PNAM", struct.pack("<f", 50.0)),
                                         ("BNAM", U32(branch_id[c])),
                                         ("QNAM", U32(quest)), ("DATA", bytes(4)), ("SNAM", b"CUST"),
                                         ("TIFC", U32(len(infos[c])))])
        dial += d + grup(U32(topic_id[c]), 7, b"".join(rec(*i) for i in infos[c]))
        count += 2 + len(infos[c])
    count += 1
    branches = b"".join(rec("DLBR", branch_id[c], 0, [("EDID", Z(f"GFDE{topic_edid[c]}Branch")), ("QNAM", U32(quest)),
                                                      ("TNAM", U32(0)), ("DNAM", U32(0)), ("SNAM", U32(topic_id[c]))])
                        for c in contexts)
    count += 1 + len(contexts)
    body = grup(b"DIAL", 0, dial) + grup(b"QUST", 0, rec(*qrec)) + grup(b"DLBR", 0, branches)
    hdr = [("HEDR", struct.pack("<fiI", 1.71, count, nxt[0])), ("CNAM", Z("Corpse.K")),
           ("SNAM", Z("Followers with vanilla female voices comment on places, weather, bosses and quests."))]
    for m in MASTERS: hdr += [("MAST", Z(m)), ("DATA", bytes(8))]
    os.makedirs(os.path.join(OUT, "Seq"), exist_ok=True)
    open(os.path.join(OUT, PLUGIN), "wb").write(rec("TES4", 0, 0x200, hdr) + body)
    open(os.path.join(OUT, "Seq", PLUGIN[:-4] + ".seq"), "wb").write(U32(quest))
    src = os.path.join(OUT, "Scripts", "Source"); os.makedirs(src, exist_ok=True)
    shutil.copy2(os.path.join(HERE, "Scripts", "Source", sc + ".psc"), src)
    json.dump(jobs, open(os.path.join(OUT, "jobs.json"), "w", encoding="utf-8"), indent=0)
    with open(os.path.join(OUT, "fuz_names.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh); w.writerow(["id", "voice", "fuz", "line"]); w.writerows(names)
    print(f"{PLUGIN}: {len(contexts)} topics, {len(rows)} lines, ids up to {nxt[0] - 1:X}, records {count}")


if __name__ == "__main__":
    main()
