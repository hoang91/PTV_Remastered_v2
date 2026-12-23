# PTV Remastered v2 — Kiến Trúc Sạch & Chuẩn 1:1 Priston Tale

> **Mục tiêu duy nhất:** Tái xây dựng **Priston Tale Vietnam** đa nền tảng (**Windows, Android, iOS, Website/WebGL — chung 1 Server & 1 bộ dữ liệu chuẩn**) chịu tải **hàng ngàn CCU**, khởi tạo hoàn toàn sạch từ **3 Lõi Đã Kiểm Chứng** — **KHÔNG mang theo rác tài nguyên, KHÔNG mã nguồn UI chồng chéo, KHÔNG giả lập Offline Mock, KHÔNG DB ảo, KHÔNG cột rác/ID chắp vá cũ**.

- **Thư mục dự án sạch:** `C:\PTV_Remastered_v2`
- **Nguồn chân lý tham khảo PTV gốc (tuyệt đối chỉ đọc):** `C:\PTV Source\PTV`
- **Client game gốc chạy trực tiếp trong mỗi phiên làm việc:** **`Priston Tale Vietnam` (`game.exe`)** — luôn sử dụng như phương thức tham chiếu trực quan & xác nhận thành quả 1:1.
- **Kho tham khảo lịch sử v1 (không phụ thuộc lúc chạy):** `C:\PTV_Remastered`

---

## 0. Phân Luồng Bắt Buộc Cho Các Model AI (ĐỌC NGAY ĐẦU TIÊN)

**MỌI Model AI (Google Antigravity và ChatGPT) đều BẮT BUỘC đọc và tuân thủ nghiêm ngặt:**
1. Toàn bộ **Nguồn Chân Lý** của dự án: [04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md](docs/04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md), [00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md](docs/00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md), [01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md](docs/01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md), [02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md](docs/02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md), [03_Huong_Dan_Mo_Chat_Moi_Handoff.md](docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md) và **6 Luật Sắt Kiến Trúc** ở Mục 2.
2. Bộ nhớ sống của dự án: **[STATE.md](docs/STATE.md)** (trạng thái & chỉ mục thay đổi mới nhất), **[Skills.md](docs/Skills.md)** (kỹ năng & quy trình đã tích lũy), **[brain.md](docs/brain.md)** (bộ nhớ quyết định kiến trúc & bẫy kỹ thuật).
3. **Hướng dẫn vai trò riêng theo hệ Model AI:**

| Model AI | Tài liệu bắt buộc đọc ngay | Vai trò hiện tại trong dự án |
|---|---|---|
| **Google Antigravity** *(Gemini)* | [docs/AI_Agents/Gemini_Agent.md](docs/AI_Agents/Gemini_Agent.md) (`C:\PTV_Remastered_v2\docs\AI_Agents\Gemini_Agent.md`) | **Agent AI chính:** Phát triển & lập trình chính, build, kiểm thử, lập chỉ mục bàn giao vào `docs/STATE.md`, tranh biện với ChatGPT đến khi đạt **đồng thuận 100%**. |
| **ChatGPT** *(OpenAI)* | [docs/AI_Agents/GPT_Agent.md](docs/AI_Agents/GPT_Agent.md) (`C:\PTV_Remastered_v2\docs\AI_Agents\GPT_Agent.md`) | **Kiến trúc sư Hệ thống, Phản biện Độc lập & Kiểm toán Mã Sạch:** Đọc toàn dự án, soi lỗi tư duy/rủi ro/clean-code/SQL hygiene, **CHỈ xuất file `.md` vào `docs/chatgpt_reviews/`** kèm Prompt Handoff để phối hợp với Antigravity đạt **đồng thuận 100%**. |

> **Quy trình chốt kết quả bắt buộc:** `Google Antigravity code + cập nhật chỉ mục STATE.md` → `ChatGPT phản biện vào docs/chatgpt_reviews/` → `Hai bên liên tục phản biện & hoàn thiện đến khi đạt đồng thuận 100% (CONSENSUS_100%)` → **`Người dùng nghiệm thu trực tiếp đối chiếu với client Priston Tale Vietnam (game.exe)`**.

---

## 1. Ba Lõi Sạch Được Kế Thừa & Kiểm Chứng (Foundation)

| Lõi | Đường dẫn trong `v2` | Vai trò & Trạng thái |
|---|---|---|
| **Lõi 1 — Asset Converter (C++20 x64)** | [tools/AssetConverter](tools/AssetConverter) | Giải mã nhị phân gốc `.smd/.smb/.inx/.bmp('A8')/.tga('G8')` → `.glb` (chuẩn `D3DCULL_CW` + `ZWrite`, `70/70` map, `2.506/2.506` `.inx`). |
| **Lõi 2 — Network & Spatial AOI Engine (.NET 9)** | [server_dotnet](server_dotnet) | `PTV.Core.Shared` + `PTV.Core.Zone` (`20 Hz`, `O(1)` `SpatialHashGrid`, Max-Heap Crowd Throttling + Hysteresis, Anti-Cheat, module hook `IZoneGameplayModule`) + `PTV.Core.Gateway` (Async TCP + TLS 1.3 + Per-IP Sliding-Window Rate Limit + TokenBucket + Mobile Session Resume + Replay Guard) + `PTV.Core.LoadBot` (**3.000 CCU**). |
| **Lõi 3 — VFS `PTV3` AES-256 & Auto-Updater (.NET 9)** | [PTV.Core.VfsPacker](server_dotnet/src/PTV.Core.VfsPacker), [PTV.Core.Launcher](server_dotnet/src/PTV.Core.Launcher) | Đóng gói mã hóa AES-256-CBC + HMAC-SHA256 + Signed Manifest chống downgrade/crawl (`>= 7,5 bits/B`, `0` chữ ký ripper) và PC Differential Patcher. |

---

## 2. Sáu Luật Sắt Kiến Trúc (Iron Rules — Chống Tái Phát Nợ Kỹ Thuật)

1. **Một Nguồn Sự Thật Duy Nhất (Online-Authoritative Only):** Cấm viết chế độ Offline Mock song song logic Server. Mọi bài test/playtest đều chạy kết nối thẳng tới Local Server + DB quan hệ thật (SQLite/PostgreSQL).
2. **100% Data-Driven Từ Kho Gốc PTV → DB & ID Mới Sạch:** Cấm hardcode 40–50 item/quái/NPC mẫu trong code C#. Đọc DB/Source gốc để trích xuất dữ liệu thật, nhưng **xây dựng Database mới sạch (bỏ cột rác)** và **hệ thống ID mới sạch** cho toàn bộ Map, NPC, Item, Class, Skill, Element (bảng ánh xạ `legacy_id -> v2_id` chỉ nằm ở Importer).
3. **Không Nhân Đôi Tài Nguyên (`0x` Duplicate, `0` File Mồ Côi):** Cấm bake nhiều map vào 1 Scene đơn lẻ. Scene khởi động (`Bootstrap.unity`) luôn nhẹ; bản đồ/nhân vật/NPC nạp động theo yêu cầu qua Addressables + VFS `PTV3`. Chỉ duy trì **1 Pipeline Cook Asset duy nhất** có manifest kiểm soát `0` file rác.
4. **UI Prefab-First + Tách Lớp MVVM (Cấm File Monolith >400 Dòng):** Không dựng giao diện bằng hàng nghìn dòng `new GameObject` tọa độ cứng. Mỗi màn hình/cửa sổ là 1 Prefab riêng dưới 1 `UiWindowManager` duy nhất — **mỗi tính năng đúng 1 cửa sổ**, dùng chung ViewModel giữa PC, Mobile và Web Skin.
5. **Cơ Sở Dữ Liệu Quan Hệ Thật & Sạch Từ Ngày Đầu:** Không dùng `Dictionary<>` trong RAM giả làm PostgreSQL/Redis; loại bỏ triệt để cột vô nghĩa từ DB cũ.
6. **Chiều Sâu Trước, Chiều Rộng Sau (Vertical Slice 1:1 Gate):** Không chuyển sang chặng/mốc tiếp theo cho tới khi chặng hiện tại đạt **100% kiểm thử tự động + đồng thuận 100% giữa các AI + người dùng trực tiếp chơi thử đối chiếu 1:1 với `Priston Tale Vietnam` (`game.exe`) gốc và duyệt PASS**.

---

## 3. Thư Mục Tài Liệu Kỹ Thuật & Lộ Trình Triển Khai

Xem mục lục đầy đủ tại [docs/README.md](docs/README.md):
- **Phân luồng AI:** [Gemini_Agent.md](docs/AI_Agents/Gemini_Agent.md) | [GPT_Agent.md](docs/AI_Agents/GPT_Agent.md) | [docs/chatgpt_reviews/](docs/chatgpt_reviews/README.md)
- **Bộ nhớ sống:** [STATE.md](docs/STATE.md) | [Skills.md](docs/Skills.md) | [brain.md](docs/brain.md)
- **Kiến trúc & Chân lý:** [00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md](docs/00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md) | [01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md](docs/01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md) | [02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md](docs/02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md) | [03_Huong_Dan_Mo_Chat_Moi_Handoff.md](docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md) | [04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md](docs/04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md)

| Mốc / Chặng | Phạm vi 1:1 hoàn chỉnh | Trạng thái |
|---|---|---|
| **Mốc 0 (Foundation)** | 3 Lõi Sạch + Unity 6 skeleton trống + Kiểm định 100% (`17 C++ + 10 Core + 3.000 CCU`) | **`Hoàn tất (PASS 100%)`** |
| **Chặng 1A (Mốc 1 — Phần A)** | Open game → Đăng nhập (DB mới sạch) → Tạo/Chọn nhân vật 3D → Vào thế giới **3 Map mới (`0: GM Room [Chess Room]`, `1: Ricarten`, `2: Pillai`)** + True Streaming + Điều khiển/Camera 1:1 + **Toàn bộ NPC Ricarten & Pillai bám thực tế + Gom West/North tại Map `0`** | **`Đang triển khai (Chờ duyệt/Review vòng #1)`** |
| **Chặng 1B (Mốc 1 — Phần B)** | HUD đáy `800px` + 3 ngăn kéo `C/V/S` (7 kháng, `12×6`, `SkillDBNew` 5 Tier) + Chat 6 tab + Minimap `400×414` + Settings 4 tab | `Kế tiếp sau 1A` |
| **Mốc 2 — Chiến Đấu & Quái/Drop 1:1** | Combat 5-Layer, Direction B EXP, `SkillDBNew` v1100 thực chiến, Monster/Spawn/Drop thật (ID & DB mới sạch) | `Chưa triển khai` |
| **Mốc 3 — Kinh Tế & NPC Làng 1:1** | Giao diện tương tác NPC, Shop, Personal Shop, Warehouse, Trade, Aging, Mixing | `Chưa triển khai` |
| **Mốc 4 — Xã Hội, Endgame & Đa Nền Tảng** | Party/Raid, Quest, Clan V2, Bellatra, Bless Castle, Auto Play & Xuất bản Android / iOS / Website (WebGL) | `Chưa triển khai` |

---

## 4. Kiểm Chứng Nhanh 3 Lõi Sạch

```powershell
powershell -ExecutionPolicy Bypass -File "C:\PTV_Remastered_v2\scripts\Verify_V2_Cores.ps1"
```
