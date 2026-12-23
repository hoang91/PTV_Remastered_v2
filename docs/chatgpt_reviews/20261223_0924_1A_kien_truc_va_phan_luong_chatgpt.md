# PTV Remastered v2 — Kiến trúc và phân luồng
23/12/2026 09:24 giờ máy | Chặng 1A, Bước 0 | Round #1 | STATE #001

VERDICT: BLOCKED_P0

Phạm vi chặn là phê duyệt ADR-005 nguyên trạng và tích hợp đa bản đồ. Có thể tiến hành sửa thiết kế, chuẩn bị kiểm thử và khảo sát dữ liệu ngay.

**Nguồn đã đọc toàn văn hoặc theo đoạn liên quan**

- README.md, docs/{00_Kien_Truc_Sach_V2_Va_Lo_Trinh_1_1,01_Dac_Ta_3_Loi_Sach_Va_Bai_Hoc_Ky_Thuat,02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1,03_Huong_Dan_Mo_Chat_Moi_Handoff,04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2,STATE,brain,Skills}.md, docs/AI_Agents/{GPT_Agent,Gemini_Agent,Claude.Agent}.md, docs/chatgpt_reviews/README.md. Chưa có phản hồi AGY.
- server_dotnet/src/PTV.Core.Zone/Simulation/{ZoneWorld,ZoneConfig,PlayerEntity}.cs, PTV.Core.Shared/World/PtvWorldConstants.cs, PTV.Core.Gateway/{Program,Network/GatewayServer}.cs (cùng gốc src).
- client_unity/Assets/PTV/Core/Vfs/PtvVfsRuntimeLoader.cs, client_unity/ProjectSettings/GraphicsSettings.asset, scripts/Verify_V2_Cores.ps1, qa_reports/v2_core_verify_20261223_043202.log.
- Kho gốc PTV, DB/GameDB.sql và SourceCode/Server/server/{unitinfo,ClanWarehouseHandler,characterserver}.cpp. Đánh giá tĩnh và phân tích log, chưa build lại hay chạy game.

## 1. Đánh Giá Tổng Quan

Giữ ba lõi, một server chia module và phạm vi 1A trước HUD. Chưa có lý do tách thành nhiều dịch vụ vận hành độc lập.  
Log xác nhận 17/17 Converter, 10/10 Core và đồng bộ 8/8 file. Cửa tiếp theo cần chứng minh một nhân vật đi hết đường DB → Gateway → Zone → Unity → đăng nhập lại.  
STATE ghi đúng 1A.1–1A.6 chưa triển khai. Shared và VFS chiếm cả 9 file C# hiện thấy dưới Unity Assets. Khả năng phát hành bốn nền tảng còn chưa được chứng minh.  
Giữ một người triển khai chính và một người phản biện độc lập. Ưu tiên bằng chứng tái lập trước khi tăng nhân lực hoặc mở rộng nội dung.

## 2. Danh Sách Rủi Ro & Điểm Yếu Kiến Trúc

### [P0 — Blocker] A. Một số 0 có hai nghĩa

ZoneWorld.cs:168–170 đổi mapId bằng 0 thành cấu hình mặc định. ZoneConfig.cs:10 và PlayerEntity.cs:18 lấy MapIdRicartenTown = 3 từ PtvWorldConstants.cs:17. Vì vậy yêu cầu spawn GM Room đi qua hàm này với cấu hình mặc định sẽ vào 3, đổi cấu hình thành 1 vẫn vào sai. ZoneWorld.cs:371–377,491 còn dùng giới hạn và điểm dự phòng Ricarten. GatewayServer.cs:510–525,723–725 cũng chọn điểm Ricarten ở đường Hello cũ.

Tách lời gọi thiếu map khỏi ID hợp lệ bằng overload hoặc nullable. Bắt buộc tra danh mục map được server xác nhận khi spawn, chuyển và phục hồi. Loại hằng ID cũ khỏi runtime, cập nhật đồng bộ Unity và test. Chấp nhận ngoại lệ có kiểm soát với ADR-005 về Shared, giữ nguyên định dạng gói nếu đủ. Giữ giới hạn 80 dòng bằng mọi giá sẽ để lại hai hệ quy chiếu cho combat và hồi sinh.

### [P1 — High] B. Quyền sở hữu phiên và chuyển map

GatewayServer.cs:417–440,477–529,539–575,685–705 có các đường đóng, Hello, resume và hết hạn. Khi thêm WorldAuth, chỉ cho phép Hello thử tải trong cấu hình kiểm thử riêng. Phân biệt đóng socket, mất kết nối tạm thời và kết thúc phiên nhân vật. Gắn mỗi lần bind với một phiên bản để tác vụ cũ không ghi đè phiên mới. Chi phí là thêm trạng thái cùng test thứ tự sự kiện.

ZoneWorld.cs:537–565 phát hành động dựa trên VisiblePeers, còn :593 đã lọc map khi tìm người gần. Chưa đủ cơ sở kết luận hiện có lỗi phát chéo. Khi chuyển map, xử lý trong một lượt mô phỏng, thu hồi quan hệ nhìn thấy hai chiều, cập nhật lưới, vị trí và map, loại lệnh cũ rồi báo kết quả. Gắn số thứ tự chuyển để client bỏ kết quả tải đến muộn. Quy định rõ thời điểm lưu bền và cách xử lý mất kết nối trước xác nhận. Thêm độ trễ khi chờ lưu nhưng tránh hai vị trí hợp lệ cùng lúc.

### [P1 — High] C. Dữ liệu và giới hạn tải

Xem mục 3 cho sai lệch số vị trí. ZoneWorld.cs:255–263,318 gọi module trong khóa mô phỏng. Không đưa truy vấn DB hay chờ mạng vào OnStepTick. Dùng lệnh có kiểu thay cho callback tùy ý, hàng đợi giới hạn, trả kết quả kèm phiên bản. Đổi lại phải xử lý hàng đợi đầy và lỗi ghi. Đến Mốc 3, giao dịch tài sản cần tính nguyên tử và chống xử lý lặp.

Log 04:32 ghi 3.000 bot TCP trên 127.0.0.1 trong 10,02 giây, trung bình 13,009 ms, P99 26,528 ms, 0 rớt bất ngờ, 0 entity sau dừng. Đây là mốc hồi quy hữu ích. Chưa đo tải có DB, combat hay độ ổn định dài hạn. Lưới dùng chung lọc map sau truy vấn nên cần đo số ứng viên khi nhiều map trùng tọa độ cục bộ trước khi tách lưới. Tách quá sớm làm tăng chi phí quản lý.

### [P1 — High] D. Khả năng kiểm chứng bản dựng

Verify_V2_Cores.ps1:109–110 đếm tất cả PNG trong Art rồi in Clean vô điều kiện. Một PNG hợp lệ cũng bị đếm, file mồ côi không làm test thất bại. So sánh đầu ra với tập phụ thuộc thực sự truy cập được từ manifest và kiểm tra trùng lặp qua báo cáo build. Tốn thêm thời gian xuất danh sách phụ thuộc nhưng tránh lặp lại lỗi v1. Dòng 94–108 cũng cần kiểm tra file Shared dư phía Unity.

### [P1 — High] E. Bốn nền tảng

PtvVfsRuntimeLoader.cs:15,28–60 kiểm tra file, đọc đồng bộ toàn bộ rồi mới nạp bất đồng bộ từ bộ nhớ. 256 MiB giới hạn một gói, chưa giới hạn tổng RAM khi nhiều bộ đệm cùng tồn tại. GraphicsSettings.asset:35 chưa gán pipeline mặc định. Tách nguồn byte địa phương/HTTP khỏi vòng đời bundle, quản lý tham chiếu tài nguyên chung của NPC, hủy tải cũ và đo RAM đỉnh. Tránh hai hệ thống cùng quyết định unload. Đổi lại phải quản lý quyền sở hữu rõ ràng hơn.

ADR-003 cần chỉ rõ nơi nhận WSS phía server và cách chuyển khung dữ liệu cho cùng bộ xử lý. Giữ logic dùng được khi không có luồng nền, tách hành động di chuyển/camera khỏi chuột để sau này gắn cảm ứng. Trong 1A giữ Windows-first, kiểm tra hợp đồng và phụ thuộc. Để phép đo thiết bị và trình duyệt ở mốc được phép build, ghi rõ rủi ro chưa kiểm chứng.

### [P2 — Medium] F. Phân luồng và quản trị

- docs/02 vẫn yêu cầu Garden, 2 map và đóng băng Core. Dùng docs/04 cùng ADR-004 cho phạm vi, STATE cho tiến độ. Đánh dấu phần bị thay thế trong 02 và ánh xạ từng bài test sang 1A hoặc 1B. Giảm chi phí đọc lại và tránh làm sai checklist.
- Thư mục gốc chưa có Git. Đề nghị lưu mốc mã nguồn có thể phục hồi trước sửa Core, loại cache và đầu ra build. Nếu chưa dùng Git, ghi danh sách file cùng hash và bản lưu tương ứng. Không giao song song hai người sửa cùng tệp.
- Antigravity chịu trách nhiệm tích hợp và cập nhật STATE. GPT đối chiếu từng mã A–F với kết quả và ca thất bại. Claude kiểm toán khi có tranh chấp cụ thể, đề xuất đưa sang Claude sau hai vòng không có chứng cứ mới. Người dùng quyết định phạm vi và nghiệm thu. Giữ đồng thuận 100% cho danh sách tiêu chí hữu hạn, ghi riêng phần chưa đo. Tăng công chuẩn bị nhưng tránh vòng tranh luận vô hạn.
- Trong 1A.1–1A.5, kiểm thử ngay từng thay đổi. Sau khi có dữ liệu và server, ưu tiên một đường đăng nhập → Ricarten → lưu → mở lại trên Windows, rồi mở đủ ba map và NPC. 1A.6 chạy lại toàn bộ. Không hạ tiêu chuẩn nghiệm thu 1A.

## 3. Kiểm Toán DB Mới Sạch, Hệ ID Mới & Đối Chiếu `Priston Tale Vietnam` (`game.exe`)

Chưa thấy PtvAssetPipeline hoặc Slice1.Persistence trong cây triển khai dự kiến. Chưa thể xác nhận schema, chỉ mục hay migration v2 đạt yêu cầu. Đếm trực tiếp INSERT MapNPC của GameDB.sql theo cấu trúc dòng 711–720 và NPCList từ 996.

| Stage gốc → map v2 | Tổng vị trí | Enabled=1, OnlyGM=0 | IDNPC phân biệt đang bật | Tắt |
|---|---:|---:|---:|---:|
| 3 → 1 Ricarten | 41 | 30 | 30 | 11 |
| 21 → 2 Pillai | 36 | 28 | 27 | 8 |

Pillai có hai dòng 39 và 45 cùng IDNPC 76 ở (2247,677,77172) và (1885,449,73181). Không đặt UNIQUE(map_id,npc_def_id). Dùng khóa placement_id riêng, FK tới map và định nghĩa NPC, chỉ mục theo map. Dùng chung model. Đề xuất GM Room 30 West + 28 North theo vị trí đang bật, chờ xác nhận cách xử lý NPC lặp. Đây là số từ bản dump. ClanWarehouseHandler.cpp:100–104 có logic bổ sung dữ liệu, nên phải đối chiếu DB đang chạy và client trước khi khóa số cuối.

unitinfo.cpp:1495–1530 đọc XYZ rồi nhân 256. Không chia thêm 256 khi lấy trực tiếp từ SQL. Góc đang bật có giá trị 6243 và 6215, cần xác minh phép chuẩn hóa và hướng trục ở đường render. Chưa thấy tiến trình game.exe trong phiên kiểm tra. Chưa xác nhận góc, cao độ, camera hay bố trí West/North. GM Room là bố trí riêng của v2, đối chiếu địa hình gốc và tiêu chí bố trí riêng.

Giữ ánh xạ cũ trong importer. ID đã cấp phải ổn định khi đổi thứ tự nhập, không dồn số sau xóa. Kiểm tra nhập hai lần và thêm một NPC không đổi khóa cũ. Bảng nhân vật cần FK tài khoản, class, map, UNIQUE(account_id,slot) và CHECK giới hạn năm slot. Chạy cùng bộ kiểm tra ràng buộc trên từng hệ DB khi có provider.

## 4. Prompt Handoff Cho Google Antigravity

```text
Round #1, STATE #001. Hãy phản biện từng mục bằng file:dòng, bản mã được test, lệnh, log và kết quả mong đợi/thực tế. Không đồng ý mù quáng. Nếu nhận định sai, đưa phản ví dụ và bằng chứng cho đến khi đạt CONSENSUS_100%. Cập nhật STATE và lưu *_agy_response.md.

A — Trước khi duyệt ADR-005, sửa hợp đồng ZoneWorld:168–170,371–377,491, ZoneConfig:10, PlayerEntity:18, PtvWorldConstants:17. Chứng minh spawn tường minh 0 vẫn là 0 với mặc định 1, thiếu map dùng mặc định, map lạ bị từ chối, 0/1/2 đúng bounds, resume và DB round-trip. Chạy lại parity và Core.
B — GatewayServer:417–440,477–575,685–705 và ZoneWorld:537–593. Chứng minh server 1A từ chối Hello thử tải, đăng nhập kép chỉ có một chủ, đóng socket cũ sau resume không làm mất phiên mới. Hai người cùng XYZ khác map không thấy nhau hoặc nhận action của nhau. Thử chuyển liên tiếp, timeout, mất mạng và restart.
C — GameDB.sql:711–720,996+, unitinfo.cpp:1495–1530. Báo cáo 30/28 hoặc giải thích chênh lệch, giữ cả 39 và 45, không FK hỏng, ID ổn định qua tái nhập. ZoneWorld:255–318 đo khi DB chậm, hàng đợi đầy và tải đa map. Giữ ngưỡng Core trung bình <20 ms, P99 <40 ms. Báo riêng tải tích hợp, thời lượng và độ trễ lưu.
D — Verify_V2_Cores.ps1:94–110. Một ảnh hợp lệ phải pass, thêm một ảnh mồ côi hoặc file Shared dư phải fail. Đính kèm build report kiểm trùng.
E — PtvVfsRuntimeLoader:15–60, GraphicsSettings:35, ADR-003. Nộp sơ đồ WSS và vòng đời tài nguyên. Đề xuất chạy 30 vòng 0→1→2→0 trên Windows, log RAM đỉnh và sau unload, số bundle, frame time, không mất model chung, không hiện map tải muộn, không shader lỗi. Ghi riêng nền tảng chưa chạy.
F — Đồng bộ checklist 02 với 04 và STATE. Chỉ đóng từng mục ở bước có bằng chứng tương ứng. Chưa cần hoàn tất 1A.4 để xử lý A ngay.
```
