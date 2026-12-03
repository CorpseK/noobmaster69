# ThunderchildNPCs

SKSE plugin, không có ESP. Add-on cho
[Thunderchild - Epic Shouts and Immersion](https://www.nexusmods.com/skyrimspecialedition/mods/1460):
một số NPC học được **1 shout mới** của Thunderchild, giống cách SPID phân phối nhưng mod tự tìm shout.

## Tính năng
- Lúc game load, mod lấy mọi shout (SHOU) trong plugin Thunderchild.
- **Không chạy script nào của Thunderchild trên NPC:** mod đọc thẳng file `.esp` trong `Data`, tìm magic effect có
  Papyrus script (VMAD), loại mọi shout dùng effect đó (nhiều shout đọc dữ liệu riêng của player hoặc làm hiệu ứng
  cả vùng). Không đọc được file thì mặc định không phát shout nào (`bRequireScriptCheck=1`).
- Hai nhóm NPC:
  - **humanoid** (bandit, lính, pháp sư...): level ≥ 25, tỉ lệ 8%.
  - **undead** (draugr, dragon priest, nhận theo tên race): level ≥ 30, tỉ lệ 15%.
- Mỗi NPC tối đa **1 shout** từ mod. Kết quả cố định theo FormID nên lần nào vào game cũng như nhau.
- Mặc định bỏ qua NPC unique (Ulfric, Miraak, Greybeards...), essential/protected, follower, trẻ em. NPC lấy spell
  từ template thì bỏ qua (template của nó sẽ được xét).
- `[ExcludeShout]` để loại shout, `[ShoutTarget]` để giới hạn shout cho humanoid hoặc undead (vd. shout băng/linh hồn
  chỉ cho draugr).
- Shout được thêm vào spell list của **base NPC trong RAM**. Không ghi gì vào save: gỡ mod là NPC hết shout từ lần
  load sau.

**Lưu ý:**
- NPC biết đủ cả 3 word nên dùng shout mạnh nhất. Muốn nhẹ hơn thì tăng level tối thiểu hoặc giảm tỉ lệ.
- Shout NPC không có tiếng hô. Có thể dùng thêm
  [Draugr Shout Voicing - SKSE](https://www.nexusmods.com/skyrimspecialedition/mods/152736).

**Cần:** Thunderchild. Không có Thunderchild thì mod chỉ ghi log rồi không làm gì.

## Cài
Copy `SKSE/Plugins/ThunderchildNPCs.dll` và `SKSE/Plugins/ThunderchildNPCs.ini` vào `Data/`.
Nếu file plugin Thunderchild của bạn tên khác, sửa `sPlugin` trong INI.

## Cần test in-game
Log ở `Documents/My Games/Skyrim Special Edition/SKSE/ThunderchildNPCs.log`.
- [ ] Log có dòng `Read Thunderchild...: N magic effects, M with scripts`.
- [ ] Danh sách `use ...` và `skip ... has scripts`. **Gửi lại log này**: nếu gần như shout nào cũng bị loại vì script
      thì mình sẽ xem cách khác.
- [ ] Dòng `NPCs: ... humanoid X eligible, Y got a shout; undead ...` + số NPC cho từng shout.
- [ ] Bật `bVerboseLog=1`: thấy NPC nào nhận shout gì. Tìm một con trong game (`help "<tên>"` ở console, hoặc
      More Informative Console tab Spells) → có shout.
- [ ] Đánh với NPC đó: **NPC có hô shout không**. Đây là điểm cần xác nhận nhất, humanoid vanilla ít khi dùng shout.
- [ ] Đánh draugr cấp cao trong dungeon → không quá khó / không crash.
- [ ] Follower, NPC có tên, trẻ em → không có shout.
- [ ] Gỡ DLL, load save → NPC hết shout, save không lỗi.

## Lịch sử
- 0.1.0: bản đầu.
