# ShahveeVoice: kịch bản thoại (bản nháp 1, phần vợ + Windhelm)

Voice expansion cho **Shahvee** (base `0001411A`, VoiceType `FemaleArgonian`), giọng gen bằng xVASynth v3.
File này để duyệt nội dung. Sau khi chốt, thoại chuyển sang `dialogue.json` để script tạo ESP + CSV cho xVASynth.

Tính cách (theo UESP): lạc quan, chọn vui vẻ dù sống khổ ở Argonian Assemblage, từng làm trộm, làm việc chăm chỉ
("Good honest work staves off the cold"). Giọng văn: câu ngắn, ấm, hơi hài, không than thở.

Ký hiệu điều kiện:
- `WH` = đang ở Windhelm (GetInCurrentLoc WindhelmLocation)
- `SP` = đã cưới player (GetRelationshipRank player >= 4 + PlayerMarriedFaction)
- `HOME` = ở nhà của player
- `KIDS` = player có con nuôi (Hearthfire, BYOHRelationshipAdoption)
- `AMU` = đã trả bùa Zenithar (quest FavorShahvee hoàn thành)

## 1. Lời chào (Hello, NPC tự nói khi player đi ngang)

| # | Điều kiện | Thoại |
|---|---|---|
| H1 | WH, không SP | Cold day. Good thing I have work to keep me warm. |
| H2 | WH, không SP | The docks are loud today. I like it. Means ships, means coin. |
| H3 | WH, AMU | You again! My amulet hasn't left my neck since you brought it back. |
| H4 | SP, HOME | You're home! Sit, sit. Tell me everything. |
| H5 | SP, HOME | I found a spot by the fire that's perfect for an Argonian. Don't take it. |
| H6 | SP, không HOME | Wherever you go, I'm glad it's back to me. |
| H7 | SP, trời mưa | Rain! Finally, weather that agrees with me. |

## 2. Thoại chọn (player topic)

### 2a. "Tell me about Black Marsh." (SP hoặc AMU)
- S1: Warm. Wet. Everything wants to eat you, and everything is beautiful.
- S2: I left when I was young. Some days I miss the Hist. Most days I'm too busy to.
- S3 (nếu SP): Maybe one day we'll go together. You'd hate the mud. I'd love watching you hate it.

### 2b. "How do you stay so cheerful in Windhelm?" (WH)
- S1: The Nords don't want us inside the walls. Fine. The docks have the best view anyway.
- S2: Being angry is heavy. I carry enough hides all day, I don't need to carry that too.

### 2c. "You mentioned you used to be a thief." (AMU)
- S1: Used to be. Past tense. A very proud past tense.
- S2: I learned that anything you take, someone takes back. Better to make things than take them.
- S3: Still, if you ever lose a key... I might know a trick or two.

### 2d. "How is life with me?" (SP)
- S1: Warmer than the Assemblage. Quieter too. I don't miss the smell of fish. Much.
- S2: You leave, you come back with stories. I have never been so well entertained.

## 3. Phần Hearthfire bị thiếu (KIDS + SP)

Vanilla thiếu thoại về con khi vợ là Shahvee (UESP). Phần này thêm lời nói, không sửa quest Hearthfire.

- K1 (Hello, HOME): The children were good today. Mostly. One of them tried to eat a mudcrab.
- K2 (Hello, HOME): I told them stories about the Hist. Now they want to climb every tree.
- K3 (topic "How are the children?"): Growing, laughing, and getting into everything. Just as it should be.

## 4. Thoại vặt (Idle, NPC tự nói một mình)

- I1 (WH): Another hide, another septim.
- I2 (WH): Cold hands, warm heart. That's what they say, isn't it?
- I3 (SP, HOME): Hmm, hm-hm... (ngân nga)
- I4 (SP, HOME): This house needs more plants. Wet ones.

## Ghi chú cho bản sau
- Follower: có, làm ở giai đoạn 1 (xem PLAN.md).
- Mỗi dòng ≤ ~12 từ để xVASynth đọc tự nhiên; câu dài thì tách thành 2 INFO.
- Câu ngân nga (I3) xVASynth đọc không tốt: có thể bỏ hoặc thu riêng.
