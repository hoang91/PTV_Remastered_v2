# Chân Lý Vận Hành & Nguyên Tắc Tái Cấu Trúc Toàn Diện — PTV Remastered v2

> **Trạng thái:** **CHÂN LÝ HOẠT ĐỘNG BẮT BUỘC (OPERATING TRUTH)** — Mọi phiên làm việc, mọi Agent/Subagent và mọi Chặng phát triển của `PTV_Remastered_v2` đều phải đọc và tuân thủ tuyệt đối tài liệu này trước khi thiết kế mã nguồn, cơ sở dữ liệu hay dữ liệu game.

---

## 1. Mục Tiêu Đa Nền Tảng (Cross-Platform First-Class Architecture)

`PTV_Remastered_v2` hướng tới vận hành trên **4 nền tảng chung 1 Server & 1 bộ dữ liệu chuẩn**:
1. **Windows (PC)** — triển khai & nghiệm thu 1:1 đầu tiên (*Windows-First*).
2. **Android** — cùng lõi Logic/ViewModel, dùng Adaptive Mobile Skin.
3. **iOS** — cùng lõi Logic/ViewModel, dùng Adaptive Mobile Skin.
4. **Website (WebGL / Browser)** — chuẩn bị kiến trúc sạch ngay từ đầu để mở rộng không phải đập đi viết lại:
   - Tầng mạng phía Client luôn đặt sau interface trừu tượng (`IPtvTransport`): bản PC/Mobile dùng `TCP/TLS 1.3`, bản Website sẵn sàng cắm `WebSocket (WSS)` mà không thay đổi Protocol, Gameplay hay UI.
   - Không dùng thư viện/API chỉ chạy trên Windows ở tầng Shared/Client Logic; dữ liệu & tài nguyên nạp động gọn nhẹ (Streaming) thay vì nhồi gói lớn.

---

## 2. Nguyên Tắc Sử Dụng Nguồn Chân Lý (`C:\PTV Source\PTV`)

`C:\PTV Source\PTV` là **Nguồn Chân Lý Tham Khảo (Read-Only Reference Truth)** về trải nghiệm, bố cục bản đồ, vị trí NPC/cổng, đồ họa, hoạt ảnh và quy tắc gameplay Priston Tale Vietnam — **TUYỆT ĐỐI KHÔNG phải khuôn mẫu để copy nguyên xi nợ kỹ thuật 20 năm tuổi**:

1. **Tái cấu trúc toàn bộ mã nguồn sạch nhất có thể:**
   - Thiết kế mô-đun, tách rạch ròi Core / Data / Persistence / WorldAuth / Client Gameplay / MVVM UI.
   - Không mang theo struct C++ nhị phân legacy, biến toàn cục, địa chỉ nhớ cứng, hay logic trùng lặp từ codebase cũ.
2. **Đọc Database cũ để hiểu — Xây dựng Database mới sạch làm đích đến:**
   - Ở mỗi chặng phát triển, **bắt buộc đọc Database gốc** (`DB/GameDB.sql`, `DB/SkillDBNew.sql`, `UserDB`, v.v.) để không bỏ sót dữ liệu/hành vi thật của game gốc.
   - **Đích đến (Goal) là thiết kế và xây dựng Database mới hoàn toàn sạch**:
     - Loại bỏ toàn bộ bảng/cột rác, cột không còn giá trị/ý nghĩa lịch sử (`ID2`, cờ ASM cũ, trường dư thừa, bảng chết).
     - Chuẩn hóa khóa chính, khóa ngoại, ràng buộc toàn vẹn, đặt tên rõ ràng nhất quán, hỗ trợ sạch cả `SQLite` (dev) và `PostgreSQL` (production) sau cùng 1 lớp `IPtvRepository`.
3. **Tái cấu trúc toàn bộ hệ thống ID (Clean Canonical ID Registry):**
   - Thiết kế lại từ đầu hệ thống **ID mới sạch, liên tục, có quy luật rõ ràng** cho toàn bộ thực thể trong game:
     - **Map ID** (ví dụ: không giữ thứ tự lộn xộn 0..66 của bản gốc).
     - **NPC ID**
     - **Item ID**
     - **Character / Class ID**
     - **Skill ID**
     - **Element ID** (đủ 7 hệ chuẩn mới: Physical, Poison, Fire, Lightning, Ice, Wind, Soul — không giữ tên/vị trí legacy `Organic`).
   - **Tách biệt ánh xạ Legacy:** Mọi bảng đối chiếu `legacy_source_id -> v2_canonical_id` **CHỈ nằm ở tầng Importer/Migration (`tools/PtvAssetPipeline/`)** để đọc dữ liệu từ `C:\PTV Source\PTV`; Database và mã nguồn runtime của `PTV_Remastered_v2` **CHỈ làm việc với hệ ID mới sạch**.

---

## 3. Khóa Phạm Vi Chặng Mở Đầu (Chặng 1A — Đã Chốt Chính Thức)

> **Quyết định chốt phạm vi (Lựa chọn A — Depth-First cực sắc):** Chặng 1A tập trung hoàn thiện **100% đường ống cốt lõi từ mở game vào thế giới** trên **3 bản đồ cơ bản + toàn bộ NPC bám sát thực tế** với **Database mới sạch & Hệ ID mới sạch**. Các cụm HUD sâu hơn (`C/V/S`, Inventory `12×6`, Skill `SkillDBNew`, Chat 6 kênh, Settings 4 tab) được tách sạch sang **Chặng 1B** sau khi người dùng trực tiếp chạy nghiệm thu PASS Chặng 1A.

1. **Luồng Người Chơi Đầu Cuối (End-to-End Flow):**
   - Mở game → Đăng nhập (DB mới sạch, PBKDF2-SHA256) → Tạo / Chọn nhân vật 3D → Tiến vào thế giới game (Online-Authoritative Only).
2. **Chỉ Nạp 3 Bản Đồ Cơ Bản (Hệ Map ID Mới Sạch v2 — True On-Demand Streaming):**
   - **`Map ID = 0` — GM Room:** Dùng địa hình gốc **`Chess Room`** (`Field\room\office.smd`, legacy `MAPID_ChessRoom = 16`).
   - **`Map ID = 1` — Ricarten Town:** Địa hình gốc `Field\Ricarten\village-2.smd` (legacy `MAPID_RicartenTown = 3`).
   - **`Map ID = 2` — Pillai Town:** Địa hình gốc `Field\forever-fall\pilai.smd` (legacy `MAPID_PillaiTown = 21`).
   - Hỗ trợ chuyển nhanh giữa 3 bản đồ (`0 ↔ 1 ↔ 2`) để kiểm thử Streaming nạp/hủy map động (`Unload(true)` map cũ, `0×` nhân đôi tài nguyên).
3. **Hệ Thống NPC Trên 3 Bản Đồ:**
   - **Tại Map `ID = 1` (Ricarten) và Map `ID = 2` (Pillai):** Toàn bộ NPC được trích xuất từ dữ liệu thật (`GameDB.MapNPC` + `NPCList`) và đặt **bám sát vị trí & góc xoay thực tế** của client game gốc; **chưa cần hiển thị giao diện tương tác khi click vào từng NPC**.
   - **Tại Map `ID = 0` (GM Room — Chess Room):**
     - Toàn bộ NPC đã có của **Ricarten (`ID = 1`)** được xếp **liền kề nhau ở góc trái (West)**.
     - Toàn bộ NPC đã có của **Pillai (`ID = 2`)** được xếp **liền kề nhau ở góc trên (North)**.
   - Toàn bộ bảng Map, NPC Definition và Map-NPC Placement được lưu trong **Database mới sạch** sử dụng hoàn toàn **hệ ID mới của v2**.

---

## 4. Quy Trình Phản Biện Đa AI & Tham Chiếu Trực Tiếp Client Gốc (`game.exe`)

- **Phân luồng hướng dẫn riêng theo Model AI (Mô hình 2-AI):**
  - Google Antigravity → [docs/AI_Agents/Gemini_Agent.md](AI_Agents/Gemini_Agent.md) *(Agent AI chính — phát triển & code chính)*.
  - ChatGPT → [docs/AI_Agents/GPT_Agent.md](AI_Agents/GPT_Agent.md) *(Kiến trúc sư Hệ thống, Phản biện Độc lập & Kiểm toán Mã Sạch — kế thừa toàn bộ vai trò kiểm toán sạch trước đây của Claude)*.
- **Cơ chế phá bế tắc:** Nếu sau **2 vòng phản biện liên tiếp** trên cùng một mục mà không có bằng chứng kỹ thuật mới, tổng hợp ngắn gọn 2 phương án để **Người dùng quyết định cuối cùng**.
- **Bộ nhớ sống bắt buộc cập nhật:** [docs/STATE.md](STATE.md) (trạng thái & chỉ mục thay đổi từng đợt code), [docs/Skills.md](Skills.md) (kỹ năng & workflow), [docs/brain.md](brain.md) (quyết định kiến trúc & bẫy kỹ thuật).
- **Hộp thư phản biện độc quyền cho ChatGPT:** [docs/chatgpt_reviews/](chatgpt_reviews/README.md) (kèm prompt chuẩn tại [PROMPT_CHATGPT_REVIEWER.md](chatgpt_reviews/PROMPT_CHATGPT_REVIEWER.md)). ChatGPT chỉ đọc toàn dự án và chỉ xuất file `.md` vào thư mục này.
- **Vòng lặp đồng thuận 100% trước khi bàn giao:** Sau mỗi đợt code, Google Antigravity lập chỉ mục rõ ràng (đang xử lý giai đoạn nào, gồm thành phần nào, thay đổi những gì) trong [docs/STATE.md](STATE.md) → ChatGPT đọc và phản biện → Hai bên liên tục tranh biện/hoàn thiện cho tới khi đạt **đồng thuận 100% (`CONSENSUS_100%`)** → Bước cuối cùng: người dùng trực tiếp nghiệm thu và phản hồi.
- **Chuẩn tham chiếu sống (`Priston Tale Vietnam` — `game.exe`):** Trong mỗi phiên làm việc **luôn có sẵn 1 client game gốc tên `Priston Tale Vietnam` đang chạy (`game.exe`)**. Mọi Agent phải luôn sử dụng client này như phương thức tham chiếu trực quan và xác nhận thành quả 1:1 (vị trí & hướng NPC, tỷ lệ địa hình, chiều cao sàn, cảm giác di chuyển/camera, bố cục UI).
