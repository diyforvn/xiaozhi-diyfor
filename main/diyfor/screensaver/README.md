# DIYfor Screensaver Studio

Mở tệp web/screensaver_studio.html trên máy tính hoặc điện thoại. Bản thân tệp HTML không được tích hợp vào firmware, giúp tiết kiệm khoảng 45 KB dung lượng Flash dành cho ứng dụng. Tuy nhiên, mã firmware xử lý HTTP API và mDNS vẫn được lưu trong bộ nhớ Flash. Kết nối ESP32 và thiết bị chạy trình duyệt vào cùng một mạng nội bộ (LAN).

Trang Studio sẽ ưu tiên thử kết nối đến địa chỉ http://xiaozhi.local:8080. Nếu không thể phân giải tên miền mDNS, hãy nhập địa chỉ IP của ESP32 trực tiếp vào Studio, ví dụ: http://192.168.1.50:8080. Trình duyệt có thể yêu cầu cấp quyền truy cập các thiết bị trong mạng nội bộ; hãy cho phép quyền này để kết nối hoạt động bình thường.

Trình duyệt không thể tự động quét các địa chỉ IP bất kỳ trong mạng LAN khi chạy một tệp HTML độc lập. Cơ chế mDNS đảm nhiệm việc tự động tìm kiếm thiết bị, còn nhập địa chỉ IP thủ công là phương án dự phòng khi mDNS không khả dụng.

Thiết bị quảng bá tên máy chủ (hostname) là xiaozhi.local và cung cấp HTTP API thông qua cổng (port) 8080.

Studio sử dụng API này để đọc cấu hình đã lưu trên thiết bị và ghi các thay đổi vào bộ nhớ NVS (Non-Volatile Storage).

Giao diện lệnh USB/UART là tùy chọn và không được Studio sử dụng. Các hình nền (background) được cung cấp dưới dạng các mẫu dựng sẵn (built-in presets); không hỗ trợ tải lên hình ảnh tùy chỉnh.
Cấu hình hướng hiển thị màn hình LCD
Đối với các bo mạch LCD được hỗ trợ, hãy chọn một trong bốn hướng xoay màn hình (panel orientations) trong khu vực xem trước (preview), sau đó nhấn nút Lưu cấu hình xuống ESP32.

Thiết bị sẽ thực hiện các thao tác sau:
1. Áp dụng xoay màn hình ngay lập tức: Thay đổi hướng hiển thị mà không cần khởi động lại thiết bị.
2. Đồng bộ tọa độ cảm ứng: Tự động xoay tọa độ cảm ứng tương ứng với hướng hiển thị của màn hình.
3. Lưu cấu hình: Ghi lựa chọn hướng xoay vào bộ nhớ NVS để cấu hình được duy trì trong những lần khởi động tiếp theo.
Trong giao diện xem trước, vùng canvas sẽ tự động hoán đổi chiều rộng và chiều cao khi chọn các hướng hiển thị dạng dọc (portrait orientation).

Lưu ý về khả năng tương thích:
- Màn hình LCD được hỗ trợ: Có thể sử dụng chức năng cấu hình hướng xoay.
- Màn hình OLED: Không hỗ trợ thiết lập này.
- Màn hình không sử dụng LVGL: Không hỗ trợ thiết lập này.


## Bước 2 — Nuôi thú, huấn luyện & Sàn đấu 2 board

Mã nguồn mới nằm trong `pet/` (`pet_types.*`, `pet_manager.*`, `pet_fx.*`) và `web/arena_battle.html`.

**Đặt tên cho 2 board.** Trong Studio (hoặc `self.screensaver.set_config`) đổi `mdns_hostname` thành `xiaozhi-1` / `xiaozhi-2` và `board_name` (vd `XiaoZhi-P1`). Tên mDNS đổi ngay, không cần khởi động lại.

**Nuôi & huấn luyện.** Mỗi con trong danh sách của màn hình chờ tự thành một thú (lưu NVS namespace `pets`). Cho ăn (nút *Cho an*) cộng +5 XP, +5 Mood, +10 Energy (cooldown 8 giây mỗi thú). Tập luyện tốn 20 Energy, cộng 20–35 XP và tăng ATK/DEF/SPD; `rest` hồi 40 Energy. Đủ `level × 100` XP thì lên cấp, hiện pháo hoa và mở khóa kỹ năng (Lv1/3/5/8). Khi tập luyện màn hình chờ chạy bia tập 5 giây.

**HTTP API (cổng 8080):**
- `GET /api/device/identity` — `device_id`, `board_name`, `mdns_host`
- `GET /api/pets` — danh sách thú + `active_pet_uid`
- `POST /api/pets/select` — `{"uid":"..."}` chọn thú chủ lực
- `POST /api/pets/train` — `{"uid":"...","drill":"atk|def|spd|rest"}`
- `GET /api/pets/export?uid=...` — gói chiến binh có chữ ký (bỏ `uid` = thú chủ lực)
- `POST /api/pets/match_result` — `{"uid","winner_uid","xp_gained","opponent_name","sig"}`; board kiểm tra `sig`, XP tối đa 150/trận

**MCP (giọng nói):** `self.pet.get_status`, `self.pet.select_champion`, `self.pet.train`, `self.pet.export_fighter`.

**Sàn đấu.** Mở `web/arena_battle.html` (nhấp đúp), nhập địa chỉ 2 board → *Tải thú* → *Xuất thú lên sàn* → *Bắt đầu*. Hỗ trợ Auto-Battle, Turn-Based 2 người, dán JSON chiến binh và thú giả lập để thử với 1 board. Kết thúc trận, web tự gửi kết quả về từng board (cộng XP, thắng/thua, hiệu ứng trên LCD).

**Hệ thống khắc chế trong chiến đấu:**
- **Khắc hệ theo sinh cảnh (Biome Affinity):** Vòng tuần hoàn **aquarium → farm → zoo → sky → aquarium**. Thú của sinh cảnh đứng trước gây **+15% sát thương** lên thú của sinh cảnh đứng sau. Ví dụ: cá (aquarium) khắc gà (farm), gà khắc thú rừng (zoo), thú rừng khắc chim trời (sky), chim trời khắc cá. Hệ thống được hiển thị trong trận đấu với thông báo "khắc hệ +15%".

**Chống gian lận.** `sig` là HMAC-SHA256 (rút gọn 64 bit) với khóa bí mật riêng của từng board; chỉ số sửa tay sẽ không được board chấp nhận. Cách 2 (WebSocket Room Server) vẫn là phần mở rộng sau.

### Bước 2b — Màn hình game trên LCD và trận đấu trực tiếp

- **Màn hình huấn luyện:** nút **Pet** trên thanh HUD của màn hình chờ (hoặc MCP `self.pet.open_screen`). Chọn thú bằng nút `<` `>` hoặc chạm tên để mở danh sách, xem Level, XP, HP/ATK/DEF/SPD, Energy, Mood, thắng/thua và toàn bộ kỹ năng theo level (kỹ năng chưa mở ghi `[locked]`). Bấm ATK / DEF / SPD / REST để tập; thú xuất hiện bên trái và chạy hoạt ảnh bia tập 5 giây. `Set Main` đặt thú chủ lực. Chạm một lần để chọn, vuốt dọc để cuộn thông tin.
- **Trận đấu trực tiếp trên board:** khi web arena bắt đầu trận, mỗi board tự bật màn hình chờ và hiển thị thú của mình đối đầu thú đối thủ: thanh HP, khiên, thanh Nộ, tên kỹ năng vừa dùng, sát thương bay lên, hiệu ứng trúng đòn và banner VICTORY / DEFEAT. API: `POST /api/battle/start`, `/api/battle/event`, `/api/battle/end`. Hiển thị chỉ cần board đang rảnh (không trong cuộc trò chuyện).
- **Luyện tập với thú ảo (web):** mục *Luyện tập với thú ảo* chọn loài, độ khó (theo cấp thú của bạn hoặc cố định), tự tăng cấp thú ảo mỗi khi bạn thắng, đấu liên tiếp 1/3/5/10 trận. XP luyện tập tính theo chênh lệch cấp (bot yếu hơn thì XP thấp). Không có đối thủ mà bấm Bắt đầu thì web tự chọn thú ảo.
- **Cấu hình board từ web:** mỗi bên có mục *Cấu hình board* để đổi tên mDNS và tên hiển thị.
