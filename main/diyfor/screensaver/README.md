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

