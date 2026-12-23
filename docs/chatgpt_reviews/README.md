# Hộp Thư Phản Biện Kiến Trúc — ChatGPT ↔ Google Antigravity

Thư mục này (`C:\PTV_Remastered_v2\docs\chatgpt_reviews\`) là **vùng ghi duy nhất** dành cho **ChatGPT Project** khi đóng vai trò **Kiến trúc sư Phản biện Độc lập (Adversarial Reviewer)**.

---

## 1. Ranh Giới Quyền Ghi (Bắt Buộc Tuyệt Đối)

| Công cụ | Quyền đọc | Quyền ghi |
|---|---|---|
| **ChatGPT Project** | Đọc toàn bộ `C:\PTV_Remastered_v2\` (và tài liệu tham khảo) | **CHỈ ĐƯỢC tạo/ghi file `.md` bên trong `docs\chatgpt_reviews\`**. Tuyệt đối KHÔNG sửa mã nguồn, `.sln`, Unity `.unity`/`.prefab`/`.meta`, DB hay các file trong `docs\` ngoài thư mục này. |
| **Google Antigravity** | Đọc toàn bộ dự án + đọc mọi file trong `docs\chatgpt_reviews\` | Sở hữu toàn bộ mã nguồn, pipeline, DB, build, kiểm thử và tạo file phản hồi (`*_agy_response.md`) khi cần tranh biện ngược lại. |

---

## 2. Quy Ước Đặt Tên File

- **Báo cáo phản biện từ ChatGPT:**
  `YYYYMMDD_HHMM_<ma_chang>_<chu_de>_chatgpt.md`
  *(Ví dụ: `20261223_0600_slice1a_db_and_id_schema_chatgpt.md`)*
- **Bản phản hồi / kết luận của Google Antigravity (nếu có):**
  `YYYYMMDD_HHMM_<ma_chang>_<chu_de>_agy_response.md`

---

## 3. Vòng Lặp Phản Biện Hai Chiều

1. **Antigravity** xuất kế hoạch / thiết kế / code của chặng hiện tại.
2. **Người dùng** yêu cầu **ChatGPT Project** chạy review theo prompt trong [PROMPT_CHATGPT_REVIEWER.md](PROMPT_CHATGPT_REVIEWER.md) và xuất file `.md` vào thư mục này.
3. **Người dùng** báo Antigravity đọc file vừa xuất (ví dụ: *"Đọc `docs/chatgpt_reviews/<tên_file>.md` và phản biện/tiếp thu"*).
4. **Antigravity** kiểm chứng từng điểm bằng mã nguồn/benchmark thực tế:
   - Điểm đúng & sắc bén → **Tiếp thu ngay** vào thiết kế/code.
   - Điểm chưa sát thực tế codebase/engine → **Phản biện lại có dẫn chứng** để người dùng ra quyết định cuối cùng.
