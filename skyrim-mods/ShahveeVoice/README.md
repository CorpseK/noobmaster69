# ShahveeVoice

Voice expansion cho **Shahvee** (Argonian Assemblage, Windhelm): thoại mới có giọng (xVASynth v3, model FemaleArgonian).
Một plugin `ShahveeVoice.esp` gắn cờ ESL, chỉ chứa quest + dialogue mới, không sửa record vanilla nào.

- `SCRIPT.md`: kịch bản để duyệt. `PLAN.md`: lộ trình 7 giai đoạn.
- `dialogue.json`: nguồn thoại + điều kiện cho script build.
- Script build: `../tools/build_shahvee_voice.py`.

## Build plugin + danh sách giọng (máy nhà)

```bash
cd skyrim-mods/tools
```

```bash
py -I build_shahvee_voice.py ..\ShahveeVoice\dialogue.json --out "E:\Skyrim Modding\MO2\mods\ShahveeVoice" --voice-root "E:\Skyrim Modding\MO2\mods\ShahveeVoice"
```

Ra: `ShahveeVoice.esp`, `xvasynth_batch.csv` (mỗi dòng một câu, cột `out_path` là file .wav game cần),
`lines.tsv` (FormID, tên file, câu thoại).

Sau đó mở `ShahveeVoice.esp` trong SSEEdit → chuột phải → **Other → Create SEQ File** (quest Start Game Enabled có
dialogue cần file SEQ, thiếu thì thoại có thể không hiện).

## Giọng
1. xVASynth v3 (`Tools\xVASynth v3.0.0 ...\v3.0.0\xVASynth.exe`): chọn game Skyrim, model **FemaleArgonian**
   (`sk_femaleargonian`, đã kiểm trên máy). Settings → Audio: định dạng **wav**, **44100 Hz**, mono (thoại vanilla).
   Batch synthesis → kéo `xvasynth_batch.csv` vào. Cột `out_path` là đường dẫn tuyệt đối (do `--voice-root`), file .wav
   ra thẳng `Sound\Voice\ShahveeVoice.esp\FemaleArgonian\` trong mod MO2. Bỏ `--voice-root` thì đường dẫn bắt đầu bằng
   `./` = thư mục batch output trong Settings của xVASynth.
   Tốc độ: cột `pacing` (mặc định 1.15, lớn hơn = chậm hơn). Đổi chung bằng `--pacing 1.25`, hoặc từng câu bằng
   `"pacing": 1.3` trong `dialogue.json`. Bật **Skip existing** trong Settings thì phải xoá .wav cũ trước khi gen lại.
2. LIP: `Tools\LipGen\LipGenerator\LipGenerator.exe` (hoặc Creation Kit) cho từng .wav.
3. FUZ: `Tools\LipGen\LipFuzer\LIPFuzer.exe` gộp .wav (xWMA) + .lip thành .fuz.

Chưa có giọng vẫn test được thoại nhờ Fuz Ro D'oh.

## Cần test in-game (giai đoạn 0)
- [ ] Plugin load được, không crash. ESL không chiếm slot.
- [ ] Ở Windhelm, chưa cưới: Shahvee chào bằng 1 trong các câu mới (H1–H3), H3 chỉ sau khi trả bùa (Favor204 stage 20).
- [ ] Topic "How do you stay so cheerful in Windhelm?" hiện khi ở Windhelm.
- [ ] Sau khi trả bùa: "Tell me about Black Marsh." và "You mentioned you used to be a thief." hiện.
- [ ] Sau khi cưới: lời chào H4–H6, H7 khi trời mưa; topic "How is life with me?"; thoại idle "This house needs more plants".
- [ ] Không mất topic vanilla của Shahvee ("Are you always this happy?"), RDO vẫn chạy.
- [ ] Có giọng: nhép miệng khớp (LIP), âm lượng ngang thoại vanilla.
