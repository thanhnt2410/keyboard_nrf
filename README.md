# ThanhPad

Bản thử cho SuperMini nRF52840 dùng bootloader nice!nano UF2 và S140 6.1.1.
Màn hình ST7735S 160×80, hàng chân cắm phía trên. Pinout nằm trong DESIGN.md.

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
