"""Skin tone fix for My Female Replacer (run on the home PC, Python 3 + Pillow + numpy).

Game blends skin tone as soft light: 0.5 = unchanged, near 1.0 = skin pushed to white.
Many MFR NPCs were made with near-white tones (looked fine under ENB, glow without it).
This pulls every channel above 0.5 toward 0.5:  t' = 0.5 + (t - 0.5) * K.

  py -I skin_tone_fix.py [K]          (default K = 0.3)

Reads : MO2/mods/My Female Replacer/textures/actors/character/FaceGenData/FaceTint/**.dds
Writes: MO2/mods/MFR Skin Tone Fix/textures/actors/character/FaceGenData/FaceTint/**.dds
        (uncompressed 32-bit RGBA, same size; original files untouched)
        MO2/mods/MFR Skin Tone Fix/SKSE/Plugins/SkinToneFix_NPCs.txt  (plugin|formid list for the
        SkinToneFix SKSE plugin, which applies the same K to these NPCs' body tint in memory)
"""
import os, struct, sys
import numpy as np
from PIL import Image

K = float(sys.argv[1]) if len(sys.argv) > 1 else 0.3
MODS = r"E:\Skyrim Modding\MO2\mods"
SRC = os.path.join(MODS, "My Female Replacer", r"textures\actors\character\FaceGenData\FaceTint")
OUT_MOD = os.path.join(MODS, "MFR Skin Tone Fix")
DST = os.path.join(OUT_MOD, r"textures\actors\character\FaceGenData\FaceTint")


def dds_header(w, h):
    hdr = bytearray(128)
    hdr[0:4] = b"DDS "
    struct.pack_into("<7I", hdr, 4, 124, 0x100F, h, w, w * 4, 0, 1)  # caps|height|width|pitch|pixelformat
    struct.pack_into("<2I", hdr, 76, 32, 0x41)  # pixel format size, RGB|ALPHAPIXELS
    struct.pack_into("<5I", hdr, 88, 32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000)
    struct.pack_into("<I", hdr, 108, 0x1000)  # DDSCAPS_TEXTURE
    return bytes(hdr)


def process(src, dst):
    img = np.asarray(Image.open(src).convert("RGBA")).astype(np.float32) / 255.0
    rgb = img[..., :3]
    img[..., :3] = np.where(rgb > 0.5, 0.5 + (rgb - 0.5) * K, rgb)
    h, w = img.shape[:2]
    data = np.clip(img * 255.0 + 0.5, 0, 255).astype(np.uint8).tobytes()
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "wb") as f:
        f.write(dds_header(w, h) + data)


npcs, failed = [], []
for root, _, files in os.walk(SRC):
    plugin = os.path.basename(root)
    for name in files:
        if not name.lower().endswith(".dds"):
            continue
        src = os.path.join(root, name)
        dst = os.path.join(DST, os.path.relpath(src, SRC))
        try:
            process(src, dst)
            npcs.append(f"{plugin}|{os.path.splitext(name)[0]}")
        except Exception as e:  # noqa: BLE001
            failed.append(f"{src}: {e}")

os.makedirs(os.path.join(OUT_MOD, r"SKSE\Plugins"), exist_ok=True)
with open(os.path.join(OUT_MOD, r"SKSE\Plugins\SkinToneFix_NPCs.txt"), "w", encoding="utf-8") as f:
    f.write(f"# K={K}\n" + "\n".join(npcs) + "\n")
print(f"K={K}: {len(npcs)} facetints written, {len(failed)} failed")
for line in failed:
    print("  FAILED", line)
