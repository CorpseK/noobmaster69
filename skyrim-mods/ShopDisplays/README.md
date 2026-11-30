# ShopDisplays

SKSE plugin, không có ESP. Mua được đồ đang **bày** trong cửa hàng (kiếm treo tường, giáp trên ma-nơ-canh,
bình mead trên quầy quán trọ...) thay vì phải ăn trộm.

## Cách hoạt động (mặc định: chế độ menu, `bMenuMode=1`)
1. Lúc bạn **tương tác** với một vendor (bắt chuyện, hoặc quartermaster mở shop thẳng), mod tìm đồ đang bày trong
   cell đó có chủ là vendor (NPC đó hoặc faction vendor của họ) và **thêm một bản** của từng món vào rương hàng
   của vendor.
2. Mở menu mua → đồ đang bày nằm trong danh sách như hàng thường. Giá do game tính: Speech, perk Haggling,
   mod barter đều có tác dụng. Không cần hộp hỏi.
3. Kết thúc nói chuyện / đóng menu → mod đếm lại rương:
   - Mua bao nhiêu bản của một món thì bấy nhiêu món đang bày **biến mất khỏi thế giới** (kể cả khi vendor vốn có
     sẵn món đó trong hàng). Bán lại cho vendor thì món bày **không** hiện lại.
   - Bản chưa mua được rút khỏi rương, hàng của vendor trở về như cũ.
4. Game không cho save khi đang nói chuyện hay mở menu mua, nên bản thêm tạm không bao giờ vào save. Nếu tương tác
   mà không mở menu nào (vendor bận...), sau 5 giây mod tự rút đồ lại.

Món "đang bày" = đồ (vũ khí, giáp, đạn, misc, soul gem, chìa, thuốc, ingredient, sách, scroll) nằm trong cell của
vendor, nhặt là phạm tội, chủ là vendor đó. Bỏ qua gold, item quest, đồ không tên.

## Chế độ mua trực tiếp (tùy chọn, `bDirectBuy=1`)
Cách của bản 0.1: nhìn vào món đồ trưng → chữ `Buy (N gold)` → bấm E → xác nhận → trả tiền, nhặt không tính trộm.
Giá = giá trị × hệ số barter theo Speech × `fPriceMult`, **chưa tính perk**. Bật được cùng lúc với chế độ menu.

## Cài
Copy `SKSE/Plugins/ShopDisplays.dll` và `SKSE/Plugins/ShopDisplays.ini` vào `Data/`. Thêm/gỡ giữa save được: mod chỉ
ẩn (disable) món đã mua, hoặc đổi chủ thành bạn ở chế độ mua trực tiếp, không lưu gì khác.

## Cần test in-game
Bật `bVerboseLog=1`. Log ở `Documents/My Games/Skyrim Special Edition/SKSE/ShopDisplays.log`.

### Chế độ menu
- [ ] Log có `Menu mode on`.
- [ ] Warmaiden's (Whiterun): nói chuyện với Adrianne/Ulfberth → log `Session N: merchant ... added X displayed item(s)`
      + danh sách `display '...'`. Mở menu mua → kiếm/giáp đang treo có trong danh sách.
- [ ] Mua 1 món đang bày → thoát nói chuyện → món treo tường đó biến mất, log `bought: hide display ...`.
- [ ] Mở lại menu mua → các món chưa mua vẫn có, món đã mua không còn bản thừa.
- [ ] Không mua gì → thoát → log `... 0 displayed item(s) bought`, hàng của vendor như cũ (so số lượng trước/sau).
- [ ] Vendor vốn có sẵn món giống món đang bày (vd. Iron Sword): mua 1 bản → món bày biến mất.
- [ ] Bán lại món đó cho vendor → món bày không hiện lại.
- [ ] Bannered Mare (Hulda), Belethor's, Arcadia's Cauldron, Riverwood Trader: đồ trên quầy/kệ có trong menu.
- [ ] Quartermaster ở trại Civil War: tương tác → menu mua có đồ bày (nếu trại có đồ bày của họ).
- [ ] Nói chuyện với vendor về quest rồi thoát, không mở menu mua → log `menus closed`, không mất đồ nào.
- [ ] Tương tác với vendor đang bận/không mở thoại → sau 5 giây log `no menu opened`.
- [ ] Save/load sau khi mua → món đã mua vẫn biến mất, hàng vendor không có bản thừa.
- [ ] Đồ trong nhà dân vẫn là trộm như vanilla.

### Chế độ mua trực tiếp (`bDirectBuy=1`)
- [ ] Log có 10 dòng `Hooked ...::Activate / GetActivateText`.
- [ ] Nhìn kiếm treo tường → `Buy (N gold)`. Bấm E → hộp hỏi → Buy → gold giảm, kiếm vào túi, không bounty.
- [ ] Cancel → không mất gì. Không đủ gold → thông báo.

Gặp lỗi thì gửi lại file log + tên cửa hàng/món đồ.

## Lịch sử
- 0.2.0: chế độ menu (mặc định): đồ đang bày hiện trong menu mua của vendor. Mua trực tiếp thành tùy chọn `bDirectBuy`.
- 0.1.0: bản đầu (mua trực tiếp).
