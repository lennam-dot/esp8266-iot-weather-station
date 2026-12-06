# Hệ Thống Giám Sát Nhiệt Độ & Độ Ẩm IoT (ESP8266 | MQTT & WebSocket)

Hệ thống quan trắc môi trường thời gian thực sử dụng vi điều khiển **ESP8266 (NodeMCU)** kết hợp cảm biến **DHT11**, màn hình **LCD 16x2 I2C** và cơ chế truyền thông đa giao thức (**MQTT** + **WebSocket**).

## Tính năng nổi bật
- **Giám sát tại chỗ & từ xa:** Hiển thị trực tiếp thông số nhiệt độ/độ ẩm trên LCD 16x2 và đồng bộ thời gian thực lên Web Dashboard.
- **Truyền thông song song (Dual-Protocol):**
  - **WebSocket (Port 81):** Phản hồi độ trễ thấp trong mạng nội bộ, nhúng sẵn giao diện Web Server trên Flash (`PROGMEM`).
  - **MQTT (HiveMQ Broker):** Đồng bộ 2 chiều qua Internet, hỗ trợ trạng thái `Retained` và `Last Will (online/offline)`.
- **Cảnh báo thông minh & Lịch sử:**
  - Tự động kích hoạt đèn cảnh báo (LED Đỏ) khi **Nhiệt độ > 30°C** hoặc **Độ ẩm > 85%**, kèm cảnh báo âm thanh trên trình duyệt.
  - Đồng bộ thời gian thực qua **NTP (UTC+7)**, tự động ghi log mỗi khi thông số thay đổi và hỗ trợ xuất báo cáo **CSV**.
- **Nút nhấn Reset cứng (D7):** Đưa hệ thống về trạng thái chuẩn (`25.0°C` / `50.0%`), bật đèn an toàn và khởi động lại chu kỳ đo 2 giây.

## Sơ đồ kết nối phần cứng (Pinout)

| Linh kiện | Chân linh kiện | Chân ESP8266 | Chức năng |
| :--- | :--- | :--- | :--- |
| **Cảm biến DHT11** | DATA | `D4` (GPIO2) | Đọc dữ liệu nhiệt độ, độ ẩm |
| **LCD 16x2 I2C** | SDA / SCL | `D2` / `D1` | Hiển thị thông số & địa chỉ IP (`0x27`) |
| **LED Đỏ** | Anode (+) | `D6` (GPIO12) | Đèn báo vượt ngưỡng (`>30°C` hoặc `>85%`) |
| **LED Trắng** | Anode (+) | `D5` (GPIO14) | Đèn báo trạng thái an toàn |
| **Nút nhấn 1** | Pin | `D7` (GPIO13) | Nút Reset chu kỳ đo (`INPUT_PULLUP`) |
| **Nút nhấn 2** | Pin | `D3` (GPIO0) | Điều khiển thủ công LED Trắng |

## Công nghệ & Thư viện sử dụng
- **Phần cứng:** ESP8266 NodeMCU V3, DHT11, LCD 16x2 I2C.
- **Ngôn ngữ:** Embedded C/C++ (Arduino Framework), HTML5/CSS3/JavaScript.
- **Thư viện:** `ESP8266WiFi`, `ESP8266WebServer`, `WebSocketsServer`, `PubSubClient`, `LiquidCrystal_I2C`, `DHT`.
