# ThanhPad

Bản thử cho SuperMini nRF52840 dùng bootloader nice!nano UF2 và S140 6.1.1.
Màn hình ST7735S 160×80, hàng chân cắm phía trên. Pinout nằm trong DESIGN.md.

## Mô phỏng bo trong VS Code

Mở thư mục `banphim_nrf` trong VS Code. Trong **Run and Debug**, chọn
**ThanhPad • Mô phỏng** rồi nhấn **F5**. Tab trình duyệt tích hợp sẽ mở sau khi
biên dịch phần C. Dừng bằng **Shift+F5**. Cần Python 3, trình biên dịch `cc`
trên Linux và extension Python Debugger cho F5.

Nếu tab không tự mở, nhấp vào địa chỉ `http://127.0.0.1:…/` trong **Debug Console**.
Cũng có thể chạy riêng từ thư mục gốc và mở địa chỉ in ra trong Chrome.

```sh
python3 simulator/server.py
```

![Giao diện mô phỏng ThanhPad](simulator/preview.png)

- Nhấn giữ SW1–SW4 bằng chuột hoặc các phím **1–4**. Cuộn trên núm hoặc dùng
  **← →** để xoay. Bấm núm hoặc **Space** để nhấn. Khi đang nhập chữ, bấm
  vào vùng trống trên bo để dùng lại phím tắt.
- Trong **Macro**, bật USB ảo rồi thử SW1. Nhật ký sẽ hiện F5. Mỗi đầu vào
  có thể lưu tối đa 8 bước. **Reset** giữ gán phím và tắt macro.
  Tải lại trang tạo bo mới với gán mặc định.
- Trong **Màn hình**, gửi chữ, ảnh hoặc đổi đèn nền. Chữ ASCII tối đa 13 ký tự
  dùng font firmware. Chữ khác được vẽ thành ảnh RGB565 giống app.
- Trong **GPIO**, xem mức chân, số cạnh A/B và giữ D11–D14 hoặc D21–D24
  để thử LED. **Tạm dừng** nhả các phím và dừng nhận thao tác trên bo.

Mỗi lần khởi động máy chủ, trình mô phỏng biên dịch `firmware/src/protocol.c`
và dùng chung hàm vẽ trong `firmware/src/pixels.h`. Sau khi sửa C, khởi động
lại máy chủ. Gói lệnh từ `app/pad.js` đi qua HTTP cục bộ, gồm cả chia gói
ảnh và kiểm tra CRC. JavaScript mô phỏng phím, encoder và LED. Bản này
không chạy ELF Zephyr, không mô phỏng thời gian chống dội, tín hiệu điện,
radio BLE, USB thật, flash hay MCUboot. Chạy `python3 tests/simulator.py`
để kiểm tra với Google Chrome ở chế độ không giao diện.

### Nối app ngoài vào bo mô phỏng

Một app ngoài trang (app điện thoại chạy trong trình giả lập trên cùng máy,
hoặc một script) nối được vào bo đang mở trên trang: nó nhận phím và núm
bấm trên trang, còn chữ, ảnh, đèn nền và LED nó gửi thì hiện ngay trên trang.
Gói gửi và gói nhận giống hệt GATT, chỉ khác đường đi là HTTP trên loopback.
Chạy máy chủ ở cổng cố định để app biết chỗ nối.

```sh
python3 simulator/server.py --port 8765
```

Điện thoại thật cùng mạng Wi-Fi nối được khi thêm `--lan`. Máy chủ in ra địa chỉ
cho điện thoại, trang mô phỏng vẫn mở trên máy tính ở 127.0.0.1. Chỉ bật `--lan`
trên mạng tin cậy, vì ai trong mạng cũng nối được vào bo mô phỏng.

Các đường `/link/…` nằm trong [PROTOCOL.md](PROTOCOL.md). Nhật ký trên trang
ghi `BLE · App ngoài đã nối` khi có app. Liên kết này không có ghép đôi,
không mô phỏng độ trễ radio, lệnh 0B và cập nhật firmware 30–33 trả mã 6.
`python3 tests/link.py` kiểm tra phần này, chỉ cần Python và `cc`.

## Dùng thử

1. Mở **app/index.html** trong Chrome để thử ngay trên máy. Nhấn SW1–4,
   nhấn/xoay núm, gửi ảnh, bật macro và xem nhật ký. Simulator chỉ mô phỏng
   hành vi giao diện, không tạo phím USB thật hay mô phỏng radio, flash và MCUboot.
2. Nạp lần đầu bằng cách nhấn reset nhanh hai lần rồi chép **release/ThanhPad.uf2**
   vào NICENANO. Bản này thay ứng dụng hello và cài MCUboot trong vùng ứng dụng.
   Đợi ổ tự ngắt. Nếu cần quay lại bản hiển thị đã thử, lặp lại với
   **release/hello-recovery.uf2**. File này bỏ qua MCUboot và BLE.
3. Cài **release/ThanhPad.apk** trên Android 8 trở lên. Đây là APK thử ký bằng
   khóa debug. Bật Bluetooth, cho phép thiết bị lân cận. Android 8–11 có thể
   cần bật vị trí và cho phép quét. Chọn Kết nối BLE, app tìm bo ThanhPad đầu tiên,
   nhập mã sáu số trên TFT vào hộp thoại Android. Nếu Android đang ghép đôi
   khi ghi CCC, đợi ghép đôi xong và kết nối lại. Bo nhớ tối đa 3 thiết bị.
   Giữ SW1 và SW4 khi bật nguồn qua thời điểm hiện hello để xóa ghép đôi trên bo,
   sau đó quên thiết bị trong Android. Tránh dùng tổ hợp đó trừ khi muốn xóa.
4. Bấm từng phím, nhấn núm và xoay hai chiều. Xem nhật ký trên điện thoại.
   Chọn ảnh, nhấn Gửi ảnh hoặc nhập chữ. Ảnh được thu vừa khung và thêm viền
   theo màu nền. Preview dùng font trình duyệt, có thể khác nét trên TFT.
   Chữ tiếng Việt và chuỗi dài hơn 13 ký tự được vẽ thành ảnh trước khi gửi.
5. Cắm laptop qua USB dữ liệu, mở trình xem phím, bật macro trong app.
   SW1–4 mặc định F5–F8, nhấn núm F9, trái F10, phải F11.
   Chọn một phím, sửa các bước rồi Lưu macro. Gán phím được lưu vào flash,
   trạng thái bật sẽ về tắt sau reset. Sau khi ngắt Bluetooth, macro đã bật
   vẫn hoạt động khi bo còn điện. App mở trình chỉnh sửa với giá trị mẫu,
   chưa đọc lại gán phím đã lưu. Mỗi macro chạy một lần khi nhấn.
6. Để cập nhật, chọn **release/ThanhPad.signed.bin** trong mục cập nhật.
   Giữ kết nối đến hết quá trình. Sau khi khởi động lại hãy kết nối lại, xem
   phiên bản và trạng thái ở nhật ký, thử BLE, TFT và HID rồi chọn Giữ bản đang chạy.
   Nếu chưa xác nhận, reset một lần để MCUboot phục hồi bản trước khi đang chạy thử.
   Mất kết nối giữa lúc truyền thì gửi lại từ đầu. File đi kèm cùng phiên bản với UF2.

## Mở rộng

- android/Main.java quản lý GATT và quyền, app/pad.js đóng gói giao thức,
  app/ui.js xử lý thao tác và simulator. APK dùng WebView cục bộ, không cần mạng.
  Bản web thật dùng Chrome Android qua HTTPS hoặc localhost.
- [Giao thức](PROTOCOL.md) gồm UUID, định dạng gói và mã lỗi.
- [Build và ký](firmware/README.md) mô tả cách tạo firmware và APK.
- Chưa thử bản tích hợp trên thiết bị thật. Cần xác nhận chiều encoder, số nấc,
  thứ tự màu đỏ/xanh, ghép đôi Android, USB HID, lưu macro và thử phục hồi.
  Bản này dùng SPI phần mềm và gửi ảnh tĩnh, chưa tối ưu pin hoặc video.

## Phạm vi khóa cập nhật

MCUboot kiểm tra chữ ký ECDSA P-256 trước khi chạy ứng dụng. Khóa riêng chỉ
ở máy build. Android chuyển file, quyết định chấp nhận thuộc MCUboot.
Bản hiện tại chưa chặn hạ phiên bản có chữ ký. Thiết bị BLE đã ghép đôi
và có đúng giao thức có thể gửi lệnh hoặc gói đã ký. UF2 gốc và SWD còn
dùng được, vì vậy người có bo vẫn có thể thay cả MCUboot. Chỉ khóa đường
này ở giai đoạn tiếp theo theo lựa chọn của chủ dự án.
