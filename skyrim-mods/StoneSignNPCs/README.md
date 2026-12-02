# StoneSignNPCs

SKSE plugin, không có ESP. Add-on cho
[Andromeda - Unique Standing Stones of Skyrim](https://www.nexusmods.com/skyrimspecialedition/mods/14910):
NPC cũng có sức mạnh standing stone như player. Mỗi NPC được tối đa **1 ability thụ động** hợp với class của họ.

## Tính năng
- Lúc game load, mod đọc mọi ability trong plugin Andromeda và **chỉ giữ ability thụ động thuần cộng/trừ chỉ số**
  (mọi effect là Value Modifier / Peak Value Modifier / Dual Value Modifier). Ability có script, summon, power chủ
  động... bị bỏ. Log ghi rõ ability nào được dùng, ability nào bị bỏ và vì sao.
- **Không chạy script nào của Andromeda trên NPC:** mod đọc thẳng file `.esp` trong `Data`, tìm magic effect có
  Papyrus script gắn vào (VMAD) và loại mọi ability dùng effect đó, kể cả khi effect thuộc loại cộng chỉ số. Phần
  ability nhiều script của mod gốc chính là thứ dễ crash khi đánh trận đông người. Không đọc được file thì mặc định
  không phát ability nào (`bRequireScriptCheck=1`).
- Mỗi ability được xếp nhóm theo chỉ số nó tăng: **warrior** (vũ khí cận chiến, block, heavy armor, smithing,
  stamina), **mage** (5 trường phép, enchanting, magicka), **thief** (archery, light armor, sneak, lockpicking,
  pickpocket, alchemy, speech, tốc độ), hoặc **general** (máu, kháng...). Sửa nhóm bằng `[AbilityGroup]`.
- NPC được xếp nhóm theo skill weight của class. NPC đủ điều kiện có `iChancePercent` (25%) nhận **1 ability** của
  nhóm mình hoặc nhóm general. Kết quả cố định theo FormID nên lần nào vào game cũng như nhau.
- Điều kiện: humanoid (`ActorTypeNPC`), không phải trẻ em, level ≥ `iMinLevel` (15), mặc định bỏ qua NPC unique,
  essential/protected và follower. NPC lấy spell từ template thì bỏ qua (template của nó sẽ được xét).
- Ability được thêm vào spell list của **base NPC trong RAM**, giống SPID. Không ghi gì vào save: gỡ mod là NPC hết
  ability từ lần load sau.

**Cần:** Andromeda. Không có Andromeda thì mod chỉ ghi log rồi không làm gì.

## Cài
Copy `SKSE/Plugins/StoneSignNPCs.dll` và `SKSE/Plugins/StoneSignNPCs.ini` vào `Data/`.

## Cần test in-game
Log ở `Documents/My Games/Skyrim Special Edition/SKSE/StoneSignNPCs.log`.
- [ ] Log có dòng `Read Andromeda...: N magic effects, M with scripts` (M > 0 là đúng, mod gốc nhiều script).
- [ ] Ability bị loại vì script có ghi `has scripts` trong log.
- [ ] Log có danh sách `use ... -> warrior/mage/thief/general` và `skip ...`. **Gửi lại log này** để xem cách xếp nhóm
      có hợp lý không và có ability nào lẽ ra phải bỏ (vd. ability chỉ có ý nghĩa với player).
- [ ] Dòng `NPCs: N checked, M eligible, K got an ability` + số NPC cho từng ability. K khoảng 25% của M.
- [ ] Bật `bVerboseLog=1`: thấy NPC nào nhận ability gì.
- [ ] Trong game: click một bandit/guard trong danh sách log ở console, `help "<tên ability>"` hoặc dùng
      More Informative Console xem tab Spells/Active Effects → có ability.
- [ ] Đánh nhau với vài nhóm bandit cấp cao → không bị quá mạnh. Thấy mạnh quá thì giảm `iChancePercent` hoặc tăng
      `iMinLevel`, hoặc loại ability đó bằng `[ExcludeAbility]`.
- [ ] Follower, NPC có tên (Jarl, chủ shop), trẻ em → không có ability.
- [ ] Gỡ DLL, load save → NPC hết ability, save không lỗi.

## Lịch sử
- 0.2.0: đọc file plugin, loại ability có effect gắn script (VMAD).
- 0.1.0: bản đầu.
