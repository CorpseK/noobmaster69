"""Home step for cloud-made voices: cloudwav/<voicetype>/<line id>.wav -> .fuz with lip, named for the current build.

usage: py -3 wav2fuz.py <cloudwav dir> <build dir with fuz_names.csv> <stage dir>
Writes <stage>/sound/voice/genericfollowerdialogueexpansion.esp/<voicetype>/<fuz>. Skips fuz files that exist."""
import csv, os, shutil, subprocess, sys
WAV, BUILD, ST = sys.argv[1:4]
T = r"E:\SteamLibrary\steamapps\common\Skyrim Special Edition\Tools\LipGen"
FF = T + r"\LipGenerator\ffmpeg.exe"; LG = T + r"\LipGenerator\LipGenerator.exe"
XW = T + r"\LipGenerator\xWMAEncode.exe"; LF = T + r"\LipFuzer\LIPFuzer.exe"
PL = "genericfollowerdialogueexpansion.esp"
W = os.path.join(ST, "_wav2fuz"); os.makedirs(W, exist_ok=True)
done = missing = 0
for r in csv.DictReader(open(os.path.join(BUILD, "fuz_names.csv"), encoding="utf-8")):
    vt = r["voice"].lower(); src = os.path.join(WAV, vt, r["id"] + ".wav")
    out = os.path.join(ST, "sound", "voice", PL, vt, r["fuz"])
    if os.path.exists(out): continue
    if not os.path.exists(src): missing += 1; continue
    d = os.path.join(W, vt); os.makedirs(d, exist_ok=True); b = os.path.join(d, r["fuz"][:-4])
    subprocess.run([FF, "-y", "-loglevel", "error", "-i", src, "-ar", "44100", "-ac", "1", "-sample_fmt", "s16", b + ".wav"], check=True)
    text = r["line"]
    for lt in (text, text, text.replace("Dwemer", "Dwemmer")):
        if subprocess.run([LG, os.path.basename(b) + ".wav", lt], cwd=d, capture_output=True).returncode == 0 and os.path.exists(b + ".lip"): break
    if not os.path.exists(b + ".lip"): print("no lip", r["id"]); continue
    subprocess.run([XW, b + ".wav", b + ".xwm"], check=True, capture_output=True)
    fz = os.path.join(W, "fz"); shutil.rmtree(fz, ignore_errors=True); os.makedirs(fz)
    shutil.copy2(b + ".lip", fz); shutil.copy2(b + ".xwm", fz)
    subprocess.run([LF, "-s", fz, "-d", fz, "-v", "0"], check=True, capture_output=True)
    os.makedirs(os.path.dirname(out), exist_ok=True); shutil.move(os.path.join(fz, r["fuz"]), out)
    done += 1; print(done, r["id"], flush=True)
print(f"made {done}, no wav yet for {missing}")
