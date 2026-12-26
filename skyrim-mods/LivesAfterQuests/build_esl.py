"""Build LivesAfterQuests.esp (ESL flag, only master Skyrim.esm) and its .seq file.

usage: python build_esl.py [outdir]      (default: build/)
The Papyrus scripts are compiled separately, see README.md.
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "build")
PLUGIN = "LivesAfterQuests.esp"
MASTERS = ["Skyrim.esm"]
OWN = len(MASTERS) << 24
QUEST, PACKAGE, TOPIC, BRANCH, INFO = (OWN | i for i in range(0x800, 0x805))

# Skyrim.esm
PLAYER = 0x14
FROSTMERE_QST, EISA = 0x0CF915, 0x0D001A
IRONBIND_QST, SALMA = 0x06CD54, 0x06CD5A
INN_CELL, INN_MARKER = 0x013A5D, 0x020059           # NightgateInn, XMarker in the middle of the hall
INN_BED_FACTION = 0x0D2995                          # owns the guest bed 027E57
POTENTIAL_FOLLOWER, CURRENT_FOLLOWER = 0x05C84D, 0x05C84E
FOLLOWER_COUNT = 0x0BCC98                           # global PlayerFollowerCount
DIALOGUE_FOLLOWER = 0x0750BA
SANDBOX_TEMPLATE = 0x01C254

A_PLAYER, A_EISA, A_SALMA = 0, 1, 2                 # alias ids
A_PERSON = 1                                        # alias id in the quests of RESIDENTS
ALIAS_FLAGS = 0x2 | 0x200 | 0x400                   # optional, allow reserved, protected

# People the game keeps in the save (disabled or left in their dungeon). Each gets an own quest and package,
# so adding a line here is safe for saves that already use the mod. Never reorder: form ids follow the position.
# name, message, source quest, stage that ends their part, placed actor, home marker, faction owning a spare bed
RESIDENTS = [
    ("Selveni", "Selveni Nethri is now staying at the Bee and Barb.",
     0x03A74A, 100, 0x06F120, 0x046762, 0),         # dunSouthfringeQST; RiftenBeeandBarb has no spare bed
    ("Anska", "Anska has taken a room at the Windpeak Inn.",
     0x0443F4, 100, 0x0443F2, 0x020070, 0x09DA2C),  # dunHighGateRuinsQST; DawnstarWindpeakInnFaction
]
RESIDENT_IDS = [(OWN | 0x810 + 2 * i, OWN | 0x811 + 2 * i) for i in range(len(RESIDENTS))]   # quest, package

U32 = lambda v: struct.pack("<I", v)
Z = lambda s: s.encode("cp1252") + b"\0"


def wstr(s): b = s.encode(); return struct.pack("<H", len(b)) + b
def p_obj(n, fid, alias=-1): return wstr(n) + bytes([1, 1]) + struct.pack("<HhI", 0, alias, fid)


def p_int(n, v): return wstr(n) + bytes([3, 1]) + struct.pack("<i", v)
def p_str(n, v): return wstr(n) + bytes([2, 1]) + wstr(v)


def script(name, props): return wstr(name) + b"\0" + struct.pack("<H", len(props)) + b"".join(props)


def ctda(op, val, func, p1=0, or_next=False):
    ops = {"==": 0, "<": 4}
    return ("CTDA", struct.pack("<B3sfH2sIIIIi", ops[op] << 5 | or_next, b"\0\0\0", val, func, b"\0\0", p1, 0, 0, 0, -1))


def sub(s, d): return s.encode() + struct.pack("<H", len(d)) + d


def rec(t, fid, fl, subs):
    b = b"".join(sub(s, d) for s, d in subs)
    return t.encode() + struct.pack("<IIIIHH", len(b), fl, fid, 0, 44, 0) + b


def grup(label, gtype, content):
    return b"GRUP" + struct.pack("<I", 24 + len(content)) + label + struct.pack("<iHHI", gtype, 0, 0, 0) + content


def package(fid, edid, marker):
    """Sandbox around an inn hall, day and night (same inputs as DefaultSandboxCurrentLocation1024)."""
    bools = [1, 1, 1, 1, 1, 1, 0, 0, 0]
    subs = [("EDID", Z(edid)), ("PKDT", bytes.fromhex("0000000012000200fffe0000")),
            ("PSDT", bytes.fromhex("ffff00ffff00000000000000")), ("PKCU", struct.pack("<III", 12, SANDBOX_TEMPLATE, 10)),
            ("ANAM", Z("Location")), ("PLDT", struct.pack("<III", 0, marker, 1024))]     # 0 = near reference
    for b in bools: subs += [("ANAM", Z("Bool")), ("CNAM", bytes([b]))]
    subs += [("ANAM", Z("Float")), ("CNAM", struct.pack("<f", 50.0)), ("ANAM", Z("Bool")), ("CNAM", b"\1")]
    subs += [("UNAM", bytes([i])) for i in (0, 1, 3, 4, 5, 6, 7, 14, 25, 27, 29, 31)] + [("XNAM", b"\x0a")]
    for m in ("POBA", "POEA", "POCA"): subs += [(m, b""), ("INAM", U32(0)), ("PDTO", bytes(8))]
    return rec("PACK", fid, 0, subs)


def quest_record(fid, edid, full, script_name, props, people):
    """Start-game-enabled quest: the script sits on the Player alias, every other alias carries a package."""
    vmad = (struct.pack("<hhH", 5, 2, 0) + b"\x02" + struct.pack("<H", 0) + wstr("")      # no quest script, no fragments
            + struct.pack("<H", 1) + struct.pack("<HhI", 0, A_PLAYER, fid)
            + struct.pack("<hhH", 5, 2, 1) + script(script_name, props))
    subs = [("EDID", Z(edid)), ("VMAD", vmad), ("FULL", Z(full)),
            ("DNAM", struct.pack("<HBBiI", 0x0011, 10, 0, 0, 0)), ("NEXT", b""), ("ANAM", U32(len(people) + 1)),
            ("ALST", U32(A_PLAYER)), ("ALID", Z("Player")), ("FNAM", U32(0)), ("ALFR", U32(PLAYER)),
            ("VTCK", U32(0)), ("ALED", b"")]
    # Priority 10 is below DialogueFollower (50), so follower packages win while they travel with the player.
    for aid, name, pack in people:
        subs += [("ALST", U32(aid)), ("ALID", Z(name)), ("FNAM", U32(ALIAS_FLAGS)), ("ALPC", U32(pack)),
                 ("VTCK", U32(0)), ("ALED", b"")]
    return rec("QUST", fid, 0, subs)


def quest():
    props = [p_obj("FrostmereQuest", FROSTMERE_QST), p_obj("EisaBase", EISA), p_obj("EisaAlias", QUEST, A_EISA),
             p_obj("IronbindQuest", IRONBIND_QST), p_obj("SalmaBase", SALMA), p_obj("SalmaAlias", QUEST, A_SALMA),
             p_obj("InnMarker", INN_MARKER), p_obj("InnCell", INN_CELL),
             p_obj("PotentialFollowerFaction", POTENTIAL_FOLLOWER), p_obj("InnBedFaction", INN_BED_FACTION)]
    return quest_record(QUEST, "LAQ", "Lives After Quests", "LAQ_PlayerAlias", props,
                        [(A_EISA, "Eisa", PACKAGE), (A_SALMA, "Salma", PACKAGE)])


def residents():
    quests = packs = b""
    for (name, msg, src, stage, ref, marker, bed), (qid, pid) in zip(RESIDENTS, RESIDENT_IDS):
        props = [p_obj("SourceQuest", src), p_int("DoneStage", stage), p_obj("Person", ref),
                 p_obj("PersonAlias", qid, A_PERSON), p_obj("HomeMarker", marker),
                 p_obj("PotentialFollowerFaction", POTENTIAL_FOLLOWER), p_str("SettledMessage", msg)]
        if bed: props.append(p_obj("BedFaction", bed))
        quests += quest_record(qid, "LAQ_" + name, "Lives After Quests: " + name, "LAQ_Resident", props,
                               [(A_PERSON, name, pid)])
        packs += package(pid, "LAQ_%sSandbox" % name, marker)
    return quests, packs


def dialogue():
    """Recruit line, shown only if the game refuses to store a relationship for them (none is a unique NPC);
    otherwise RDO's own line for the voice is used. Runs the vanilla recruit fragment."""
    frag = "TIF__000FE6F6"
    vmad = (struct.pack("<hhH", 5, 2, 1) + script(frag, [p_obj("pDialogueFollower", DIALOGUE_FOLLOWER)])
            + b"\x02\x02" + wstr(frag) + b"\x01" + wstr(frag) + wstr("Fragment_0"))
    info = rec("INFO", INFO, 0, [
        ("VMAD", vmad), ("ENAM", struct.pack("<HH", 1, 0)), ("CNAM", b"\0"),
        ("TRDT", struct.pack("<IIIB3sIB3s", 0, 50, 0, 1, b"\0\0\0", 0, 1, b"\0\0\0")),
        ("NAM1", Z("Lead the way.")), ("NAM2", b"\0"), ("NAM3", b"\0"),
        ctda("==", 1.0, 566, A_EISA, True),                # GetIsAliasRef, or
        *[ctda("==", 1.0, 136, r[4], i < len(RESIDENTS) - 1) for i, r in enumerate(RESIDENTS)],   # GetIsReference
        ctda("==", 1.0, 71, POTENTIAL_FOLLOWER),           # GetInFaction: already settled
        ctda("==", 0.0, 74, FOLLOWER_COUNT),               # GetGlobalValue
        ctda("==", 0.0, 71, CURRENT_FOLLOWER),             # GetInFaction
        ctda("<", 1.0, 403, PLAYER)])                      # GetRelationshipRank
    dial = rec("DIAL", TOPIC, 0, [
        ("EDID", Z("LAQ_EisaRecruit")), ("FULL", Z("Follow me. I need your help.")), ("PNAM", struct.pack("<f", 50.0)),
        ("BNAM", U32(BRANCH)), ("QNAM", U32(QUEST)), ("DATA", bytes(4)), ("SNAM", b"CUST"), ("TIFC", U32(1))])
    branch = rec("DLBR", BRANCH, 0, [("EDID", Z("LAQ_EisaRecruitBranch")), ("QNAM", U32(QUEST)), ("TNAM", U32(0)),
                                     ("DNAM", U32(1)), ("SNAM", U32(TOPIC))])
    return dial + grup(U32(TOPIC), 7, info), branch


def main():
    dial, branch = dialogue()
    rq, rp = residents()
    body = (grup(b"DIAL", 0, dial) + grup(b"QUST", 0, quest() + rq)
            + grup(b"PACK", 0, package(PACKAGE, "LAQ_NightgateSandbox", INN_MARKER) + rp)
            + grup(b"DLBR", 0, branch))
    count = 5 + 2 * len(RESIDENTS) + 5                                          # records + groups
    hdr = [("HEDR", struct.pack("<fiI", 1.71, count, 0x810 + 2 * len(RESIDENTS))), ("CNAM", Z("Corpse.K")),
           ("SNAM", Z("People who vanish after their quest live on at an inn and can be recruited."))]
    for m in MASTERS: hdr += [("MAST", Z(m)), ("DATA", bytes(8))]
    os.makedirs(os.path.join(OUT, "Seq"), exist_ok=True)
    with open(os.path.join(OUT, PLUGIN), "wb") as f: f.write(rec("TES4", 0, 0x200, hdr) + body)
    with open(os.path.join(OUT, "Seq", PLUGIN[:-4] + ".seq"), "wb") as f: f.write(b"".join(U32(q) for q in [QUEST] + [r[0] for r in RESIDENT_IDS]))
    print("wrote", os.path.join(OUT, PLUGIN))


if __name__ == "__main__":
    main()
