# Simple Gearing

Quản đồ của follower ngay trong menu trade, bằng chính các phím của game (đổi phím trong game thì mod đổi theo).
Chỉ là một file DLL SKSE, không có ESP. Chạy trên SE, AE và VR (bản VR chưa ai thử).

## Phím trong menu trade với follower

| Phím (mặc định) | Sự kiện của game | Tác dụng |
|---|---|---|
| E | Activate | Lấy / đưa đồ, như vanilla |
| Chuột trái / RT | RightEquip (Right Attack/Block) | Mặc vào **tay phải** của follower |
| Chuột phải / LT | LeftEquip (Left Attack/Block) | Mặc vào **tay trái** của follower |
| F / Y | YButton (Toggle POV) | Đồ của follower: thêm / bỏ khỏi danh sách ưu tiên của người đó (hiện icon trái tim). Khi đánh nhau, món ưu tiên luôn được chọn |
| T | ChargeItem | Đồ của follower: mở danh sách soul gem của player (như sạc vanilla), chọn viên để sạc vũ khí |
| R, Tab, C, Alt | | Giữ nguyên (lấy hết, thoát, xem đồ, chuyển phía) |

- Click vào **đồ của follower**: mặc, hoặc cởi nếu đang mặc.
- Click vào **đồ của player**: đưa cho follower rồi mặc luôn (giữ đúng bản enchant/temper). Đạn thì đưa cả chồng.
- Áo giáp, đạn, vũ khí hai tay: tay nào cũng được, món đồ tự quyết chỗ mặc. Đuốc luôn ở tay trái.
- Đồ không mặc được (potion, sách...) thì click không làm gì, đưa / lấy bằng E.
- Đồ quest của player không đưa bằng click.
- **Khóa đồ**: món mặc bằng mod được khóa, follower không tự đổi sang đồ "tốt hơn" sau khi đóng menu, đổi cell, load save
  hay cho nghỉ việc. Mod mặc lại nếu game vẫn đổi. Khi đánh nhau, vũ khí/đạn/đuốc nhường AI chọn (ví dụ đổi sang cung),
  hết trận thì mod trả lại món đã khóa (`bLockWeaponsInCombat=1` để giữ cả khi đánh).
- **Khi đánh nhau**: AI chấm điểm từng vũ khí để chọn món "mạnh nhất". Mod nâng điểm món đã khóa và món ưu tiên (F) lên
  cao nhất trong loại của nó (cận chiến / cung), nên AI vẫn chọn cận chiến hay bắn xa theo khoảng cách nhưng dùng đúng món bạn chọn.
  Thứ tự: món mặc bằng click > món ưu tiên (F, "đồ được phép dùng") > đồ khác trong túi. Đồ trong túi chỉ được dùng khi không có
  món được chọn nào hợp, ví dụ cần đánh xa mà không có cung được chọn, và follower không có phép tầm xa hoặc hết magicka. Cởi bằng click, hoặc lấy món đó đi, thì hết khóa. Lưu trong co-save.
- Sạc: danh sách soul gem hiện trên thẻ item, chọn viên nào thì dùng viên đó. Soul gem dùng lại được (Azura's Star) không có trong danh sách.

## Khi nào mod không làm gì

- Menu gift (tặng quà, cây trồng CC, đưa đồ cho quest), menu barter (vendor), lục rương, móc túi.
- NPC không phải follower (không phải teammate của player), đang trong cảnh SexLab, slave của Diary of Mine.
- Follower đang được NFF quản outfit (trong faction `nwsFF_OutfitFac`): menu trade chạy như bình thường.

## Cách hoạt động

SkyUI nhận phím equip của game qua callback `AttemptEquip` của `ContainerMenu.swf`. Khi menu trade với follower mở,
mod đặt một hàm C++ vào `Menu_mc.AttemptEquip`; trường hợp không xử lý thì gọi hàm gốc của SkyUI. Phím F và T đọc qua
input sink (không chặn phím nào). Danh sách ưu tiên lưu trong co-save SKSE. Không dùng ID Address Library riêng.

Cần SkyUI (bản SE 5.2 hoặc SkyUI VR).

## Dùng chung với mod khác

- **FollowerOutfitUnlock**: nên để bật. FOU giữ đồ follower không bị game thay lại outfit cũ, và vẫn tự mặc đồ đưa bằng E như trước.
- **Follower Equip Control**: làm cùng việc, đừng bật cả hai.

## Cần test in-game

Bật `bVerboseLog=1` (mặc định trong bản demo), log ở `Documents/My Games/Skyrim Special Edition/SKSE/SimpleGearing.log`.

- [ ] Log có `Event sinks registered` và dòng `SexLab: ..., Diary of Mine: ..., NFF outfit faction: true`.
- [ ] Mở trade với follower (không bật outfit NFF): log `equip keys act on the follower`.
- [ ] Phía follower, click trái vào kiếm một tay → follower cầm tay phải. Click phải → tay trái. Log `Equip key: hand 0/1`
      (nếu tay bị ngược thì báo lại: số tay của engine là phỏng đoán).
- [ ] Click vào đồ follower đang mặc → cởi ra.
- [ ] Phía player, click vào áo giáp / vũ khí enchant → sang túi follower và follower mặc đúng bản đó.
- [ ] E vẫn lấy / đưa như cũ, chuyển phía bằng Alt vẫn chạy, click vào tab / danh mục / thanh cuộn không bị ảnh hưởng.
- [ ] F trên đồ follower → thông báo "added to ...'s favorites"; F lần nữa → "removed". F phía player vẫn favorite cho player.
- [ ] T trên vũ khí enchant đã dùng của follower → hiện danh sách soul gem, chọn một viên → mất viên đó, thanh charge tăng.
- [ ] F → icon trái tim hiện trên đồ follower, còn sau khi đóng mở lại menu.
- [ ] Khóa kiếm cho follower có cung trong túi, đánh nhau → follower dùng kiếm, không đổi sang cung. Thêm cung vào ưu tiên (F) → bắn xa bằng cung đó, cận chiến bằng kiếm.
- [ ] Mặc đồ bằng click, đóng mở menu vài lần, đổi cell, cho nghỉ việc → follower vẫn giữ đồ (log `Putting locked ... back on` nếu game đổi).
- [ ] Follower bật outfit NFF → mod không làm gì (log `outfit managed by NFF`).
- [ ] Menu tặng quà / vendor / lục rương / cây trồng → không bị ảnh hưởng.
- [ ] Save, load: danh sách ưu tiên vẫn còn (log `Loaded favorites for N follower(s)`).
