# ShopDisplays

SKSE plugin, không có ESP. Mua được đồ đang **bày** trong cửa hàng (kiếm treo tường, giáp trên ma-nơ-canh,
bình mead trên quầy quán trọ...) thay vì phải ăn trộm.

## Khác gì cách cũ
Các mod/tính năng kiểu "vendor bán cả đồ đang bày" thường thêm món đó vào danh sách hàng của vendor, nên lúc có lúc
không (danh sách restock, món bị bỏ sót...). Mod này **không đụng vào danh sách bán**: bạn mua trực tiếp món đồ đang
nằm đó, nên món nào đang bày cũng mua được.

## Cách dùng
- Nhìn vào món đồ trưng: dòng chữ đổi thành `Buy (N gold)` + tên món.
- Bấm E → hộp hỏi `Buy <tên> for N gold?` → **Buy** → trả tiền, nhặt món đồ như bình thường, **không bị tính trộm**.
- Không đủ tiền: thông báo `You need N gold to buy this.`, không nhặt.
- Tiền vào rương hàng của vendor (giống bán qua menu) hoặc vào túi chủ shop nếu faction không có rương.

## Điều kiện để một món "đang bán"
- Nhặt món đó là phạm tội (có chủ, không phải của bạn).
- Chủ là NPC có faction vendor, hoặc là chính faction vendor (vd. `ServicesWhiterunBelethor`). Đồ trong nhà dân
  thường **không** mua được, vẫn là trộm như vanilla.
- Chủ shop đang ở trong cùng cell, còn sống, không thù địch (`bRequireMerchantPresent=1`). Ban đêm shop đóng cửa thì
  không mua được.
- Bỏ qua: gold, item của quest.

## Giá
`giá trị item × hệ số barter theo Speech × fPriceMult × số lượng`. Hệ số barter giống vanilla (`fBarterMax` ở Speech 0,
`fBarterMin` ở Speech 100), đọc GMST nên mod chỉnh barter (kể cả GMSTTweaks) cũng tác động.
**Chưa tính perk** (Haggling, Allure...) và đồ enchant/temper riêng trên món trưng, nên giá có thể cao hơn trong menu
một chút.

## Cài
Copy `SKSE/Plugins/ShopDisplays.dll` và `SKSE/Plugins/ShopDisplays.ini` vào `Data/`. Thêm/gỡ giữa save được: mod
chỉ đổi chủ của món bạn đã mua (thành bạn), không lưu gì khác.

## Cần test in-game
Bật `bVerboseLog=1`. Log ở `Documents/My Games/Skyrim Special Edition/SKSE/ShopDisplays.log`.
- [ ] Log có 10 dòng `Hooked ...::Activate / GetActivateText`.
- [ ] Warmaiden's (Whiterun): nhìn kiếm treo tường → chữ `Buy (N gold)`. Bấm E → hộp hỏi → Buy → gold giảm,
      kiếm vào túi, **không** có bounty, Adrianne/Ulfberth không phản ứng.
- [ ] Bấm Cancel → không mất gì, món đồ vẫn ở đó.
- [ ] Bannered Mare: bình mead/đồ ăn trên quầy → mua được, tiền vào Hulda (bán lại cho Hulda thấy gold vendor tăng).
- [ ] Belethor's: đồ trên kệ → mua được. Đồ trong phòng ngủ trên lầu → xem có mua được không (ghi lại, có thể không
      mong muốn).
- [ ] Nhà dân (vd. nhà Carlotta): đồ vẫn là `Steal` như vanilla.
- [ ] Ban đêm chủ shop đi ngủ/rời shop → đồ trưng trở lại `Steal`.
- [ ] Không đủ gold → thông báo, không nhặt.
- [ ] Sách trên kệ cửa hàng → mua xong mở sách đọc được, `Take` không tính trộm.
- [ ] Stack (vd. 10 mũi tên trên bàn) → giá × số lượng, nhận đủ số lượng.
- [ ] So giá với giá trong menu mua của vendor (Speech thấp/cao) → ghi lại chênh lệch.
- [ ] Dòng chữ khi nhìn vào đồ: có còn màu đỏ "trộm" không (vanilla tô đỏ, mod chỉ đổi chữ).

Gặp lỗi thì gửi lại file log + tên cửa hàng/món đồ.

## Lịch sử
- 0.1.0: bản đầu.
