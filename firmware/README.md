# Build ThanhPad

## Kiểm tra viền màn hình

Bản 1.0.2 tự kiểm tra lần đầu nếu chưa lưu phiên bản kiểm tra hiện tại trong `pad/panel`. Để chạy lại,
giữ núm encoder khi bật nguồn đến khi thấy khung trắng rồi thả ra.
Kiểm tra cả bốn cạnh của khung trắng dày 1 pixel trong 10 giây.
Trong 10 giây tiếp theo, toàn màn hình phải đen đều đến sát mép.
Sau đó bo hiển thị chữ và bắt đầu quảng bá BLE, khởi động bàn phím USB.

## Môi trường build

Chạy từ thư mục gốc. Máy này có NCS 3.4.3 ở /var/tmp/thanh-ncs/v3.4.3 và
toolchain ~/ncs/toolchains/197d1ad490. Đổi NRF_HELLO_SDK và NRF_HELLO_TOOLCHAIN
nếu chuyển sang máy khác. Thư mục /var/tmp có thể bị hệ thống dọn.

### macOS

Đã build được trên macOS 27 (Apple silicon) với NCS 3.4.3. Tải `nrfutil`, cài
toolchain (macOS luôn đặt ở /opt/nordic/ncs, lần đầu hỏi mật khẩu máy), rồi lấy SDK.
Đặt repo ở đường dẫn không có dấu cách, nếu không bước devicetree báo lỗi.

```sh
nrfutil install toolchain-manager
nrfutil toolchain-manager install --ncs-version v3.4.3
nrfutil toolchain-manager launch --ncs-version v3.4.3 -- west init -m https://github.com/nrfconnect/sdk-nrf --mr v3.4.3 ~/ncs/v3.4.3
cd ~/ncs/v3.4.3 && nrfutil toolchain-manager launch --ncs-version v3.4.3 -- west update --narrow -o=--depth=1
export NRF_HELLO_SDK=~/ncs/v3.4.3
export NRF_HELLO_TOOLCHAIN=$(nrfutil toolchain-manager list | awk '/v3.4.3/{print $NF}')
export PAD_KEY=/đường/dẫn/tới/pad.pem
```

Sau đó chạy các lệnh build ở dưới như trên Linux. `package.py` cần
`pip install cryptography`.

Khóa ký hiện có trong **firmware/.keys/pad.pem**. Sao lưu riêng và giữ bí mật,
không đưa .keys vào Git hoặc vào APK. public.pem là khóa công khai khớp với MCUboot.
PAD_KEY có thể trỏ tới file khóa riêng khác, kèm public.pem cùng thư mục.
Chỉ với dự án mới chưa có khóa, tạo một cặp mới bằng lệnh sau. Không thay
khóa khi muốn cập nhật bo đã phát hành bằng OTA.

```sh
mkdir -p -m 700 firmware/.keys
test ! -e firmware/.keys/pad.pem && openssl ecparam -name prime256v1 -genkey -noout -out firmware/.keys/pad.pem
openssl ec -in firmware/.keys/pad.pem -pubout -out firmware/.keys/public.pem
```

Tăng CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION trong prj.conf cho mỗi bản mới.
Build boot và app cùng cấu hình phân vùng rồi kiểm tra chữ ký và đóng gói
bằng Python 3 có cryptography. Nếu đổi khóa hãy build sạch cả hai thư mục
build-boot và build. Không dùng file UF2 cũ còn sót trong build/zephyr.

```sh
python3 firmware/build.py --boot
python3 firmware/build.py
python3 firmware/package.py
bash android/build.sh
```

APK dùng JDK 11, Android Build Tools 33.0.2 và platform 33. Đặt PAD_TOOLS
trỏ tới thư mục chứa aapt, d8, zipalign, apksigner, PAD_ANDROID_JAR tới
android.jar. Máy này dùng bản tải trong /tmp/pad-sdk, có thể mất sau reboot.
Chữ ký Android debug riêng biệt với khóa ký firmware. VID/PID USB thử nghiệm
cần thay bằng cặp đã cấp trước khi phân phối.

| Flash | Mục đích |
|---|---|
| 00000–25FFF | MBR và S140 v6 gốc |
| 26000–37FFF | MCUboot |
| 38000–8FFFF | Slot chính 352 KiB gồm header 512 byte |
| 90000–E7FFF | Slot cập nhật 352 KiB |
| E8000–EBFFF | Scratch 16 KiB |
| EC000–F3FFF | Settings, ghép đôi và macro |
| F4000–FFFFF | UF2 gốc |

File cài đặt ghi từ 0x26000 đến hết ứng dụng đã ký, làm tròn lên 256 byte.
Gói này không xóa trạng thái swap cũ. File OTA chỉ ghi vào slot
phụ. MCUboot xác thực ứng dụng và thực hiện swap có khả năng revert.
Các kiểm tra trên máy gồm build, kiểm tra khóa và chữ ký, cùng hai bài sau.

```sh
gcc -std=c11 -Wall -Werror -fsanitize=undefined -Ifirmware/src tests/protocol.c firmware/src/protocol.c -o /tmp/checkpad
/tmp/checkpad
python3 tests/browser.py
python3 tests/simulator.py
python3 tests/link.py
```

Hai bài dùng trình duyệt tìm Chrome theo thứ tự: biến PAD_CHROME, `google-chrome`
hoặc `chromium` trong PATH, rồi Google Chrome trong /Applications. Trên máy macOS
đã thử, Google Chrome bản cài thường không trả kết quả ở chế độ không giao diện.
Dùng chrome-headless-shell thì cả hai bài qua.

```sh
npx @puppeteer/browsers install chrome-headless-shell@stable --path /tmp/pad-chrome
PAD_CHROME=$(echo /tmp/pad-chrome/chrome-headless-shell/*/*/chrome-headless-shell) python3 tests/simulator.py
```
