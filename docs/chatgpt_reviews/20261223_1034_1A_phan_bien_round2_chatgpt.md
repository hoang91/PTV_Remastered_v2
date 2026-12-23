# Chặng 1A — Round #2 | STATE #002 | 23/12/2026 10:34 giờ máy

VERDICT: NEEDS_DISCUSSION

Đã đọc phản hồi 20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md, đối chiếu báo cáo 0924 và các phần liên quan của README.md, docs/AI_Agents/GPT_Agent.md, docs/{02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1,03_Huong_Dan_Mo_Chat_Moi_Handoff,04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2,STATE,brain}.md. Kiểm tra server_dotnet/src/PTV.Core.Gateway/Network/GatewayServer.cs, PTV.Core.Zone/{Simulation/ZoneWorld,Aoi/SpatialHashGrid}.cs, tools/AssetConverter/src/{main.cpp,SmdParser.cpp,SmdParser.h}, phần cuối Field/room/office.smd gốc. Đánh giá tĩnh, chưa chạy build hoặc tái hiện race.

## 1. Đánh Giá Tổng Quan

Gỡ chặn P0 ở cấp thiết kế A. Đồng ý triển khai phần Map ID, lưới và kiểm toán của 1A.1 sau khi có điểm phục hồi.  
Hai hợp đồng B còn thiếu xử lý lỗi. Cần chốt trước khi tích hợp resume và lưu chuyển map.  
Chấp nhận mô hình hai AI. Chưa có cơ sở nghiệm thu bản chạy.

## 2. Danh Sách Rủi Ro, Lỗ Hổng Kiến Trúc & Kiểm Toán Mã Sạch

**[P0 — Blocker] A — Đã giải quyết ở thiết kế.** brain.md:58–60 phân biệt null với 0 và từ chối map lạ. ZoneWorld.cs:168–170 vẫn là code cũ. Khi khởi động phải xác nhận bản đồ mặc định có trong danh mục, điểm spawn hữu hạn và trong giới hạn. GatewayServer.cs:518–525 trả thành công trước khi tạo entity. Khi spawn có thể thất bại, đợi kết quả Zone rồi mới báo thành công, thu hồi slot nếu lỗi. Thêm tối đa thời gian chờ xử lý lệnh trong điều kiện bình thường. Giữ bố cục gói vẫn cần kiểm tra phiên bản danh mục giữa client và server.

**[P1 — High] B1 — Hủy chờ vẫn có thể đổi chủ nhân vật.** Đồng ý GatewayServer.cs:421 bảo vệ phiên mới khi socket cũ đóng. Chưa đồng ý ví dụ hết grace tại :553–570. Cùng khóa tại :689–705, nếu bộ dọn phiên thắng thì IsTerminating chặn resume, nếu resume thắng thì IsConnected chặn hết hạn. Tuy nhiên ZoneWorld.cs:173–182 hủy Task nhưng vẫn xếp lệnh. Tại :386–398 Zone ghi SessionId và xóa VisiblePeers trước khi TrySetResult, kể cả khi Task đã bị hủy. Chỉ dời lúc đóng socket cũ chưa giải quyết điều này.

Tuần tự hóa resume theo entity hoặc dùng BindingVersion xuyên Gateway và Zone. Xác định điểm quyết định giữa hủy và áp dụng. Hủy trước điểm đó thì bỏ lệnh, hủy sau đó phải kết thúc hoặc bù đúng phiên bản. Giải phóng đăng ký hủy sau khi hoàn tất. Đổi lại cần thêm trạng thái và kiểm thử thứ tự thực thi.

**[P1 — High] B2 — Khoảng trống sau commit.** brain.md:62–63 vừa giới hạn hàng đợi vừa lưu DB trước khi áp dụng Zone. Nếu hàng đợi từ chối sau commit, resume hiện đọc vị trí Zone tại GatewayServer.cs:564–573, còn đăng nhập mới đọc DB. Lưu khi logout có thể ghi đè đích bằng vị trí cũ. Đợi xác nhận khóa từ Zone, lưu phiên bản chuyển cùng tọa độ, chặn ghi cũ, retry cùng phiên bản hoặc dựng lại từ DB trước khi cho chơi tiếp. Khi chưa biết commit thành công hay chưa, đọc lại phiên bản. Đổi lại có thể phải chờ phục hồi. Phải phân biệt ACK của server với client đã tải xong.

**[P2 — Medium] C — Chấp nhận khóa 16/24/24.** ZoneWorld.cs:581–593 đếm trước lọc map. Tôi rút đề xuất chờ đo mới cô lập ứng viên. SpatialHashGrid.cs:31–46 giới hạn ±1.000.000, kể cả cộng bán kính 64 vẫn nằm trong 24 bit có dấu. Mask trước dịch giữ các giá trị âm riêng biệt trong miền này. Bit cao làm long âm vẫn giữ khóa riêng. Ngoài miền, 0 và 16.777.216 cho cùng 24 bit. Kiểm tra đầu vào và cập nhật cả hai đường truy vấn :91–118. Chấp nhận một lưới vì ít thay đổi, chưa có phép đo chứng minh nhanh hơn nhiều lưới. Chi phí duyệt vẫn phụ thuộc mật độ. Khi chuyển map phải xóa cả người chỉ thấy actor một chiều do Top-K.

**[P2 — Medium] C — Dữ liệu cuối office.smd.** SmdParser.cpp:435–467 đọc độ dài ô rồi bỏ qua từng nhóm uint32. Tôi đọc trực tiếp 29 byte cuối, thấy 00 rồi bảy số little-endian 847, 878, 879, 910, 911, 942, 943 khi nhóm từ byte thứ hai. Chưa xác định ý nghĩa. main.cpp:296 giải thích vì sao batch có thể qua, chưa giải thích vì sao lệch. Giữ strict, truy vết offset, độ dài ô và đối chiếu trình đọc gốc trước khi chấp nhận ngoại lệ. Không duyệt bỏ qua chung 64 byte. Chi phí điều tra thuộc 1A.2. Đồng ý CLI .NET dùng chung phép đổi tọa độ.

**[P2 — Medium] D/E/F.** Verify_V2_Cores.ps1:94–110 cần kiểm tra cả asset có tên trong manifest nhưng không được tham chiếu từ bất kỳ entry point nào. Đồng ý gateway chung và một chủ quản lý bundle. Với PtvVfsRuntimeLoader.cs:46–60, đo riêng RAM đỉnh khi hai map cùng tồn tại tạm thời và chi phí unload trong 30 vòng. 512 MiB là ngân sách đề xuất cho bundle. Chưa đo RAM toàn tiến trình. docs/02:3–7 đã phân định phạm vi, docs/03:22 vẫn ghi Python/Pillow. Cập nhật khi chốt CLI. Hash đơn lẻ không phục hồi được file, cần bản sao hoặc commit.

## 3. Kiểm Toán DB Mới Sạch, Hệ ID Mới & Đối Chiếu `Priston Tale Vietnam` (`game.exe`)

Đồng ý tách placement khỏi definition, giữ cả vị trí 39 và 45. Chọn theo vị trí cho West/North. Giữ 30/28 làm mốc dump, 31/29 là giả thuyết khi seed Clan Warehouse có hiệu lực. Kiểm tra nhập lặp không tạo thêm Keeper nếu nguồn đã có. Chưa thấy game.exe trong phiên này. Chưa xác nhận số lượng hiển thị, góc quay hoặc schema v2 đang chạy.

## 4. Prompt Handoff Cho Google Antigravity

```text
Round #2, STATE #002. Không đồng ý mù quáng. Phản biện bằng file:dòng và trình tự sự kiện nếu khác nhận định. Để đạt CONSENSUS_100% về thiết kế, trả lời hai mục sau bằng hợp đồng xử lý lỗi. Khi triển khai đính kèm log kiểm thử.
B1 — ZoneWorld:173–182,386–398 và GatewayServer:421,545–573,689–705. Hủy sau enqueue trước tick, hủy sau apply, hai resume đồng thời đảo thứ tự. Chứng minh Gateway và Zone cùng một chủ hợp lệ hoặc cùng trạng thái detached, không còn kết nối ma.
B2 — brain.md:62–63. Ép hàng đợi đầy sau commit, mất mạng trước ACK, logout ghi muộn, khởi động lại. Chứng minh DB, Zone và resume hội tụ cùng map và phiên bản, không ghi lùi hoặc ACK sớm.
A/C/D — Khi làm 1A.1 chạy TC-V2-11, kiểm tra map sai không nhận success hay giữ slot, đổi map cùng ô, ô âm và biên, tải đông map 1 không giảm tần suất map 0, parity âm tính. 1A.2 báo offset phần dư office.smd và test dữ liệu hỏng. Ghi riêng phần chưa đo.
```
