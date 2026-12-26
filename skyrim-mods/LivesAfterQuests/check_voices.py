"""Check that the game has a voice file for every vanilla line the mod uses.

usage: python check_voices.py "<Skyrim>/Data/Skyrim - Voices_en0.bsa"
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "tools")]
import build_esl as b
from bsa import read_bsa

VOICES = {"femalenord": ["Eisa", "Anska", "Angi", "Lynly", "Narri"], "femalecoward": ["Selveni"],
          "femaleshrill": ["Gemma"], "femaleelfhaughty": ["Endarie"], "femaleargonian": ["Wujeeta"],
          "femaleyoungeager": ["Salma", "Erdi", "Aduri"]}

have = {(folder.lower().split("\\")[-1], name.lower()[-14:-4]) for folder, name, _, _ in read_bsa(sys.argv[1])[3]
        if "skyrim.esm" in folder.lower()}
VOICE_IDS = {"femalenord": b.NORD, "femalecoward": b.COWARD, "femaleshrill": b.SHRILL,
             "femaleelfhaughty": b.ELF_HAUGHTY, "femaleargonian": b.ARGONIAN}
answers = {r[0]: r[2] for r in b.RECRUITS}
missing = 0
for voice, people in VOICES.items():
    for line in sorted({answers[p] for p in people} | {c[1] for c in b.COMMANDS}
                       | {h[2] for h in b.HELLOS if h[0] == VOICE_IDS.get(voice)}):
        ok = (voice, "%08x_1" % line) in have
        missing += not ok
        print("ok     " if ok else "MISSING", voice, "%08X" % line)
print("missing:", missing)
sys.exit(bool(missing))
