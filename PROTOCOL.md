# ThanhPad GATT v1

Thiết bị quảng bá ThanhPad, tối đa một kết nối. LE Secure Connections có
xác thực bằng mã trên TFT. Service **baf00000-cade-4f01-9000-112233445566**.
RX thay nhóm đầu thành **baf00001**, Write With Response. TX dùng **baf00002**,
bật Notify qua CCC trước khi gửi. Android yêu cầu MTU 247. Gói tối đa
min(MTU − 3, 244) byte. Mỗi lần gửi một gói, đợi cả write response và ACK.
Mọi số nhiều byte theo little endian trừ pixel ảnh RGB565 byte cao trước.

Gói lệnh gồm phiên bản 01, opcode, số thứ tự 0–255 rồi payload. Mã lệnh ở hệ hex.

| Mã | Payload |
|---|---|
| 01 | Màu chữ u16, nền u16, 1–32 byte ASCII 32–126 |
| 02 | Màu nền u16 |
| 03 | 25600 u32, CRC32 IEEE u32 của toàn bộ ảnh |
| 04 | Offset u32 liên tục từ 0 rồi dữ liệu ảnh theo hàng từ trái sang phải |
| 05 | Kết thúc ảnh, chỉ vẽ sau khi đúng độ dài và CRC |
| 06 | 0 tắt hoặc 1 bật đèn nền |
| 07 | 7 byte gồm slot, chỉ số bước từ 0, số bước 1–8, modifier HID, key 1–101, giữ 1–100, nghỉ 0–100 theo đơn vị 10 ms. Gửi theo thứ tự, chỉ lưu khi đủ |
| 08 | 0 tắt hoặc 1 bật macro |
| 09 | Ping, trả trạng thái và ACK |
| 0A | Hủy ảnh |
| 0B | Đọc A/B từ v1.0.1 |
| 0C | Một byte. Bit 0–3 bật LED trắng SW1–SW4 từ 1.0.3. Bit 4–7 bật LED cam D21–D24 từ 1.0.4. Gửi lại mỗi 300 ms khi giữ, gửi 0 khi thả hết. Bo xóa yêu cầu sau 900 ms hoặc khi mất kết nối. Phím thật vẫn điều khiển LED độc lập. Không phát macro. |
| 30 | Số byte file MCUboot đã ký u32, 512 đến 0x57000 |
| 31 | Offset u32 liên tục rồi byte file |
| 32 | Kết thúc truyền và yêu cầu chạy thử sau reset. ACK chỉ xác nhận đã ghi và yêu cầu, MCUboot sẽ xác minh sau reset |
| 33 | Xác nhận bản đang chạy |

TX bắt đầu bằng 01, tiếp theo là loại sự kiện.

| Loại | Dữ liệu tiếp theo |
|---|---|
| 80 | Số thứ tự, trạng thái 0 thành công, 1 sai gói, 2 sai giá trị, 3 bận hoặc lỗi I/O, 4 sai offset, 5 sai CRC, 6 chưa hỗ trợ |
| 81 | Slot 0–3 cho SW1–4, 4 cho nhấn núm, tiếp theo 1 nhấn hoặc 0 nhả |
| 82 | Slot 5 trái và FF, slot 6 phải và 01. Hai chuyển pha mỗi sự kiện |
| 84 | Trạng thái A bit 1 và B bit 0 (1 là đóng), số cạnh A, B, số lần đổi đồng thời, mỗi bộ đếm u16 từ lúc bật bo |
| 83 | Ba byte đã xác nhận, macro bật, đèn bật, sau đó chuỗi phiên bản ASCII |

Ví dụ 01 01 07 FF FF 00 00 68 69 hiển thị hi trắng trên đen. ACK là 01 80 07 00.
Nếu mất ACK, kết nối lại và gửi từ đầu. Không có lệnh BLE phát trực tiếp HID.
