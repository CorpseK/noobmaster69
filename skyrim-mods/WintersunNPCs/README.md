# WintersunNPCs

SKSE plugin, không có ESP. Add-on cho
[Wintersun - Faiths of Skyrim](https://www.nexusmods.com/skyrimspecialedition/mods/22506): NPC cũng theo đạo.
Mỗi NPC theo tối đa **1 vị thần** hợp với phe/race của họ và nhận gift **Follower** (bậc 1) của vị thần đó.
Không bao giờ phát gift Devotee.

Đã kiểm với file Wintersun thật (`Wintersun - Faiths of Skyrim.esp`, xem `wintersun_report.md`): ability
"Follower of X" của Wintersun đều có Papyrus script hoặc cloak chỉ chạy trên player, nên mod phát **perk cùng bậc**
(`WSN_..._Boon1_Perk`): không script, là phần cộng sát thương / giảm chi phí thật của gift.

## Tính năng
- Luật trong INI, mặc định:

  | Phe / race | Thần | Gift (perk) | Tỉ lệ / level tối thiểu |
  |---|---|---|---|
  | Vigilant of Stendarr | Stendarr | Sacred Resolve (ít sát thương từ daedra/undead) | 70% / 1 |
  | Dawnguard | Meridia | Purification (mạnh hơn với undead) | 40% / 10 |
  | Thalmor | Trinimac | Tears of Man (mạnh hơn với con người) | 40% / 10 |
  | Stormcloak | Talos | Stormlord (mạnh hơn với elf) | 35% / 5 |
  | Imperial Legion | Akatosh | Father of Dragons (mạnh hơn với rồng) | 35% / 5 |
  | College of Winterhold | Julianos | Divine Student (phép tốn ít magicka) | 50% / 1 |
  | Necromancer | Mannimarco | Dark Moon (undead triệu hồi ban đêm lâu hơn) | 40% / 10 |
  | Skaal | All-Maker | Wellspring of Life (phép hồi máu mạnh hơn) | 60% / 1 |
  | Orc (race) | Malacath | Deathbringer (power attack mạnh hơn) | 30% / 10 |
  | Redguard (race) | Leki | Spirit Sword (power attack xuyên giáp) | 25% / 10 |
  | Khajiit (race) | Riddle'Thar | Path to Llesw'er (nhiều chỉ số tăng chút ít) | 25% / 10 |

  Tắt sẵn (`Enabled=0`, lý do ghi trong INI): Vampire/Molag Bal (ability có script + chỉ player, perk chỉ tăng
  phép riêng của Wintersun), Dark Brotherhood/Sithis (ability là script, perk tính khoảng cách tới player),
  Forsworn/Hircine (ability chỉ player, perk dùng favor Hircine của **player**), tu sĩ Arkay.

  Luật xét theo thứ tự trong file. Luật đầu tiên khớp phe/race sẽ quyết định, nên phe đứng trước race: Orc là
  Stormcloak thì theo Talos. Roll trượt thì NPC không theo ai. Gift chỉ có tác dụng khi cầu nguyện, nhặt đồ, mua
  bán (Mara, Zenithar, Hermaeus Mora...) vô dụng với NPC nên không có trong danh sách.
- **Tìm gift không cần biết FormID:** mod tìm theo tên trong game (tên spell, tên effect hoặc tên perk), theo
  EditorID hoặc theo `0xID`. Log in danh sách mọi ability/perk của Wintersun (FormID + EditorID + tên + có script
  hay không) để sửa INI nếu tên không khớp (vd bản dịch đổi tên).
- **Không chạy script nào của Wintersun trên NPC:** mod đọc thẳng file `.esp` trong `Data`. Gift có magic effect
  hoặc perk gắn Papyrus script (VMAD) bị bỏ, kèm lý do trong log.
- **Faction/race ghi bằng EditorID:** mod đọc nhóm FACT/RACE của Skyrim.esm, Update, Dawnguard, HearthFires,
  Dragonborn (chỉ nhảy qua header nên rất nhanh). Ghi kiểu `File.esp|0x123456` cũng được.
- **Favor giả cho NPC:** Wintersun đặt `VoiceRate` của player = favor × 0.1 (0–10), perk Follower nhân theo
  `1 + VoiceRate × 0.01…0.03`. NPC có `VoiceRate` = 1 (gần như không có favor), nên mod hook `GetActorValue`
  của Character (chỉ `VoicePoints`/`VoiceRate`, chỉ NPC đang giữ gift) và trả về `fFavorRateMax` (10) ×
  `iFavorPercent` (30%) = **3**. Ví dụ Talos: +6% sát thương lên elf (100% favor là +20%). Mod tự nhận perk entry
  kiểu "× (1 + AV × hệ số)" trên VoiceRate; vẫn hiểu điều kiện `VoicePoints`/`VoiceRate == N` như trước.
  Player là `PlayerCharacter` (vtable khác) nên không bị ảnh hưởng. Tác dụng phụ: `VoiceRate` cũng là hệ số hồi
  shout, NPC có gift biết shout (hiếm) sẽ hồi shout chậm hơn.
- Gift được thêm vào spell list/perk của **base NPC trong RAM**, giống SPID. Gỡ mod là NPC có bản ghi riêng hết
  gift từ lần load sau.
- **NPC leveled** (lấy spell/perk từ template: phần lớn lính Stormcloak/Legion, Vigilant, Dawnguard, Thalmor,
  necromancer...): template của chúng không thuộc phe nên không xét lúc load data được. Với `bLeveledNPCs=1` (mặc
  định), lúc NPC đó được load trong game, mod xét faction/race/level **của chính NPC** và roll theo ID của NPC
  (cố định cho NPC đặt sẵn, ngẫu nhiên cho NPC spawn), rồi thêm gift vào base riêng (`FF......`) mà engine tạo cho
  từng NPC leveled. Base riêng này có thể được lưu trong save: gỡ mod thì NPC leveled đã gặp có thể giữ gift tới
  khi cell reset.
- Bộ lọc: humanoid, không phải trẻ em, bỏ essential và follower. Mặc định **giữ** NPC unique (tu sĩ, Vigilant có
  tên). Faction lấy từ template thì tự lần theo.

**Cần:** Wintersun. Không có Wintersun thì mod chỉ ghi log rồi không làm gì.

## Cài
Copy `SKSE/Plugins/WintersunNPCs.dll` và `SKSE/Plugins/WintersunNPCs.ini` vào `Data/`.

## Kiểm trước khi vào game (máy nhà)
Đọc thẳng file mod + file game, không cần mở game:

```bat
cd skyrim-mods\tools
py -I wintersun_dump.py --plugin "<MO2>\mods\<thư mục Wintersun>\Wintersun - Faiths of Skyrim.esp" --data "<Skyrim>\Data" --write-ini WintersunNPCs.fixed.ini
```

`wintersun_report.md` cho biết từng luật: gift tìm được hay không (kèm EditorID), có script không, điều kiện favor,
faction/race nào sai tên (có gợi ý). `WintersunNPCs.fixed.ini` là bản INI đã đổi `Ability=` sang EditorID.
Gửi lại report (hoặc commit nó) để chỉnh INI trước khi test.

## Cần test in-game
Log ở `Documents/My Games/Skyrim Special Edition/SKSE/WintersunNPCs.log`.
- [ ] Log có `Read Wintersun - Faiths of Skyrim.esp: N SPEL/PERK/MGEF records, M with scripts` (M > 0).
      Tên file khác thì sửa `sPlugin`.
- [ ] `Read Skyrim.esm: N faction/race EditorIDs` (N cỡ vài nghìn) và các DLC.
- [ ] Không có dòng `faction '...' not found` / `race '...' not found` (tool đã kiểm đủ trên Skyrim.esm/DLC).
- [ ] Mỗi luật có dòng `[Tên] Thần -> ability/perk XXXXXX 'Tên' (EditorID) - ...`. Luật bị bỏ ghi
      `not found` hoặc `uses scripts`. **Gửi lại phần log từ `Abilities in` tới hết danh sách luật** để chỉnh
      tên gift, xem gift nào bị loại vì script và cách tính favor có đúng không.
- [ ] Dòng favor của mỗi luật: `VoiceRate=3.00 (perk scales with VoiceRate)`. Thấy `no favor scaling found` thì
      báo lại. Muốn kiểm mức tối đa: theo một vị thần, lên 100% favor, `player.getav voicerate` → phải ra 10
      (khác thì sửa `fFavorRateMax`).
- [ ] Có `WARNING: has player-only conditions` không (gift đó có thể không có tác dụng trên NPC → tắt luật).
- [ ] `NPCs: N checked, M eligible, K matched a rule, G got a gift` + số NPC từng luật.
- [ ] `Leveled NPCs: gifts are given when they load (bLeveledNPCs=1)` và sau mỗi lần load save:
      `Leveled NPCs: X got a gift on this load`. Với `bVerboseLog=1` có dòng `leveled ... -> Talos (Stormcloaks)`.
- [ ] Test nhanh: console `bat wsn_friendly` / `bat wsn_hostile` (file trong thư mục game, tạo bằng
      `tools/wintersun_testbat.py`). Mỗi NPC leveled spawn ra chỉ có `Chance`% nhận gift nên bat spawn vài con.
- [ ] Bật `bVerboseLog=1`: thấy NPC nào theo thần nào.
- [ ] Trong game: click một Vigilant/Stormcloak có trong log ở console, xem tab Spells/Perks bằng More
      Informative Console → có perk `WSN_..._Boon1_Perk`. `getav voicerate` trên NPC đó → 3.
- [ ] Player: `player.getav voicerate` vẫn như trước khi cài mod (hook không đụng player).
- [ ] Đánh với Vigilant (vs daedra/undead), Stormcloak/Thalmor, vampire... → không quá mạnh. Mạnh quá thì giảm
      `Chance` của luật hoặc `iFavorPercent`.
- [ ] Follower, trẻ em, NPC essential → không có gift.
- [ ] Gỡ DLL, load save → NPC hết gift, save không lỗi.

## Lịch sử
- 0.1.0: bản đầu.
- 0.2.0: kiểm với file Wintersun thật. INI dùng EditorID perk `WSN_..._Boon1_Perk` (ability đều có script / chỉ
  player); tắt Molag Bal, Sithis, Hircine. Favor giả qua `VoiceRate` cho perk "× (1 + VoiceRate × N)", thêm
  `fFavorRateMax`. Cảnh báo "player-only" không còn báo nhầm điều kiện `GetIsID(Player) == 0`.
- 0.3.0: NPC leveled (lính phe thường) nhận gift lúc được load (`bLeveledNPCs`). Trước đó chúng bị bỏ qua hết,
  vd Stormcloak/Dawnguard có 0 NPC nhận gift.
