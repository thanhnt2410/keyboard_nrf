# Mục tiêu

Nền tảng firmware cho bo bàn phím SuperMini nRF52840 hiện có:
điện thoại nhận sự kiện 4 phím và encoder qua BLE, gửi chữ/hình lên TFT,
laptop nhận macro qua USB HID. Có app test và trình mô phỏng để mở rộng sau.

# Phần cứng

Nguồn từ module SuperMini (USB hoặc pin qua công tắc trên PCB), rail +3V3.
TFT ST7735S 160×80 đặt ngang, chân cắm phía trên, MADCTL 0x68,
inversion tắt. Với offset X=0, Y=24 trên bản 1.0.2, người dùng đã xác nhận
khung trắng đủ bốn cạnh và nền đen đều trên màn hình thật.
Đặt cửa sổ riêng từng dòng để chữ đứng thẳng và căn giữa trên bo thật.

| Khối | Net | GPIO theo pinout nice!nano v2 |
| --- | --- | --- |
| TFT | MOSI / SCK | P0.17 / P0.20 |
| TFT | RST / DC / CS / BLK | P0.02 / P0.29 / P0.31 / P1.06 |
| Phím | SW1 / SW2 / SW3 / SW4 | P0.22 / P0.24 / P1.00 / P0.11 |
| Encoder | A / B / PUSH | P1.11 / P1.13 / P1.15 |
| 74HC595 | OE / LATCH | P0.06 / P1.04 |

Phím và encoder kéo xuống GND khi đóng, có pull-up và RC ngoài.
74HC595 dùng chung MOSI/SCK với TFT. Q0–Q3 điều khiển D11–D14 qua R71–R74 khi giữ SW1–SW4 hoặc thử LED qua BLE. Q4–Q7 điều khiển LED cam D21–D24 qua R81–R84 (680 Ω), mặc định tắt và chỉ sáng khi giữ nút thử tương ứng qua BLE.
Các GPIO đầu vào cần kiểm chứng bằng sự kiện trên bo thật.

# Các khối phần mềm

- Firmware: lấy mẫu đầu vào, chống dội, BLE GATT, giao thức có phiên bản,
  bộ đệm hình RGB565, USB HID và macro cấu hình được.
- App test: nhận sự kiện, gửi chữ và hình, chỉnh macro qua cùng giao thức.
- Simulator: mô phỏng giao thức và giao diện, không mô phỏng RF/điện của bo.
- Tài liệu: UUID, packet, lỗi, cách build và ranh giới bảo mật.

# Cập nhật firmware

Bo hiện chạy bootloader UF2 nice!nano 0.6.0, SoftDevice S140 v6.1.1.
UF2 cho phép nạp trực tiếp qua USB. Lọc kết nối ở app không khóa được đường này.
Android dùng APK thử. Giai đoạn đầu xác minh chữ ký bằng MCUboot và giữ UF2 để cứu bo.
Không ghi đè bootloader, UICR hoặc tắt debug trong bản thử.

# Chưa kiểm chứng

- BLE và USB HID đồng thời trên bo thật, ứng dụng điện thoại và encoder.
- Đã build MCUboot và OTA. Cần kiểm thử cập nhật, từ chối bản sai chữ ký và rollback trên bo.
