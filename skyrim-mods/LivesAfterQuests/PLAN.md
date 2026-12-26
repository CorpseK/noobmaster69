# Kế hoạch: người muốn đi phiêu lưu

Nhóm này không biến mất. Họ đang sống bình thường và có thoại muốn đi đây đó, nên mod chỉ mở câu rủ đi khi đủ điều kiện.
Cho nghỉ thì họ về lại lịch sinh hoạt cũ. Mọi điều kiện dưới đây đọc được bằng quest stage, global hoặc relationship rank có sẵn.

## Đã chốt
| NPC | base / ref | Giọng | Điều kiện mở câu rủ |
|---|---|---|---|
| Erdi | 013271 / 0198C7 | FemaleYoungEager | Thane of Haafingar: Favor252 (0A2C9B) stage 25 |
| Aduri Sarethi | 019BFF / 019E12 | FemaleYoungEager | A Return To Your Roots: NN01 (0C9BA0) stage 200. Phương án sớm hơn: Smooth Jazbay (0E3308) stage 200 |
| Gemma Uriel | 014040 / 01B08A | FemaleShrill | Đã bán củi cho Ganna (01365D): relationship rank của Ganna với player >= 1 |
| Endarie | 01326F / 0198AD | FemaleElfHaughty | Đã đầu tư vào Radiant Raiment: global PerkInvestorSolitudeTailor (0AC96B) = 0, và SolitudeFreeform02 (0C7D1C) stage 200 |
| Angi | 0CAB2F / 0CAB2E | FemaleNord | dunArcherQST (0CAB3C) stage 12 (kể chuyện gia đình) và stage 100 (học xong, tặng cung) |

## Đề xuất thêm, chờ chọn
| NPC | base | Giọng | Điều kiện gợi ý |
|---|---|---|---|
| Fastred | 0136BF | FemaleYoungEager | The Book of Love: t02 (0211D5) stage 200, chỉ khi cô ấy còn ở Ivarstead |
| Narri | 013654 | FemaleNord | Thane of Falkreath: Favor258 (0A34DE) stage 25 |
| Lynly Star-Sung | 0136BC | FemaleNord | FreeformRiften02 (053306) stage 200, theo hướng giúp Lynly |
| Wujeeta | 013382 | FemaleArgonian | FreeformRiften12 stage 200 (chữa cho cô ấy) |

## Việc kỹ thuật
- Giọng có sẵn thoại follower trong bản gốc: chỉ FemaleYoungEager. Các giọng còn lại cần RDO.
- Các NPC này có level cố định 4 đến 10, nên cần tăng chỉ số theo player khi họ đi cùng.
- Câu trả lời khi nhận lời: ưu tiên dùng lại câu thoại thật của chính họ.
- Đã dò thoại Skyrim.esm. Chưa dò Dawnguard, Hearthfire, Dragonborn.
