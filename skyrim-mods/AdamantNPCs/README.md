# AdamantNPCs

SKSE plugin, không có ESP. Add-on cho
[Adamant - A Perk Overhaul](https://www.nexusmods.com/skyrimspecialedition/mods/30191):
NPC nhận perk trong cây skill **theo skill thật của họ**, như dùng SPID nhưng không cần danh sách viết tay. Thay cho
patch cũ "Adamant Perks For NPCs" (bỏ từ 2023, làm phình Papyrus log).

## Tính năng
- Mod đi theo cây perk đang có trong game (cây của Adamant khi cài Adamant), nên **luôn khớp với bản Adamant đang
  dùng**, kể cả khi Adamant cập nhật.
- **Không chạy script nào trên NPC:** mod đọc thẳng file `Adamant.esp`, tìm perk có script fragment và magic effect có
  Papyrus script (VMAD), kể cả bản Adamant sửa đè perk vanilla. Perk dính script không bao giờ được phát.
- Bỏ perk chỉ có tác dụng với player: perk thêm lựa chọn khi activate, chọn spell/chữ, perk gắn quest.
- Mặc định chỉ phát cho các cây chiến đấu và phép: một tay, hai tay, cung, block, giáp nặng, giáp nhẹ, sneak, 5 trường
  phép. Các cây rèn, giả kim, enchant, lockpick, móc túi, speech bị bỏ (`sSkillTrees`).
- Cách phát cho từng NPC:
  - Chỉ xét cây có skill ≥ `iMinSkill` (25).
  - Đi từ gốc cây: perk chỉ được phát khi NPC đủ skill yêu cầu **và** đã có perk cha. Rank 2, 3... cũng phải đủ
    skill.
  - Mỗi perk roll tỉ lệ: perk không yêu cầu skill là 60%, perk cần skill 100 là 15%, ở giữa nội suy.
  - Tối đa 3 perk mỗi cây, 8 perk mỗi NPC.
  - Kết quả cố định theo FormID nên lần nào vào game cũng như nhau.
- Skill lấy từ bản ghi NPC trong plugin, nên **NPC level theo player không có thêm perk khi player lên level**.
- Mặc định bỏ qua NPC unique, essential/protected, follower, trẻ em, creature. NPC lấy spell từ template thì bỏ qua
  (template của nó sẽ được xét).
- Perk được thêm vào **base NPC trong RAM**, giống SPID. Không ghi gì vào save: gỡ mod là NPC hết perk từ lần load
  sau.

**Cần:** Adamant. Không có Adamant thì mod chỉ ghi log rồi không làm gì (đặt `bRequirePlugin=0` để dùng với cây perk
vanilla hoặc mod perk khác, khi đó không có bước lọc script).

## Cài
Copy `SKSE/Plugins/AdamantNPCs.dll` và `SKSE/Plugins/AdamantNPCs.ini` vào `Data/`.

## Cần test in-game
Log ở `Documents/My Games/Skyrim Special Edition/SKSE/AdamantNPCs.log`.
- [ ] Log có dòng `Read Adamant.esp: N perks (M with scripts), ...`.
- [ ] Mỗi cây có dòng `<Cây>: N perk nodes, K rank(s) skipped` (N khoảng 10-20). N = 0 là sai.
- [ ] Dòng `skip ... has script fragments` / `player-only entry`. **Gửi lại log này** để xem có perk nào lẽ ra
      phải bỏ.
- [ ] Dòng `NPCs: N checked, M eligible, K got perks (P perks in total)` + số NPC cho từng perk. Nếu perk nào cũng
      0 NPC thì có thể mod không đọc được skill yêu cầu của perk, báo lại.
- [ ] Bật `bVerboseLog=1`: thấy NPC nào nhận perk gì. Một bandit chief nên có vài perk một tay/hai tay/giáp nặng,
      pháp sư nên có perk destruction.
- [ ] Trong game: chọn NPC trong console, `help "<tên perk>"` rồi `hasperk <id>` → 1 (hoặc More Informative Console).
- [ ] Đánh vài nhóm bandit/pháp sư → không quá mạnh. Thấy mạnh thì giảm `iChanceFirstPerk`, `iMaxPerksTotal`, hoặc
      loại perk bằng `[ExcludePerk]`.
- [ ] Papyrus log (nếu bật) không phình thêm.
- [ ] Follower, NPC có tên, trẻ em → không có perk.
- [ ] Gỡ DLL, load save → NPC hết perk, save không lỗi.

## Lịch sử
- 0.1.0: bản đầu.
