# Generic Follower Dialogue Expansion

Follower nữ dùng giọng vanilla bình luận khi đi qua hold, tàn tích Dwemer, đền thờ. Kiểu RDO/VFE nhưng theo voice type.
Thiết kế đầy đủ: Claude Doc "Thiết kế mod: Giọng nữ vanilla bình luận khu vực".

## Đã chốt (2026-12-21)
- Chỉ follower nói (IsPlayerTeammate, nữ, voice type có trong mod).
- Tần suất: sau khi một follower bình luận, bỏ qua 2 lần đổi location tiếp theo (tức tối đa 1 câu mỗi 3 lần đổi).
  Cùng một câu không lặp lại trong 3 ngày game (72 giờ).
- Chưa đăng Nexus.
- Bản thử dùng 3 giọng: Lydia = FemaleEvenToned, Ysolda = FemaleYoungEager, Saadia = FemaleSultry
  (theo bản vanilla; cần kiểm tra lại trong load order vì MFR có thể đổi voice type).

## Thoại
Bản 2 (2026-12-21) viết lại theo thống kê thoại vanilla của 3 giọng (đọc từ Skyrim.esm): khoảng 1/3 câu trung tính, cảm xúc đa dạng, gần một nửa câu nói về bản thân, có câu hỏi người chơi. Kho thoại vanilla trích ra không để trong repo (repo public).
`lines.csv`: id, tình huống, voice type, câu, cảm xúc (cho F5), ghi chú điều kiện.
Bản thử: 15 tình huống (9 hold, Dwemer ruin, 5 đền) + 11 loại dungeon + gặp/hạ boss = 28 tình huống × 3 giọng × 3 câu = 252 câu.

Thêm sau đó (tổng 678 câu):
- Thời tiết, giờ giấc, Survival Mode (lạnh, sưởi ấm, đói, mệt): 9 tình huống × 9 câu. Điều kiện Survival cần đọc từ ccqdrsse001-survivalmode.esl.
- 5 thành phố, 4 thị trấn, 8 địa điểm đặc biệt: 17 × 9 câu.
- Hoàn thành quest Daedric: 21 kết quả (tính cả từng lựa chọn) × 6 câu. Kết quả nhận qua stage đã xong (cột condition_note), Vaermina phân biệt bằng Erandur còn sống hay không.
- Hoàn thành questline lớn: 11 kết quả × 6 câu (Main, Companions, College, Thieves Guild, Dark Brotherhood / phá Dark Brotherhood, Civil War hai phe, Dawnguard hai phe, Dragonborn). ID quest DLC chưa kiểm tra.
- Câu quest chỉ nói một lần, không tính vào giới hạn 3 lần đổi location.

Quy tắc viết (sau góp ý 22/12): tránh lặp từ (so, look at, do you think, stay close), tránh câu thơ thẩn, câu hỏi tối đa khoảng 15% mỗi giọng. Không gọi người chơi là "my Thane" hay nói "I swore to serve" vì nhiều NPC không phải housecarl cũng dùng chung giọng.
Quy tắc viết bản 3 (chốt 23/12 sau khi nghe thử giọng, ưu tiên hơn các quy tắc trên):
- 5 đến 12 từ, mỗi câu một ý, giản dị như follower vanilla nhận xét về địa điểm.
- Tránh câu đùa, câu liệt kê cụt lủn, câu dài và câu cần diễn nhiều: F5 đọc các câu đó vừa nhanh vừa đều đều. Cảm xúc để Neutral.
- Câu mẫu đã ưng: "Riverwood. We could stop at the inn for a while." / "The College is near here. I've heard so many stories."
- Cả 678 câu đã theo bản 3: 48 câu trong `test50.txt` do bạn sửa, 630 câu còn lại viết lại 23/12 (5-12 từ, Neutral, không đùa, không "look at", "so", "stay close", "do you think").
- Tạo giọng bằng `voice/f5vanilla.py` (thay `f5gen.py`), xem mục "Tạo giọng trên cloud". Trên GPU máy nhà: cứ 10 câu nghỉ 5 phút.

Keyword vanilla đã kiểm tra trong Skyrim.esm: LocTypeDraugrCrypt 0x130E2, FalmerHive 0x130E4, VampireLair 0x130EB, ForswornCamp 0x130EE, HagravenNest 0x130E6, BanditCamp 0x130DF, WarlockLair 0x130EC, DragonLair 0x130E0, Mine 0x18EF1, MilitaryFort 0x130E7, AnimalDen 0x130DE, DwarvenAutomatons 0x130E3.
Boss = actor có LocRefType `Boss` (LCRT 0x130F7). Gặp boss: lúc vào combat với boss (câu ngắn). Hạ boss: khi boss chết. Không tính cooldown 3 lần đổi location.
Câu viết theo tính cách giọng, không dựa vào lý lịch riêng của Lydia/Ysolda/Saadia, vì mọi NPC cùng giọng đều dùng chung.
Câu có ghi chú `not Altmer` sẽ thêm điều kiện chủng tộc. `Ulfric alive`: chỉ nói khi Ulfric chưa chết. `before Heart of Dibella`: chỉ nói khi chưa xong quest đó.

## Việc tiếp theo
- Script Python: CSV → ESL (quest, topic, INFO + điều kiện), Papyrus player alias, file batch xVASynth, danh sách tên .fuz.
- Âm thanh làm ở máy nhà (xVASynth + F5), rồi tạo lip/fuz.

## Tạo giọng trên cloud
`voice_profile.zip` (3 giọng, mỗi giọng 2 câu mẫu + số đo vanilla) có audio gốc của game nên không để trong repo: người dùng tự gửi vào chat. Giải nén thành `voice_profile/<voicetype>/`.

```
pip install -r voice/requirements.txt        # thêm torch + torchaudio bản CPU, ffmpeg
python build_esl.py build
python voice/f5vanilla.py gen build/jobs.json voice_profile voice_work --overrides voice/overrides.json --limit 20
```

- Chạy lại lệnh thì làm tiếp phần còn thiếu, và làm lại câu nào đã đổi lời. Model F5-TTS, Vocos và Whisper-small tải từ HuggingFace.
- CPU: tối đa 2 take mỗi câu, nhận luôn take có độ lệch <= 1.5. Máy nhà chạy CPU 4 luồng mất khoảng 2 phút mỗi take.
- `voice/overrides.json`: theo id câu, `say` là cách viết lại để đọc đúng tên riêng, `slow` là hệ số kéo dài câu đọc quá nhanh. Đã kiểm tra với giọng vanilla: Hircine = Herseen, Sinding = Sinnding, Hjaalmarch = Yalmarch, Dunmer = Dun-mer, Eola = Ayola. Peryite = Perryite chưa chắc. Câu mới có các tên này thì thêm vào file.
- Xem câu đọc sai trong `voice_work/report.json` (wer > 0.1). Không commit wav; nén `voice_work/wav` gửi lại cho người dùng.
- Ở máy nhà (không cần GPU): `py -3 wav2fuz.py voice_work\wav build <stage>`, build từ cùng `lines.csv`.

## Làm lại giọng đợt 1 (26/12, việc cho cloud)
Người dùng đã nghe 271 câu (từ đầu tới trước phần Daedric), ghi chú từng câu ở `voice/feedback1.csv`. Trong game thoại đã phát ra tiếng.

Lỗi tìm được:
- EvenToned lệch giọng: mẫu cũ là một câu hỏi và một câu giảng giải, nên hay lên giọng cuối câu và đọc chậm (2,7 từ/giây, vanilla 3,2). Mẫu mới là thoại Lydia. Giọng này phải thẳng, hơi mỉa, khá nhanh, chốt câu bằng nốt ngang hoặc trầm. Câu chuẩn: `Loc_Mine_ET2` bản thử, `Temple_Talos_ET2`, `Loc_VampireLair_ET1`, `Boss_Start_ET1`.
- Rè: nghi do EQ tăng tiếng cao, giờ script chỉ giảm chứ không tăng trên 1,5 kHz. Chưa chắc hết hẳn: bản thử `Hold_Eastmarch_ET2` và `Hold_Haafingar_ET2` không tăng treble mà vẫn rè nhẹ (dùng mẫu khác, đã bỏ).
- Take có cuối câu cao hơn vanilla bị trừ điểm (`end` trong report, vanilla khoảng -3,5 nửa cung).
- `overrides.json` có thêm `ref`: mẫu theo cảm xúc (Fear, Happy, Annoyed, Weary) hoặc mẫu có diễn viên gốc đọc tên (Windhelm, Whiterun, Forsworn). Các mẫu này chưa được nghe thử.

Cách làm:
1. Dùng `voice_profile2.zip` người dùng gửi trong chat (thay hẳn bản cũ, giải nén ra `voice_profile/`). Làm trong thư mục mới `voice_redo1`, không dùng lại `voice_work`.
2. Chạy 8 câu đầu, gửi người dùng nghe, báo thời gian mỗi câu, rồi **chờ họ đồng ý**:

```
python build_esl.py build
python voice/f5vanilla.py gen build/jobs.json voice_profile voice_redo1 --overrides voice/overrides.json --only voice/redo1.txt --limit 8
```

3. Được đồng ý thì chạy lại lệnh trên, bỏ `--limit 8`. `redo1.txt` có 375 câu xếp theo thứ tự ưu tiên: 8 câu thử, EvenToned bị chê, Sultry/YoungEager bị chê, EvenToned còn lại. Dừng lúc nào cũng được, chạy lại là làm tiếp.
4. Xem `voice_redo1/report.json`: câu nào wer > 0.1, hoặc câu trần thuật có `end` > -1.5, thì chạy lại với `--takes 4` (xóa wav của câu đó trước). Có thể thử `--nfe 48` nếu còn rè.
5. Nén `voice_redo1/wav` và `report.json` thành `GFDE-redo1.zip`, gửi người dùng. Không commit wav hay voice_profile (audio gốc của game).

Chưa làm: tiếng thở dài ở `Loc_Mine_SU2` và `Weather_Rain_SU2` (F5 không tạo chắc được, sẽ thử ghép ở máy nhà).

## Cần test in-game
- [ ] Vào từng hold / Dwemer ruin / đền với follower của từng giọng, có câu đúng chỗ.
- [ ] Không nói khi đang đánh nhau hoặc đang trong hội thoại.
- [ ] Đổi location liên tục: tối đa 1 câu mỗi 3 lần đổi.
- [ ] Câu đã nói không lặp lại trong 3 ngày game.

## Build (ESL + script + voice jobs)

```
py -3 build_esl.py build
```

Writes into `build/`:
- `GenericFollowerDialogueExpansion.esp` (ESL flag, only master Skyrim.esm): quest `GFDE` (start game enabled, player alias
  with `GFDE_PlayerAlias`), one topic per context, one INFO per line (condition GetIsVoiceType, Random flag,
  emotion from the CSV). Lines marked "not Altmer"/"not Dunmer" also check the player's race.
- `Seq/GenericFollowerDialogueExpansion.seq`
- `Scripts/Source/GFDE_PlayerAlias.psc`: compile it with the Creation Kit's PapyrusCompiler (imports: vanilla
  sources, SKSE sources, powerofthree's Papyrus Extender sources) into `Scripts/GFDE_PlayerAlias.pex`.
- `jobs.json` for `f5gen.py`: `py -3 f5gen.py build\jobs.json <mfr-lib\voice> <workdir> build` makes
  `build/sound/voice/genericfollowerdialogueexpansion.esp/<voicetype>/*.fuz`.
- `fuz_names.csv`: line id -> voice file name.

Requirements in game: SKSE, powerofthree's Papyrus Extender (follower list). Survival Mode, Dawnguard and
Dragonborn forms are read at run time, so the plugin has no extra masters.

What the script does:
- Place comments only after 3 location changes since the last comment; each context then rests 3 game days.
  Order of checks on a location change: finished quests, temple/special place/city/town being entered,
  dungeon type keyword, new hold.
- Boss: in a location with alive refs of type Boss it checks every 2 s; first follower fighting a Boss ref says
  Boss_Start, Boss_Defeated when none are alive. No cooldown for these.
- Every 30 game minutes: finished quests, Survival Mode needs (cold/hunger/exhaustion stage 3+, warm after
  being cold), then weather change outdoors (rain, snow, clear after rain/snow) and night/dawn.
- Quests done before the mod was installed stay silent. Alternative endings of one quest give one comment.
- At least 1 game hour between two comments (bosses and quests excepted).

Test build: `py -3 build_esl.py build-test --test=test50.txt` keeps only the listed lines and sets
ChangesBetweenComments 1, CooldownDays 0, MinGapDays 0, so every location change can trigger a comment.
