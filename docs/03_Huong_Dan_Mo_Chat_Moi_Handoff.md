# Hướng Dẫn Bàn Giao Sang Chat Mới (New Chat Handoff Guide)

Tệp này dùng để bạn mở **một cuộc hội thoại (chat) hoàn toàn mới** mà AI vẫn nắm trọn 100% bối cảnh, môi trường máy tính, kiến trúc sạch và bắt tay ngay vào **Giai đoạn 1 (Mốc 1)** không cần giải thích lại từ đầu.

---

## 1. Thông Số Môi Trường Đã Xác Thực Trên Máy Này

- **Hệ điều hành & Shell:** Windows (`PowerShell 5.1` — **KHÔNG dùng `&&` hay `||`**, luôn dùng `;` và kiểm tra `$LASTEXITCODE`).
- **Thư mục dự án sạch hiện tại:** `C:\PTV_Remastered_v2`
- **Thư mục game & source PTV gốc (TUYỆT ĐỐI CHỈ ĐỌC — KHÔNG SỬA BẤT KỲ FILE NÀO):** `C:\PTV Source\PTV`
  - Tài liệu hệ thống PTV gốc: `C:\PTV Source\PTV\docs\README.md`
  - Client gốc (chứa `.smd/.smb/.inx/.bmp/.tga/.wav`): `C:\PTV Source\PTV\Client PTV\PTV`
  - Mã nguồn C++ gốc: `C:\PTV Source\PTV\SourceCode`
- **Client game gốc đang chạy trong mỗi phiên làm việc:** **`Priston Tale Vietnam` (`game.exe`)** — luôn sử dụng để đối chiếu trực quan và xác nhận thành quả 1:1.
- **Phân luồng AI Agent (Mô hình 2-AI):** Google Antigravity → `docs/AI_Agents/Gemini_Agent.md`, ChatGPT → `docs/AI_Agents/GPT_Agent.md` *(kiêm nhiệm Kiểm toán Mã Sạch)*.
- **Thư mục tham khảo v1 cũ (chỉ xem lịch sử nếu cần, không phụ thuộc):** `C:\PTV_Remastered`
- **Công cụ đã cài sẵn & đường dẫn thật:**
  - **Unity 6:** `C:\Program Files\Unity\Hub\Editor\6000.0.85f2\Editor\Unity.exe`
  - **.NET SDK:** `.NET 9` (`dotnet`)
  - **C++ Compiler:** MSVC v145 x64 (`tools/AssetConverter/build.bat`)
  - **Asset & Data Pipeline:** `.NET 9` Console CLI (`tools/PtvAssetPipeline`, dùng chung `PtvCoordMath` & `Microsoft.Data.Sqlite`; thay cho Python WindowsApps do AppExecutionAlias bị sandbox chặn)

---

## 2. Các Quy Tắc Bắt Buộc Luôn Áp Dụng

1. **Chế độ Windows-First:** Chưa build Android `.apk` / `.aab` ở Mốc 1–3; chỉ hoàn thiện bản Windows 1:1 trước rồi mới mở build Mobile ở Mốc 4.
2. **Bảo vệ tuyệt đối kho gốc:** Không bao giờ ghi/sửa/xóa bất kỳ tệp nào trong `C:\PTV Source\PTV`.
3. **Giữ sạch tuyệt đối 6 Luật Sắt v2** (xem `README.md` & `docs/01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md`):
   - Online-Authoritative Only (KHÔNG Offline Mock).
   - Data-Driven từ dữ liệu PTV gốc (KHÔNG hardcode 40 item mẫu).
   - True Streaming Map via Addressables/VFS `PTV3` (KHÔNG bake map vào Scene, 0 trùng lặp `2×`, 0 PNG mồ côi).
   - UI Prefab-First + MVVM (KHÔNG file UI >400 dòng, 1 `UiWindowManager` duy nhất).
   - DB quan hệ thật (`SQLite` dev / `PostgreSQL` prod sau `IPtvRepository`, KHÔNG `Dictionary` giả DB).
   - Kiểm thử tự động PASS 100% + để người dùng trực tiếp playtest nghiệm thu 1:1 trước khi qua Mốc mới.

---

## 3. Mẫu Lệnh Copy-Paste Để Mở Chat Mới

Bạn chỉ cần mở **Chat mới** và dán nguyên đoạn sau:

```text
Hãy tiếp tục dự án PTV Remastered v2 tại C:\PTV_Remastered_v2.
Trước khi làm bất cứ việc gì, hãy đọc đầy đủ 4 tài liệu trong C:\PTV_Remastered_v2\docs\:
1. docs/README.md
2. docs/00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md
3. docs/01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md
4. docs/02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md
5. docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md
6. docs/04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md

Sau khi đọc xong, hãy tóm tắt ngắn gọn tình trạng hiện tại của 3 Lõi Sạch và bắt đầu lập kế hoạch chi tiết để triển khai Giai đoạn 1 (Mốc 1 — Vertical Slice 1) theo đúng 6 Luật Sắt Kiến Trúc.
```
