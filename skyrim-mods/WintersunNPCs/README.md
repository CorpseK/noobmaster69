# WintersunNPCs

SKSE plugin, không có ESP. Add-on cho
[Wintersun - Faiths of Skyrim](https://www.nexusmods.com/skyrimspecialedition/mods/22506): NPC cũng theo đạo.
Mỗi NPC theo tối đa **1 vị thần** hợp với phe/race của họ và nhận gift **Follower** (bậc 1) của vị thần đó.
Không bao giờ phát gift Devotee.

## Tính năng
- Luật trong INI, mặc định:

  | Phe / race | Thần | Gift | Tỉ lệ / level tối thiểu |
  |---|---|---|---|
  | Vigilant of Stendarr | Stendarr | Sacred Resolve (ít sát thương từ daedra/undead) | 70% / 1 |
  | Dawnguard | Meridia | Purification (mạnh hơn với undead) | 40% / 10 |
  | Vampire (thường + Volkihar) | Molag Bal | Eye of the Storm (hút Magicka/Stamina địch gần) | 30% / 15 |
  | Dark Brotherhood | Sithis | Primal Darkness (khó bị phát hiện) | 50% / 1 |
  | Thalmor | Trinimac | Tears of Man (mạnh hơn với con người) | 40% / 10 |
  | Stormcloak | Talos | Stormlord (mạnh hơn với elf) | 35% / 5 |
  | Imperial Legion | Akatosh | Father of Dragons (mạnh hơn với rồng) | 35% / 5 |
  | Forsworn | Hircine | Bitter Mercy (x2 sát thương lên mục tiêu sắp chết) | 35% / 10 |
  | College of Winterhold | Julianos | Divine Student (phép tốn ít magicka) | 50% / 1 |
  | Necromancer | Mannimarco | Dark Moon (undead triệu hồi ban đêm lâu hơn) | 40% / 10 |
  | Skaal | All-Maker | Wellspring of Life (phép hồi máu mạnh hơn) | 60% / 1 |
  | Orc (race) | Malacath | Deathbringer (power attack mạnh hơn) | 30% / 10 |
  | Redguard (race) | Leki | Spirit Sword (power attack xuyên giáp) | 25% / 10 |
  | Khajiit (race) | Riddle'Thar | Path to Llesw'er (mọi skill tăng) | 25% / 10 |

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
- **Favor giả cho NPC:** theo description, Wintersun tính độ mạnh gift theo favor lưu trong actor value
  `VoicePoints`/`VoiceRate`. NPC không có favor, nên mod hook `GetActorValue` của Character (chỉ 2 actor value đó,
  chỉ NPC đang giữ gift) và trả về `iFavorPercent` (30%) của mức cao nhất. Mức cao nhất được đoán từ điều kiện
  của gift. Không đoán được thì log ghi `no favor scaling found` và phải điền `fFavorValue` (xem checklist).
  Player là `PlayerCharacter` (vtable khác) nên không bị ảnh hưởng.
- Gift được thêm vào spell list/perk của **base NPC trong RAM**, giống SPID. Không ghi gì vào save: gỡ mod là NPC
  hết gift từ lần load sau.
- Bộ lọc: humanoid, không phải trẻ em, bỏ essential và follower. Mặc định **giữ** NPC unique (tu sĩ, Vigilant có
  tên). NPC lấy spell từ template thì bỏ qua (template của nó sẽ được xét). Faction lấy từ template thì tự lần theo.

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
- [ ] Không có dòng `faction '...' not found` / `race '...' not found`. Có thì EditorID mình đoán sai: tra đúng
      tên trong xEdit rồi sửa INI (nghi nhất: `CollegeofWinterholdFaction`, `NecromancerFaction`,
      `DLC2SkaalVillageCitizenFaction`).
- [ ] Mỗi luật có dòng `[Tên] Thần -> ability/perk XXXXXX 'Tên' (EditorID) - ...`. Luật bị bỏ ghi
      `not found` hoặc `uses scripts`. **Gửi lại phần log từ `Abilities in` tới hết danh sách luật** để chỉnh
      tên gift, xem gift nào bị loại vì script và cách tính favor có đúng không.
- [ ] Dòng favor: `VoicePoints=...` hay `no favor scaling found`. Nếu là `no favor scaling found` mà gift ghi
      "based on favor": theo một vị thần, lên 100% favor, gõ console `player.getav voicepoints`, điền số đó vào
      `fFavorValue`.
- [ ] Có `WARNING: has player-only conditions` không (gift đó có thể không có tác dụng trên NPC → tắt luật).
- [ ] `NPCs: N checked, M eligible, K matched a rule, G got a gift` + số NPC từng luật.
- [ ] Bật `bVerboseLog=1`: thấy NPC nào theo thần nào.
- [ ] Trong game: click một Vigilant/Stormcloak có trong log ở console, xem tab Spells/Perks bằng More
      Informative Console → có gift. `getav voicepoints` trên NPC đó → ra số favor của mod.
- [ ] Player: `player.getav voicepoints` vẫn như trước khi cài mod (hook không đụng player).
- [ ] Đánh với Vigilant (vs daedra/undead), Stormcloak/Thalmor, vampire... → không quá mạnh. Mạnh quá thì giảm
      `Chance` của luật hoặc `iFavorPercent`.
- [ ] Follower, trẻ em, NPC essential → không có gift.
- [ ] Gỡ DLL, load save → NPC hết gift, save không lỗi.

## Lịch sử
- 0.1.0: bản đầu.
