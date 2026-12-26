# Lives After Quests (bản thử 0.1.0)

NPC bị game xóa sau quest của họ sẽ quay lại sống ở một quán trọ và tuyển được làm follower.
Bản thử chỉ có Eisa Blackthorn và Salma, cả hai ở Nightgate Inn.

## Cách hoạt động
- Không có record NPC nào trong ESL. Script tạo lại NPC từ đúng record gốc, nên replacer nào cũng ăn, không cần patch.
- Một quest chạy nền có ba alias: Player (giữ script), Eisa và Salma (gắn AI package sandbox ở quán trọ).
- Script chỉ chạy 10 giây sau khi đổi location hoặc load save, và dừng hẳn khi đã xong cả hai người.

| NPC | Quay lại khi | Không quay lại khi |
|---|---|---|
| Eisa | Đã chia tay êm đẹp (stage 16) và xong The Pale Lady (stage 100) | Cô ấy trở mặt (stage 19) hoặc đã chết |
| Salma | Gathrik đã chết (stage 80) và quest Coming of Age đã dừng (Beem-Ja chết, người chơi rời hầm mộ) | Đã chết |

Save cũ đã xong hai quest này vẫn dùng được, vì script chỉ đọc stage.

## Cần có
- Không cần plugin SKSE nào để chạy.
- Giọng FemaleNord của Eisa không có thoại follower chung trong bản gốc. Relationship Dialogue Overhaul thêm phần đó.

## Build
```
python build_esl.py build
```
Tạo `build/LivesAfterQuests.esp` và `build/Seq/LivesAfterQuests.seq`. Biên dịch
`Scripts/Source/LAQ_PlayerAlias.psc` bằng PapyrusCompiler của Creation Kit với nguồn script vanilla,
ra `Scripts/LAQ_PlayerAlias.pex`.

## Thử nhanh bằng console (dùng save nháp)
```
startquest dunFrostmereCryptQST
setstage dunFrostmereCryptQST 16
setstage dunFrostmereCryptQST 20
setstage dunFrostmereCryptQST 100

startquest dunIronbindQST
setstage dunIronbindQST 80
stopquest dunIronbindQST

coc Riverwood
```
Đóng console, đợi khoảng 10 giây đến khi có thông báo ở góc màn hình, rồi `coc NightgateInn`.
