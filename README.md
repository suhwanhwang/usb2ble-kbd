# USB2BLE Keyboard (ESP32-S3)

유선 USB 키보드를 BLE 키보드로 바꿔 아이패드에 연결하는 펌웨어.

```
키보드 ─USB─▶ ESP32-S3 (USB Host HID) ─▶ (BLE HID Device) ─BLE─▶ iPad
```

| 파일 | 역할 |
|---|---|
| `main/main.c` | 초기화, 상태 LED 갱신 |
| `main/usb_kbd.c` | USB 호스트: 키보드를 boot protocol로 읽기, Caps Lock LED 전달 |
| `main/ble_kbd.c` | BLE HID 키보드: 광고·페어링(Just Works)·리포트 전송 |
| `main/status_led.c` | GPIO48 WS2812 상태 표시 |

상태 LED: **파랑 깜빡임** = 아이패드 연결 대기 / **노랑** = 아이패드 연결됨, 키보드 없음 / **초록** = 사용 가능

---

## 1. 개발 환경 설치 (macOS, 한 번만)

**변경 범위**
- Homebrew로 `cmake`, `ninja`, `dfu-util`, `ccache`를 설치합니다 (Homebrew 영역에만 설치, OS 설정 변경 없음).
- ESP-IDF 소스는 `~/esp/esp-idf`, 컴파일러 등 도구는 `~/.espressif`에만 설치됩니다. 다른 Python·프로젝트에 영향 없음 (전용 가상환경 사용).
- 지우려면 두 폴더를 삭제하면 끝.

```bash
brew install cmake ninja dfu-util ccache

mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.6 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32s3
```

새 터미널을 열 때마다 환경을 불러옵니다 (현재 터미널 세션에만 적용):

```bash
. ~/esp/esp-idf/export.sh
```

> 편하게 쓰려면 `~/.zshrc`에 `alias get_idf='. ~/esp/esp-idf/export.sh'`를 추가하고 `get_idf`로 호출.
> VS Code를 쓰면 "ESP-IDF" 확장으로 같은 설치를 GUI로 할 수도 있습니다.

## 2. 빌드

```bash
cd usb2ble-kbd
idf.py set-target esp32s3     # 처음 한 번 (sdkconfig 생성)
idf.py build
```

첫 빌드 때 `usb_host_hid`, `led_strip` 컴포넌트를 자동으로 내려받습니다.

## 3. 보드에 올리기 (다운로드)

1. 보드의 **"USB to Serial"(CH343P) USB-C 포트**를 Mac에 연결합니다. (키보드용 "USB & OTG" 포트 아님)
2. 포트 이름 확인:
   ```bash
   ls /dev/cu.*
   ```
   `/dev/cu.usbmodem…` 또는 `/dev/cu.wchusbserial…` 형태로 보입니다.
   안 보이면 WCH 공식 CH34x macOS 드라이버를 설치하세요.
3. 플래시 + 로그 보기:
   ```bash
   idf.py -p /dev/cu.usbmodemXXXX flash monitor
   ```
   모니터 종료: `Ctrl + ]`
4. 연결이 안 되면: **BOOT 버튼을 누른 채 RST를 눌렀다 떼고**, BOOT를 뗀 뒤 다시 flash.

## 4. 연결

1. 보드의 **USB-OTG 패드를 납땜으로 연결** (OTG 포트로 키보드 5V 공급).
   ⚠️ 연결 후에는 OTG 포트를 PC에 꽂지 말 것.
2. 키보드를 **C→A OTG 젠더**로 "USB & OTG" 포트에 꽂기.
3. 전원(CH343 포트 또는 5V0 핀) → LED 파랑 깜빡임.
4. 아이패드 **설정 → 블루투스 → "USB2BLE Keyboard"** 선택 → 초록이면 완료.

정상 로그 예:
```
I (xxx) ble_kbd: advertising
I (xxx) usb_kbd: keyboard attached (iface 0)
I (xxx) ble_kbd: connected
I (xxx) ble_kbd: paired/encrypted
```

## 문제 해결

| 증상 | 확인 |
|---|---|
| `keyboard attached` 로그가 안 나옴 | OTG 패드 납땜, 젠더가 데이터 지원인지, 키보드 LED가 켜지는지 |
| 아이패드 목록에 안 보임 | LED 파랑 깜빡임인지, 로그에 `advertising` 있는지 |
| 페어링이 꼬임 | 아이패드에서 "이 기기 지우기" 후 `idf.py -p PORT erase-flash flash` |
| 한/영 전환 | 아이패드 설정 → 일반 → 키보드 → 하드웨어 키보드에서 Caps Lock/Ctrl+Space 설정 확인 |

## 다음 단계 (추후)

- 배터리 전압 측정 (B+ → 100k/100k 분압 → GPIO1~10 ADC1) + 저전압 시 딥 슬립
- 일정 시간 입력 없으면 딥 슬립, 버튼으로 깨우기
- BLE 연결 간격 조정으로 전력 절감
