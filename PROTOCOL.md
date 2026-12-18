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

# Liên kết của simulator

`simulator/server.py` mở cho một app ngoài trang cùng các gói ở trên qua HTTP,
chỉ trên 127.0.0.1. Mọi lệnh là POST, header Host đúng `127.0.0.1:cổng`.
App ngoài không gửi header Origin. Trình duyệt luôn gửi Origin, nên trang web
khác bị từ chối với 403. Thêm `--lan` khi chạy máy chủ thì điện thoại thật
cùng mạng Wi-Fi gọi được các đường `/link/` qua địa chỉ mạng của máy, các
đường của trang vẫn chỉ nhận từ 127.0.0.1. App nối vào bo của trang mở sau cùng. Chưa có trang
nào thì máy chủ tạo một bo không có trang.

| Đường | Gửi | Trả |
|---|---|---|
| /link/connect | Rỗng | Mã phiên 32 ký tự hex. 409 khi đã có app khác đang nối |
| /link/write | Header X-Link, thân là một gói RX 3–244 byte | Rỗng, như write response. ACK đến qua notify. 400 khi ngắn hơn 3 byte |
| /link/notify | Header X-Link, X-Wait số ms chờ tối đa (mặc định 5000, tối đa 8000) | Các gói TX nối nhau, mỗi gói đứng sau một byte độ dài. Rỗng khi hết thời gian chờ |
| /link/disconnect | Header X-Link | Rỗng |

Mã phiên sai hoặc đã hết hạn trả 404. App phải hỏi notify liên tục, im quá 15 giây
thì coi như đã ngắt. Kết nối mới bỏ ảnh và macro đang gửi dở, như firmware.
Ping trả gói 83 rồi ACK. Lệnh 0C giữ LED 900 ms. Phím và núm chỉ đến app
đang nối, bấm trước khi nối thì mất, như notify thật.

Ví dụ với curl, cổng 8765, hiện chữ hi rồi đọc ACK `04 01 80 07 00`.

```sh
L=$(curl -s -X POST http://127.0.0.1:8765/link/connect)
printf '\x01\x01\x07\xff\xff\x00\x00hi' | curl -s -X POST -H "X-Link: $L" --data-binary @- http://127.0.0.1:8765/link/write
curl -s -X POST -H "X-Link: $L" http://127.0.0.1:8765/link/notify | xxd
```
