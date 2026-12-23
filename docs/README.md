# Thư Mục Tài Liệu Kỹ Thuật — PTV Remastered v2

Thư mục này chứa toàn bộ **Nguồn Chân Lý**, **Bộ Nhớ Sống (`STATE.md`, `Skills.md`, `brain.md`)**, **Phân Luồng AI (`AI_Agents/`)**, **Hộp Thư Phản Biện (`chatgpt_reviews/`)** và đặc tả kỹ thuật của **3 Lõi Sạch** để mọi phiên làm việc và mọi Model AI (Google Antigravity, ChatGPT) tiếp nhận 100% ngữ cảnh ngay lập tức.

---

## 1. Phân Luồng Vai Trò AI (`docs/AI_Agents/`)

| Model AI | Tài liệu hướng dẫn riêng | Vai trò hiện tại |
|---|---|---|
| **Google Antigravity** | [AI_Agents/Gemini_Agent.md](AI_Agents/Gemini_Agent.md) | Agent AI chính: code, build, kiểm thử, cập nhật chỉ mục [STATE.md](STATE.md), phản biện tới `CONSENSUS_100%`. |
| **ChatGPT** | [AI_Agents/GPT_Agent.md](AI_Agents/GPT_Agent.md) | Kiến trúc sư hệ thống, Phản biện độc lập & Kiểm toán mã sạch: chỉ đọc toàn dự án, **chỉ xuất `.md` vào [chatgpt_reviews/](chatgpt_reviews/README.md)**. |

---

## 2. Bộ Nhớ Sống Của Dự Án (`docs/`)

| Tài liệu | Mục đích |
|---|---|
| [STATE.md](STATE.md) | **Trạng thái hiện tại & Chỉ mục bàn giao:** đang xử lý giai đoạn nào, thành phần nào, thay đổi những gì, bằng chứng test, và bảng theo dõi đồng thuận AI (`AGY ↔ GPT`). |
| [Skills.md](Skills.md) | **Danh mục kỹ năng & quy trình:** toàn bộ kỹ năng, công cụ, bất biến kỹ thuật đã sử dụng và phát triển qua thời gian. |
| [brain.md](brain.md) | **Bộ nhớ kiến trúc (ADR & Watchlist):** ghi lại lý do mọi quyết định thiết kế, bài học từ v1 → v2 và danh sách bẫy kỹ thuật cần tránh. |

---

## 3. Nguồn Chân Lý & Đặc Tả Nền Tảng (Thứ Tự Đọc Bắt Buộc)

| STT | Tài liệu | Mục đích |
|---|---|---|
| **00** | [00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md](00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1.md) | Lý do khởi tạo v2, cấu trúc thư mục sạch, ranh giới Plugin Core↔Gameplay và lộ trình 4 Mốc 1:1. |
| **01** | [01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md](01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat.md) | Đặc tả chi tiết **3 Lõi Sạch** (`AssetConverter` C++20, `.NET 9` High-CCU Network/AOI, `PTV3` VFS + Launcher), các bất biến toán học/đồ họa PTV gốc (`25 PT = 1m`, `D3DCULL_CW`, `ZWrite`, `'A8'/'G8'`) và 6 sai lầm v1 tuyệt đối không lặp lại. |
| **02** | [02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md](02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md) | Đặc tả Giai đoạn 1 (Mốc 1) & checklist nghiệm thu 1:1. |
| **03** | [03_Huong_Dan_Mo_Chat_Moi_Handoff.md](03_Huong_Dan_Mo_Chat_Moi_Handoff.md) | Sổ tay bàn giao sang chat mới: thông số máy/công cụ, quy tắc Windows-First / Read-Only / PowerShell 5.1 và mẫu prompt mở phiên. |
| **04** | [04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md](04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md) | **Chân lý vận hành bắt buộc:** mục tiêu 4 nền tảng (`Windows / Android / iOS / Website`), nguyên tắc đọc DB cũ để xây **DB mới sạch** (bỏ cột rác), **tái cấu trúc toàn bộ hệ ID mới sạch**, khóa phạm vi **Chặng 1A** (3 map `0: GM Room [Chess Room]`, `1: Ricarten`, `2: Pillai` + toàn bộ NPC), và chuẩn tham chiếu client sống **`Priston Tale Vietnam` (`game.exe`)**. |
| **Review** | [chatgpt_reviews/README.md](chatgpt_reviews/README.md) | Hộp thư xuất báo cáo phản biện `.md` độc quyền cho **ChatGPT Project** (kèm [PROMPT_CHATGPT_REVIEWER.md](chatgpt_reviews/PROMPT_CHATGPT_REVIEWER.md)) để phối hợp phản biện hai chiều đến đồng thuận 100%. |
