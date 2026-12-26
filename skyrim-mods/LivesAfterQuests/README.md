# Lives After Quests (bản thử 0.2.0)

NPC biến mất hoặc bị bỏ lại trong hầm mộ sau quest sẽ sống tiếp ở một quán trọ và tuyển được làm follower.
Bản thử có Eisa Blackthorn và Salma (Nightgate Inn), Selveni Nethri (The Bee and Barb), Anska (Windpeak Inn).

## Cách hoạt động
- Không có record NPC nào trong ESL, nên replacer nào cũng ăn, không cần patch.
- Eisa và Salma bị game xóa hẳn: `LAQ_PlayerAlias` tạo lại họ từ record gốc.
- Selveni (bị disable) và Anska (đứng lại trong hầm mộ) vẫn còn trong save: `LAQ_Resident` dời đúng người đó tới chỗ ở mới.
- Script chỉ chạy 10 giây sau khi đổi location hoặc load save, và dừng khi người đó đã có chỗ ở.
- Đổi chỗ ở hoặc thêm người: sửa bảng `RESIDENTS` trong `build_esl.py`. Mỗi người có quest riêng nên thêm người mới không đụng tới save đang dùng mod. Chỉ thêm vào cuối bảng.

| NPC | Quay lại khi | Không quay lại khi |
|---|---|---|
| Eisa | Đã chia tay êm đẹp (stage 16) và xong The Pale Lady (stage 100) | Cô ấy trở mặt (stage 19) hoặc đã chết |
| Salma | Gathrik đã chết (stage 80) và quest Coming of Age đã dừng (Beem-Ja chết, người chơi rời hầm mộ) | Đã chết |
| Selveni | Đã ra khỏi Southfringe Sanctum (stage 100) | Đã chết |
| Anska | Đã nhận lại cuộn giấy ở High Gate Ruins (stage 100) và người chơi đã rời đi | Đã chết |

Save cũ đã xong các quest này vẫn dùng được, vì script chỉ đọc stage.

## Cần có
- Không cần plugin SKSE nào để chạy.
- Giọng FemaleNord (Eisa, Anska) và FemaleCoward (Selveni) không có thoại follower chung trong bản gốc. Relationship Dialogue Overhaul thêm phần đó.

## Build
```
python build_esl.py build
```
Tạo `build/LivesAfterQuests.esp` và `build/Seq/LivesAfterQuests.seq`. Biên dịch
hai file trong `Scripts/Source` bằng PapyrusCompiler của Creation Kit với nguồn script vanilla,
ra `Scripts/*.pex`.

## Cài bản thử vào MO2
Tạo thư mục mới `MO2/mods/LivesAfterQuests 0.2.0`, không ghi đè bản cũ và không sửa modlist. Trong đó có
`LivesAfterQuests.esp`, `Seq/LivesAfterQuests.seq`, `Scripts/*.pex` và `Scripts/Source/*.psc`.
MD5 của bản 0.2.0: esp `f6bbe40c3475e56afa300569a8fa1d28`, seq `dc91e23e3503b1ae5321214d5827ef3f`.

## Thử nhanh bằng console (dùng save nháp)
```
startquest dunFrostmereCryptQST
setstage dunFrostmereCryptQST 16
setstage dunFrostmereCryptQST 20
setstage dunFrostmereCryptQST 100

startquest dunIronbindQST
setstage dunIronbindQST 80
stopquest dunIronbindQST

prid 0006f120
disable
setstage dunSouthfringeQST 100

setstage dunHighGateRuinsQST 100

coc Riverwood
```
Đóng console, đợi khoảng 10 giây đến khi có thông báo ở góc màn hình, rồi `coc NightgateInn`, `coc RiftenBeeandBarb` hoặc `coc DawnstarWindpeakInn`.
