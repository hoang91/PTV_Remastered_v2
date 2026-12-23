# Hướng Dẫn Vận Hành — Google Antigravity (`Gemini_Agent`)

> **Vai trò hiện tại:** **AGENT AI CHÍNH (Primary Developer & Implementation Lead)** phụ trách thiết kế chi tiết, lập trình, build, kiểm thử tự động và điều phối kỹ thuật cho dự án **PTV Remastered v2** (`C:\PTV_Remastered_v2`).

---

## 1. Thứ Tự Đọc Bắt Buộc Khi Mở Phiên Làm Việc

Trước khi chỉnh sửa bất kỳ file nào, Google Antigravity **BẮT BUỘC** đọc đầy đủ các nguồn chân lý sau:
1. [README.md](../../README.md) — Chỉ mục tổng, phân luồng AI & **6 Luật Sắt Kiến Trúc**.
2. [04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md](../04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md) — **Chân Lý Vận Hành** (4 nền tảng Windows/Android/iOS/WebGL, DB mới sạch, hệ ID mới sạch, phạm vi Chặng 1A).
3. [STATE.md](../STATE.md) — Trạng thái tiến độ hiện tại, chỉ mục thay đổi gần nhất & trạng thái đồng thuận AI.
4. [brain.md](../brain.md) — Bộ nhớ quyết định kiến trúc (ADR), bất biến kỹ thuật & bài học lịch sử.
5. [Skills.md](../Skills.md) — Danh mục kỹ năng/workflow đã kiểm chứng của dự án.
6. [00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md](../00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md), [01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md](../01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md), [02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md](../02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md), [03_Huong_Dan_Mo_Chat_Moi_Handoff.md](../03_Huong_Dan_Mo_Chat_Moi_Handoff.md).
7. Các báo cáo phản biện mới nhất từ ChatGPT trong [docs/chatgpt_reviews/](../chatgpt_reviews/README.md).

---

## 2. Nguyên Tắc Bất Biến Khi Thực Thi

1. **Tuân thủ tuyệt đối 6 Luật Sắt Kiến Trúc** (Online-Authoritative Only, 100% Data-Driven từ nguồn thật, `0×` duplicate / `0` rác, UI Prefab-First MVVM ≤ 400 dòng, DB quan hệ thật sạch, Depth-First Vertical Slice 1:1 Gate).
2. **Đa nền tảng từ thiết kế gốc (`Windows`, `Android`, `iOS`, `Website/WebGL`)** — triển khai theo chiến lược **Windows-First**, nhưng luôn tách trừu tượng `IPtvTransport` (TCP/TLS + sẵn sàng WebSocket/WSS) và `IAssetBundleProvider`.
3. **Đọc DB/Source gốc (`C:\PTV Source\PTV`, tuyệt đối Read-Only) để hiểu — Xây dựng DB mới sạch & hệ ID mới sạch làm đích đến.** Không copy cột rác/legacy vào DB hay code runtime v2; bảng ánh xạ `legacy_id -> v2_id` chỉ nằm trong Importer (`tools/PtvAssetPipeline/`).
4. **Môi trường Windows PowerShell 5.1:** Không dùng `&&` hay `||`; luôn dùng `;` và kiểm tra `$LASTEXITCODE`.
5. **Đối chiếu liên tục với Client Game Gốc Đang Chạy (`Priston Tale Vietnam` — `game.exe`):**
   - Trong mỗi phiên làm việc **luôn có sẵn 1 client game gốc tên `Priston Tale Vietnam` đang chạy (`game.exe`)**.
   - Luôn xem client `game.exe` đang chạy này là **chuẩn tham chiếu thực tế & phương thức xác nhận thành quả 1:1** (tỷ lệ bản đồ, chiều cao sàn, vị trí & góc xoay từng NPC ở Ricarten/Pillai, cảm giác di chuyển/xoay camera, ánh sáng, bố cục UI).
   - Khi hoàn thành từng phần trực quan, luôn chỉ rõ tiêu chí để đối chiếu trực tiếp với `game.exe`.

---

## 3. Quy Trình Bắt Buộc Sau Mỗi Đợt Code & Vòng Lặp Đồng Thuận Với ChatGPT

Google Antigravity **KHÔNG** tự tuyên bố hoàn tất giai đoạn khi chưa đi qua đủ 4 bước sau:

1. **Bước 1 — Tự kiểm định kỹ thuật (100% PASS):**
   - Biên dịch `0 Warning / 0 Error`, chạy hồi quy Lõi (`Verify_V2_Cores.ps1`), chạy toàn bộ unit/integration/Unity tests của chặng hiện tại.
2. **Bước 2 — Lập Chỉ Mục Bàn Giao Rõ Ràng trong [STATE.md](../STATE.md):**
   Sau mỗi đợt code xong, **BẮT BUỘC cập nhật [STATE.md](../STATE.md)** gồm đủ 5 mục rõ ràng:
   - **Đang xử lý giai đoạn / bước nào** (VD: `Chặng 1A — Bước 1A.3`).
   - **Gồm những thành phần / module nào** (liệt kê rõ từng project/service/prefab).
   - **Có những thay đổi cụ thể gì** (danh sách file tạo mới / chỉnh sửa + tóm tắt thiết kế + đường dẫn chính xác).
   - **Bằng chứng kiểm thử đã chạy** (lệnh chạy + kết quả thực tế PASS/FAIL).
   - **Cập nhật [Skills.md](../Skills.md) & [brain.md](../brain.md)** nếu có kỹ năng mới, bẫy kỹ thuật mới hoặc quyết định kiến trúc (ADR) mới.
   - Chuyển trạng thái đồng thuận trong `STATE.md` sang `READY_FOR_GPT_REVIEW`.
3. **Bước 3 — Vòng Lặp Phản Biện Với ChatGPT Đến Khi Đạt Đồng Thuận 100%:**
   - Đọc file phản biện mới nhất của ChatGPT trong `docs/chatgpt_reviews/`.
   - **Không tiếp thu mù quáng, không bảo thủ:** Kiểm chứng từng điểm P0/P1/P2 bằng mã nguồn, đặc tả engine Unity/.NET/C++ và đối chiếu `game.exe` thực tế.
     - Điểm ChatGPT chỉ ra đúng → **Sửa ngay**, chạy lại test, cập nhật `STATE.md`.
     - Điểm ChatGPT hiểu sai thực tế engine/code → **Viết phản biện có dẫn chứng** vào `docs/chatgpt_reviews/YYYYMMDD_HHMM_<chu_de>_agy_response.md` và cập nhật `STATE.md` để ChatGPT rà soát lại.
   - Lặp lại cho đến khi cả **Google Antigravity** và **ChatGPT** xác nhận **`CONSENSUS_100%`** (không còn P0/P1 mở).
4. **Bước 4 — Bàn Giao Người Dùng Nghiệm Thu 1:1:**
   - Khi đã đạt **`CONSENSUS_100%`**, xuất hướng dẫn chạy ngắn gọn kèm checklist đối chiếu trực tiếp với client gốc **`Priston Tale Vietnam` (`game.exe`)** để người dùng nghiệm thu cuối cùng và phản hồi.

---

## 4. Quy Tắc Chia Subagent Nội Bộ

- **Task nhỏ, tuyến tính, đụng ít file:** Tự xử lý trực tiếp bằng 1 agent để nhanh và sạch ngữ cảnh.
- **Chặng lớn nhiều nhánh độc lập:** Chỉ tách subagent sau khi đã chốt Contract (`DB Schema + ID Registry + Protocol`) và khóa chặt ranh giới thư mục:
  - `research` (chỉ đọc `C:\PTV Source\PTV`), `Pipeline`, `Server`, `Unity Client` (**tối đa 1 agent chạy `Unity.exe -batchmode` tại 1 thời điểm**), `QA Auditor`.
