# DIYfor Dual Screen (2 màn hình)

Bật trong `idf.py menuconfig` → **DIYFOR → DIYfor Dual Screen (2 displays) → Enable dual-screen mode**.

- **Tắt (mặc định)**: không biên dịch `dual_screen.cc`, mọi hook nằm trong `#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE` → firmware chạy y như cũ.
- **Bật**: màn của board vẫn là **màn chính** (robot face, emotion, multimedia, screensaver…). Thêm **màn phụ chỉ hiện chữ**: trạng thái, thông báo, nội dung trò chuyện, IP. Không hiện ảnh/emoji/giải trí.

## Tổ hợp màn hình
Màn chính do board chọn (OLED hoặc LCD). Màn phụ chọn trong menu: `OLED (I2C)` hoặc `LCD (SPI)` → đủ 4 tổ hợp OLED+OLED, OLED+LCD, LCD+OLED, LCD+LCD nếu còn GPIO/bus trống.

| Màn phụ | Cấu hình |
|---|---|
| OLED | SSD1306 128x32 / 128x64, SH1106 128x64. Cổng I2C, SDA/SCL, địa chỉ (mặc định 0x3D nếu 2 oled, còn 1 oled thì 0x3C), mirror, invert. Nếu cổng I2C đã được board khởi tạo thì **dùng chung bus** (bỏ qua SDA/SCL) → đặt địa chỉ khác màn chính. |
| LCD | ST7789 / ILI9341 / GC9A01. Kích thước, offset, swap/mirror/invert, BGR, SPI host/MHz, chân MOSI/CLK/CS/DC/RST/BL. Nếu SPI host đã được màn chính khởi tạo thì **dùng chung bus** (chỉ cần CS/DC/RST khác). |

Chân LCD mặc định là `-1`: chưa cấu hình thì màn phụ tự tắt (log lỗi), màn chính vẫn chạy bình thường.

## Hành vi
- Màn 128x32 (compact): 1 dòng chạy chữ (thông báo > tin nhắn cuối > system > trạng thái + IP).
- Màn lớn: header = trạng thái (+ IP nếu rộng ≥ 200px), thân = danh sách tin nhắn (user / assistant gộp theo câu / system), tự cuộn xuống cuối.
- Màn nhỏ (128x64) khi rảnh hiện `IP: x.x.x.x`.
- Tuỳ chọn: ẩn chat trên màn chính, giữ hội thoại cuối sau khi về standby, số tin tối đa.

## Cách gắn (không đổi cấu trúc)
Không bọc `Board::GetDisplay()` (để `dynamic_cast` của screensaver/MCP không hỏng). Các lớp Display chỉ gọi thêm hook:
`display.cc`, `lvgl_display.cc`, `lcd_display.cc`, `oled_display.cc` (mỗi hook 3 dòng trong `#ifdef`), và `application.cc` gọi `dual_screen::Init()` sau `SetupUI()`.
Cộng thêm: 1 dòng `rsource` trong `Kconfig.projbuild`, 1 khối trong `CMakeLists.txt`.

## Lưu ý
- Màn phụ dùng chung LVGL task / mutex của `esp_lvgl_port` với màn chính (màn chính vẫn là display mặc định của LVGL).
- Không hỗ trợ khi bật `USE_EMOTE_MESSAGE_STYLE` (không có LVGL).
- Phông LCD phụ theo phông màn chính (có tiếng Việt nếu assets nạp); OLED phụ dùng `BUILTIN_TEXT_FONT`.
