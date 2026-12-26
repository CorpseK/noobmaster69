"""Build LivesAfterQuests.esp (ESL flag, only master Skyrim.esm) and its .seq file.

usage: python build_esl.py [outdir]      (default: out/)
The SKSE plugin (levels) and the Papyrus scripts are built separately, see README.md.
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out")
PLUGIN = "LivesAfterQuests.esp"
MASTERS = ["Skyrim.esm"]
OWN = len(MASTERS) << 24
QUEST, PACKAGE = OWN | 0x800, OWN | 0x801          # 0x802 to 0x804 were used by 0.1.0 and 0.2.0, keep them free
FACTION = OWN | 0x805                               # people recruited through this mod

# Skyrim.esm
PLAYER = 0x14
FROSTMERE_QST, EISA = 0x0CF915, 0x0D001A
IRONBIND_QST, SALMA = 0x06CD54, 0x06CD5A
INN_CELL, INN_MARKER = 0x013A5D, 0x020059           # NightgateInn, XMarker in the middle of the hall
INN_BED_FACTION = 0x0D2995                          # owns the guest bed 027E57
POTENTIAL_FOLLOWER, CURRENT_FOLLOWER = 0x05C84D, 0x05C84E
FOLLOWER_COUNT = 0x0BCC98                           # global PlayerFollowerCount
DIALOGUE_FOLLOWER, DIALOGUE_FAVOR_GENERIC = 0x0750BA, 0x05A6DC
DISMISSED_FOLLOWER = 0x05C84C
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


def ctda(op, val, func, p1=0, p2=0, alias=-1):
    """Runs on the speaker, or on a quest alias of the topic's own quest if `alias` is given."""
    ops = {"==": 0, ">=": 3}
    return ("CTDA", struct.pack("<B3sfH2sIIIIi", ops[op] << 5, b"\0\0\0", val, func, b"\0\0", p1, p2, 0 if alias < 0 else 5, 0, alias))


def stage_done(quest_id, stage): return ctda("==", 1.0, 59, quest_id, stage)


# Vanilla shared lines, recorded for every voice below, so no voice file is shipped and RDO is not needed.
UNDERSTAND, OF_COURSE = 0x0DBA21, 0x0DBA22          # "I understand." / "Of course."
JUST_ONCE = 0x0E0CBA                                # "Okay. Just this once."
HOW_ARGUE = 0x0E0CBB                                # "How can I argue with that?"
TALKED_INTO = 0x0E0CBC                              # "Okay, okay. You've talked me into it."
DONT_THINK_SO = 0x0E0CC4                            # "Nah. I don't think so."
GLAD_DECISION = 0x0ABD8A                            # "Excellent. I think you'll be glad that you made this decision."
KNOW_WHERE = 0x0ABD8B                               # "If you change your mind, you know where to find me."
MANY_THANKS = 0x0B80A3                              # "Many thanks!" (FemaleArgonian)
SURE = 0x0D8DAD                                     # "Sure." (FemaleNord)

# Vanilla topics that get extra answers. Their own fields are repeated as they are in Skyrim.esm.
# form id, editor id, text, priority, branch, quest, DATA, subtype, last vanilla INFO
RECRUIT_TOPIC = (0x0B0EE6, "DialogueFavorGenericFollowBranchTopic", "Follow me. I need your help.", 18.0, 0x0B0EF8,
                 DIALOGUE_FAVOR_GENERIC, 0, b"CUST", 0x0FE6F7)
TRADE = (0x060020, "DialogueFollowerTradeTopic", "I need to trade some things with you.", 25.0, 0x060024,
         DIALOGUE_FOLLOWER, 0, b"CUST", 0x0D8DC1)
FOLLOW = (0x075083, "DialogueFollowerFollowTopic", "Follow me.", 95.0, 0x0750BD, DIALOGUE_FOLLOWER, 0, b"CUST", 0x0D8DB3)
WAIT = (0x075084, "DialogueFollowerWaitTopic", "Wait here.", 95.0, 0x0750BC, DIALOGUE_FOLLOWER, 0, b"CUST", 0x0D8E1C)
DISMISS = (0x05C80C, "DialogueFollowerDismissTopic", "It's time for us to part ways.", 10.0, 0x05C84F,
           DIALOGUE_FOLLOWER, 0, b"CUST", 0x0D8DD4)
FAVOR = (0x026E0E, "DialogueFollowerFavorStateTopic", "I need you to do something.", 75.0, 0x027095,
         DIALOGUE_FOLLOWER, 0, b"CUST", 0x0DE50E)
AGREE = (0x026EC9, None, None, 50.0, 0, DIALOGUE_FOLLOWER, 0x00100400, b"AGRE", 0x0FE6F3)
REFUSE = (0x026EC3, None, None, 50.0, 0, DIALOGUE_FOLLOWER, 0x00110400, b"REFU", 0x0FE6F8)

# Gemma's condition reads her sister. Ganna is not a persistent reference, so a quest alias has to find her,
# and conditions can only use aliases of the quest that owns the topic: Gemma gets her own quest and topic.
GEMMA_QUEST, GEMMA_BRANCH, GEMMA_TOPIC = (OWN | i for i in (0x820, 0x821, 0x822))
GANNA = 0x01365D

SETTLED = [ctda("==", 1.0, 71, POTENTIAL_FOLLOWER)]
# Name, base NPC, answer, player line (None = vanilla text), conditions. Only add at the end: form ids follow the position.
RECRUITS = [
    ("Eisa", EISA, SURE, None, SETTLED),
    ("Salma", SALMA, GLAD_DECISION, None, SETTLED),
    ("Selveni", 0x03A745, TALKED_INTO, None, SETTLED),
    ("Anska", 0x0443F3, SURE, None, SETTLED),
    ("Erdi", 0x013271, GLAD_DECISION, "You wanted a life of adventure. Come with me.",
     [stage_done(0x0A2C9B, 25)]),                                       # Favor252: Thane of Haafingar
    ("Aduri", 0x019BFF, HOW_ARGUE, "There's more to see than this farm. Travel with me.",
     [stage_done(0x0C9BA0, 200)]),                                      # NN01: A Return To Your Roots
    ("Gemma", 0x014040, HOW_ARGUE, "You've had enough of this mine. Come with me.",
     [ctda(">=", 1.0, 403, PLAYER, alias=A_PERSON)]),                   # her sister likes the player: sold her firewood
    ("Endarie", 0x01326F, JUST_ONCE, "The shop can spare you for a while. Come with me.",
     [ctda("==", 0.0, 74, 0x0AC96B), stage_done(0x0C7D1C, 200)]),       # invested; wore Taarie's outfit to the palace
    ("Angi", 0x0CAB2F, SURE, "You've been alone up here long enough. Come with me.",
     [stage_done(0x0CAB3C, 12), stage_done(0x0CAB3C, 100)]),            # told about her family; finished the training
    ("Lynly", 0x0136BC, TALKED_INTO, "You said this town bores you. Come see Skyrim with me.",
     [stage_done(0x053306, 200), ctda("==", 1.0, 74, 0x10FE9C)]),       # kept her secret from Sibbi
    ("Wujeeta", 0x013382, MANY_THANKS, "You're free of skooma now. Let's get out of this city.",
     [stage_done(0x041FD2, 200)]),
    ("Narri", 0x013654, GLAD_DECISION, "Still want to come along on one of my adventures?",
     [stage_done(0x0A34DE, 25)]),                                       # Favor258: Thane of Falkreath
]
# Topic, answer, vanilla INFO whose script fragment does the work, ends the conversation, extra conditions.
# Voices with vanilla follower lines keep those, because ours come last in each topic.
COMMANDS = [
    (TRADE, OF_COURSE, 0x07A1E8, False, []),
    (FOLLOW, OF_COURSE, 0x07A1EB, True, [ctda("==", 1.0, 14, 95)]),     # actor value WaitingForPlayer
    (WAIT, UNDERSTAND, 0x07A1E9, True, [ctda("==", 0.0, 14, 95)]),
    (DISMISS, KNOW_WHERE, 0x07A1EA, True, []),
    (FAVOR, OF_COURSE, 0x0E1567, True, []),
    (AGREE, OF_COURSE, 0, False, []),
    (REFUSE, DONT_THINK_SO, 0, False, []),
]

# Greetings while they travel with the player. Vanilla has none for these voices (Mjoll's are tied to her), so they
# would fall back to their town lines. The other voices keep the vanilla follower greetings.
HELLO_TOPIC = (0x0284F6, "DialogueFollowerHellos", None, 50.0, 0, DIALOGUE_FOLLOWER, 0x00490700, b"HELO", 0x0D8DF4)
CURRENT_HIRELING = 0x0BD738                         # hirelings have their own greetings
NORD, COWARD, SHRILL, ELF_HAUGHTY, ARGONIAN = 0x013AE7, 0x013AE5, 0x013BC3, 0x013AF1, 0x013AEF
# Voice, waiting (None = both), line. Only add at the end: form ids follow the position.
# FemaleNord uses shared lines. The others point to the voice's own greeting in DialogueGeneric, because no shared line
# fits: vanilla only shares lines from shared topics, so whether these are heard has to be tested in game.
HELLOS = [
    (NORD, False, 0x0C1390),                        # "Good job out there. Glad you were with us."
    (NORD, False, 0x0E7203),                        # "What are your thoughts on all this?"
    (NORD, False, 0x06B151),                        # "Keep your eyes open."
    (NORD, None, 0x0D74E6),                         # "How are you feeling?"
    (NORD, True, 0x06B154),                         # "The waiting... the insufferable waiting."
    (COWARD, None, 0x0A9577),                       # "Y...Yes?"
    (COWARD, None, 0x0A9B40),                       # "You want something from me?"
    (SHRILL, None, 0x02846D),                       # "Yeah? What?"
    (SHRILL, None, 0x021D12),                       # "Good to see you. At least you know how to treat someone properly."
    (ELF_HAUGHTY, None, 0x0A9B3B),                  # "You want something from me?"
    (ELF_HAUGHTY, None, 0x0A9B3C),                  # "Speak quickly."
    (ELF_HAUGHTY, None, 0x022540),                  # "So nice to have pleasant company for a change."
    (ARGONIAN, None, 0x0A9B3E),                     # "Tidings."
    (ARGONIAN, None, 0x0A9B3F),                     # "You have questions?"
    (ARGONIAN, None, 0x0225F0),                     # "It is our most favored company."
]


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


def vanilla_fragment(info):
    """Reuse the script fragment of a vanilla follower INFO, so mods that replace those scripts still apply."""
    name = "TIF__%08X" % info
    props = [p_obj("pDialogueFollower", DIALOGUE_FOLLOWER)] if info == 0x07A1EA else []
    if info == 0x07A1EA: props.insert(0, p_obj("DismissedFollowerFaction", DISMISSED_FOLLOWER))
    return fragment(name, props)


def fragment(name, props):
    return (struct.pack("<hhH", 5, 2, 1) + script(name, props)
            + b"\x02\x02" + wstr(name) + b"\x01" + wstr(name) + wstr("Fragment_0"))


def info(fid, after, line, conditions, vmad=None, goodbye=True, prompt=None, random=0):
    """An answer that shares the response (text and voice file) of a vanilla shared line."""
    subs = [("VMAD", vmad)] if vmad else []
    subs += [("ENAM", struct.pack("<HH", goodbye | random, 0)), ("PNAM", U32(after)), ("CNAM", b"\0"),
             ("DNAM", U32(line))] + conditions
    if prompt: subs.append(("RNAM", Z(prompt)))
    return rec("INFO", fid, 0, subs)


def vanilla_topic(t, infos):
    """Vanilla DIAL record, unchanged, with our INFOs added under it."""
    fid, edid, text, prio, branch, quest_id, data, kind, _ = t
    subs = [("EDID", Z(edid))] if edid else []
    if text: subs.append(("FULL", Z(text)))
    subs.append(("PNAM", struct.pack("<f", prio)))
    if branch: subs.append(("BNAM", U32(branch)))
    subs += [("QNAM", U32(quest_id)), ("DATA", U32(data)), ("SNAM", kind), ("TIFC", U32(len(infos)))]
    return rec("DIAL", fid, 0, subs) + grup(U32(fid), 7, b"".join(infos))


def dialogue():
    is_id = lambda base: ctda("==", 1.0, 72, base)
    free = [ctda("==", 0.0, 74, FOLLOWER_COUNT), ctda("==", 0.0, 71, CURRENT_FOLLOWER),
            ctda(">=", 0.0, 403, PLAYER)]               # GetRelationshipRank: not an enemy
    recruit = fragment("LAQ_Recruit", [p_obj("pDialogueFollower", DIALOGUE_FOLLOWER), p_obj("CompanionFaction", FACTION)])
    after, infos, gemma = RECRUIT_TOPIC[-1], [], b""
    for i, (name, base, line, prompt, conditions) in enumerate(RECRUITS):
        fid = OWN | 0x840 + i
        if name == "Gemma":
            gemma = info(fid, 0, line, [is_id(base)] + conditions + free, recruit)
            gemma = rec("DIAL", GEMMA_TOPIC, 0, [
                ("EDID", Z("LAQ_GemmaRecruit")), ("FULL", Z(prompt)), ("PNAM", struct.pack("<f", 50.0)),
                ("BNAM", U32(GEMMA_BRANCH)), ("QNAM", U32(GEMMA_QUEST)), ("DATA", bytes(4)), ("SNAM", b"CUST"),
                ("TIFC", U32(1))]) + grup(U32(GEMMA_TOPIC), 7, gemma)
            continue
        infos.append(info(fid, after, line, [is_id(base)] + conditions + free, recruit, prompt=prompt))
        after = fid
    out = gemma + vanilla_topic(RECRUIT_TOPIC, infos)
    for i, (topic, line, frag, goodbye, conditions) in enumerate(COMMANDS):
        conds = [ctda("==", 1.0, 71, FACTION), ctda("==", 1.0, 71, CURRENT_FOLLOWER)] + conditions
        out += vanilla_topic(topic, [info(OWN | 0x830 + i, topic[-1], line, conds,
                                          vanilla_fragment(frag) if frag else None, goodbye)])
    after, infos = HELLO_TOPIC[-1], []
    for i, (voice, waiting, line) in enumerate(HELLOS):
        conds = [ctda("==", 1.0, 71, FACTION), ctda("==", 1.0, 71, CURRENT_FOLLOWER), ctda("==", 1.0, 426, voice),
                 ctda("==", 0.0, 71, CURRENT_HIRELING)]
        if waiting is not None: conds.append(ctda("==", float(waiting), 14, 95))
        infos.append(info(OWN | 0x850 + i, after, line, conds, goodbye=False,
                          random=0x02 if voice in [h[0] for h in HELLOS[i + 1:]] else 0x22))       # random, random end
        after = OWN | 0x850 + i
    out += vanilla_topic(HELLO_TOPIC, infos)
    return out


def gemma_quest():
    """Start-game-enabled quest without scripts: only finds Ganna for the dialogue condition."""
    quest = rec("QUST", GEMMA_QUEST, 0, [
        ("EDID", Z("LAQ_Gemma")), ("FULL", Z("Lives After Quests: Gemma")),
        ("DNAM", struct.pack("<HBBiI", 0x0011, 10, 0, 0, 0)), ("NEXT", b""), ("ANAM", U32(A_PERSON + 1)),
        ("ALST", U32(A_PERSON)), ("ALID", Z("Ganna")), ("FNAM", U32(0x2 | 0x200)), ("ALUA", U32(GANNA)),   # optional, allow reserved
        ("VTCK", U32(0)), ("ALED", b"")])
    branch = rec("DLBR", GEMMA_BRANCH, 0, [("EDID", Z("LAQ_GemmaRecruitBranch")), ("QNAM", U32(GEMMA_QUEST)),
                                           ("TNAM", U32(0)), ("DNAM", U32(1)), ("SNAM", U32(GEMMA_TOPIC))])
    return quest, branch


def faction():
    return rec("FACT", FACTION, 0, [("EDID", Z("LAQ_CompanionFaction")), ("DATA", U32(1))])     # hidden from the player


def main():
    rq, rp = residents()
    dial = dialogue()
    gq, branch = gemma_quest()
    body = (grup(b"FACT", 0, faction()) + grup(b"DIAL", 0, dial) + grup(b"QUST", 0, quest() + rq + gq)
            + grup(b"PACK", 0, package(PACKAGE, "LAQ_NightgateSandbox", INN_MARKER) + rp)
            + grup(b"DLBR", 0, branch))
    topics = 3 + len(COMMANDS)
    records = 1 + topics + len(RECRUITS) + len(COMMANDS) + len(HELLOS) + 2 + 2 * len(RESIDENTS) + 2
    hdr = [("HEDR", struct.pack("<fiI", 1.71, records + 5 + topics, 0x880)), ("CNAM", Z("Corpse.K")),
           ("SNAM", Z("Side characters live on after their quests and can be recruited."))]
    for m in MASTERS: hdr += [("MAST", Z(m)), ("DATA", bytes(8))]
    os.makedirs(os.path.join(OUT, "Seq"), exist_ok=True)
    with open(os.path.join(OUT, PLUGIN), "wb") as f: f.write(rec("TES4", 0, 0x200, hdr) + body)
    with open(os.path.join(OUT, "Seq", PLUGIN[:-4] + ".seq"), "wb") as f: f.write(b"".join(U32(q) for q in [QUEST] + [r[0] for r in RESIDENT_IDS] + [GEMMA_QUEST]))
    print("wrote", os.path.join(OUT, PLUGIN))


if __name__ == "__main__":
    main()
