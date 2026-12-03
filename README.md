# USB2BLE Keyboard (ESP32-S3)

유선 USB 키보드를 BLE 키보드로 바꿔 아이패드에 연결하는 펌웨어.

*ESP32-S3 firmware that turns a wired USB keyboard into a Bluetooth LE (HID over GATT) keyboard, e.g. for an iPad.*

제작기: [유선 USB 키보드를 블루투스 키보드로 바꾸기 (ESP32-S3)](https://shwang.dev/maker/2026/12/03/usb-keyboard-to-ble-esp32s3.html)

- 프레임워크: ESP-IDF v5.4.5 (v5.3 이상), Bluedroid BLE, 컴포넌트 `usb_host_hid`·`led_strip`
- 상태: **실기 테스트 완료** (2026-12-03, 소형 한국어 USB 키보드 + iPad): 타이핑, 한/영(Caps Lock), Num Lock 토글, 재부팅 후 자동 재연결 확인

## 구조

키보드가 보내는 8바이트 입력 리포트를 변환 없이 BLE로 그대로 전달하므로 코드가 단순하고 지연이 거의 없습니다. 아이패드의 Caps Lock LED 상태는 반대 방향으로 키보드에 전달됩니다.

```mermaid
flowchart LR
    KBD[USB 키보드] -- "키 입력 8B" --> USB
    subgraph S3["ESP32-S3 (N16R8)"]
        USB["usb_kbd.c<br/>USB 호스트"] -- on_usb_report --> MAIN["main.c<br/>콜백 연결·상태 판단"]
        MAIN -- ble_kbd_send --> BLE["ble_kbd.c<br/>BLE HID 장치"]
        BLE -. on_ble_leds .-> MAIN
        MAIN -. usb_kbd_set_leds .-> USB
        MAIN --> LED["status_led.c<br/>GPIO48"]
    end
    BLE -- "BLE HID" --> IPAD[iPad]
    IPAD -. "Caps Lock LED 1B" .-> BLE
    USB -. "LED 1B" .-> KBD
```

- 실선: 키 입력 리포트 (키보드 → iPad)
- 점선: Caps Lock LED (iPad → 키보드)
- USB 모듈과 BLE 모듈은 서로를 모르고, `main.c`가 콜백으로만 연결합니다.

### 프로젝트 구조

```
usb2ble-kbd/
├── CMakeLists.txt          # ESP-IDF 프로젝트 정의
├── sdkconfig.defaults      # 기본 설정 (BLE, HID, 16MB flash, 80MHz)
├── dependencies.lock       # 컴포넌트 버전 고정 (커밋)
├── main/
│   ├── CMakeLists.txt      # 소스 등록, bt/esp_hid/nvs_flash 의존
│   ├── idf_component.yml   # usb_host_hid, led_strip
│   ├── main.c
│   ├── usb_kbd.c / .h
│   ├── ble_kbd.c / .h
│   └── status_led.c / .h
└── README.md
```

| 파일 | 역할 |
|---|---|
| `main/main.c` | 초기화, 상태 LED 갱신 |
| `main/usb_kbd.c` | USB 호스트: 키보드를 boot protocol로 읽기, Caps Lock LED 전달 |
| `main/ble_kbd.c` | BLE HID 키보드: 광고·페어링(Just Works)·리포트 전송 |
| `main/status_led.c` | GPIO48 WS2812 상태 표시 |

상태 LED: **파랑 깜빡임** = 아이패드 연결 대기 / **노랑** = 아이패드 연결됨, 키보드 없음 / **초록** = 사용 가능

---

## 하드웨어

| 항목 | 내용 |
|---|---|
| 보드 | ESP32-S3-WROOM-1 **N16R8** 개발보드 (CH343P + 네이티브 USB, USB-C 2개) |
| 키보드 연결 | **USB-A 소켓을 핀에 직접 배선** (아래 배선표). 보드의 "USB & OTG" USB-C 포트는 쓰지 않음 |
| 업로드·로그 | "USB to Serial"(CH343P) 포트 + 데이터용 USB-C 케이블 |
| 전원 | 18650/리포 배터리 → 충전·부스트 모듈(5.0~5.1V) → 스위치 → 5Vin 핀 + USB-A VBUS |
| 상태 LED | GPIO48 WS2812 |
| 납땜 개조 | 없음 (USB-OTG 패드 납땜 불필요) |

사용 금지 핀: GPIO35~37 (옥탈 PSRAM), GPIO0·3·45·46 (스트래핑)

**포트 위치**: USB-C 단자를 아래로 두고 볼 때 왼쪽 = USB & OTG(사용 안 함), **오른쪽 = USB to Serial(CH343P, 업로드·로그)**. CH343P 칩은 오른쪽 포트 바로 위의 작은 정사각형 칩입니다.

### 배선

```
배터리 ─ 충전·부스트 모듈 (B+/B−, 출력 5.0~5.1V로 조정)
           OUT+ ──[스위치]──┬── 보드 5Vin     (보드 전원)
                            └── USB-A VBUS    (키보드 전원)
           OUT− ────────────┬── 보드 GND
                            └── USB-A GND
USB-A D− ─────────────────── GPIO19
USB-A D+ ─────────────────── GPIO20
```

| USB-A 소켓 | 연결 |
|---|---|
| VBUS | 부스트 OUT+ (스위치 뒤, 5Vin과 같은 지점) |
| D− | GPIO19 |
| D+ | GPIO20 |
| GND | 보드 GND (부스트 OUT−와 공통) |

- USB-A 소켓 핀 순서는 한 줄로 **VBUS → D− → D+ → GND**이며, 바깥 두 개가 전원입니다. 키보드를 꽂기 전에 VBUS–GND 사이가 5.0~5.1V인지 멀티미터로 확인하세요. D+/D−가 바뀌면 인식만 안 되지만, VBUS/GND가 바뀌면 키보드가 망가질 수 있습니다.
- D+/D− 선은 짧게(10cm 이내), 나란히 붙이거나 살짝 꼬아 둡니다.
- 스위치는 부스트 **출력 쪽**에 답니다. 꺼 둔 상태에서도 모듈 USB-C로 충전됩니다.
- **왼쪽("USB & OTG") USB-C 포트에는 아무것도 꽂지 마세요.** GPIO19/20을 USB-A 소켓과 공유합니다.
- 5Vin 핀은 다이오드(D3) 뒤라 **입력 전용**입니다. CH343P 케이블로만 전원을 넣으면 5Vin(= USB-A VBUS)에 5V가 없어 키보드가 켜지지 않습니다. 개발 중에도 배터리 스위치를 켜 두세요(CH343P 케이블과 동시에 연결해도 됨).
- 대안: USB-C→USB-A OTG 젠더로 "USB & OTG" 포트를 쓸 수도 있습니다. 이 경우 OTG 포트 VBUS로 5V가 나와야 하므로 보드의 USB-OTG 점퍼가 연결돼 있어야 하고, 두 포트가 붙어 있어 케이블형 OTG가 필요합니다.

---

## 1. 개발 환경 설치 (macOS, 한 번만)

ESP-IDF Installation Manager(`eim`)로 설치합니다. 검증된 버전: **ESP-IDF v5.4.5** (요구 사항: v5.3 이상).

**변경 범위**: Homebrew로 의존 패키지와 eim을 설치하고(Homebrew 영역에만 설치), ESP-IDF와 툴체인은 사용자 폴더(`~/.espressif` 등)에만 설치합니다. OS 설정이나 다른 Python 환경은 바뀌지 않습니다.

**① 의존 패키지 설치** ([ESP-IDF macOS 설치 문서](https://docs.espressif.com/projects/esp-idf/en/latest/get-started/macos-setup.html) 기준, Python 3.10 이상 필요)

```bash
brew install libgcrypt glib pixman sdl2 libslirp dfu-util cmake python
```

**② eim 설치** (Homebrew로 설치하면 `brew upgrade`로 쉽게 업데이트됩니다)

```bash
brew tap espressif/eim
brew install eim                 # CLI
# brew install --cask eim-gui    # GUI 앱을 원하면
```

Homebrew를 쓰지 않으면 Espressif 다운로드 페이지에서 macOS용 설치 파일을 받을 수도 있습니다([EIM 문서](https://docs.espressif.com/projects/idf-im-ui/en/latest/) 참고).

**③ ESP-IDF 설치**

```bash
eim install -i v5.4.5 -t esp32s3
```

- `-i` = 버전, `-t` = 대상 칩. (`-p`는 설치 경로 옵션이므로 버전에 쓰지 않습니다.)
- 설치 상태 확인: `eim list`, 설정 파일: `~/.espressif/tools/eim_idf.json`

새 터미널을 열 때마다 환경을 불러옵니다 (eim이 설치 후 알려 준 activation 명령, 또는):

```bash
eim shell        # 환경이 적용된 셸 열기
```

`idf.py: command not found`가 나오면 환경을 아직 불러오지 않은 것입니다.

### VS Code를 쓸 경우 (선택)

1. **ESP-IDF** 확장(Espressif)을 설치합니다. 확장이 `~/.espressif/tools/eim_idf.json`을 읽어 eim으로 설치한 버전을 자동으로 찾습니다.
2. 프로젝트 폴더를 열고 `Cmd+Shift+P` → **ESP-IDF: Select Current ESP-IDF Version** → v5.4.5
3. **ESP-IDF: Set Espressif Device Target** → `esp32s3` → USB to UART bridge
4. **ESP-IDF: Select Port to Use** → CH343P 포트, 하단 상태바의 Flash method는 **UART**
5. 하단 상태바 버튼: 🔧 빌드, ⚡ 플래시, 🖥 모니터, 🔥 빌드·플래시·모니터 한 번에
6. "Select a Kit" 창이 뜨면 Microsoft CMake Tools 확장의 창입니다. `[Unspecified]`를 고르고 이 워크스페이스에서는 CMake Tools를 비활성화하세요.

## 2. 빌드

```bash
git clone https://github.com/suhwanhwang/usb2ble-kbd.git
cd usb2ble-kbd
idf.py set-target esp32s3     # 클론 후 처음 한 번 (build/와 sdkconfig 생성)
idf.py build
```

- ⚠️ **`set-target`을 빼먹지 마세요.** `sdkconfig`는 Git에 올리지 않으므로, 새로 클론한 뒤 바로 빌드하면 기본값인 **ESP32(esp32)**로 설정돼 S3 보드에서 동작하지 않습니다. `sdkconfig`에 `CONFIG_IDF_TARGET="esp32"`가 보이거나 `dependencies.lock`의 `target`이 `esp32`로 바뀌었다면 `idf.py set-target esp32s3`를 다시 실행하세요.
- 첫 빌드 때 `usb_host_hid`, `led_strip` 컴포넌트를 `managed_components/`에 자동으로 내려받습니다.
- 설정은 `sdkconfig.defaults`가 기준입니다. 값을 바꾸려면 `idf.py menuconfig`를 쓰거나, `sdkconfig.defaults`를 고친 뒤 `sdkconfig`를 지우고 다시 빌드합니다.

### 자주 쓰는 명령

| 명령 | 하는 일 |
|---|---|
| `idf.py build` | 빌드 |
| `idf.py -p PORT flash` | 업로드 |
| `idf.py -p PORT monitor` | 시리얼 로그 보기 (종료 `Ctrl + ]`) |
| `idf.py -p PORT flash monitor` | 업로드 후 바로 로그 |
| `idf.py menuconfig` | 설정 변경 |
| `idf.py fullclean` | 빌드 폴더 삭제 |
| `idf.py -p PORT erase-flash` | 플래시 전체 삭제 (페어링 정보 포함) |

## 3. 보드에 올리기 (플래시)

별도 USB to Serial 어댑터는 필요 없습니다 (보드에 CH343P 내장).

1. 데이터용 USB-C 케이블로 보드의 **"USB to Serial"(CH343P) 포트**를 Mac에 연결합니다. (왼쪽 "USB & OTG" 포트 아님: 그 포트는 GPIO19/20을 USB-A 소켓과 공유하고, 펌웨어가 USB 호스트로 씀)
2. 포트 이름 확인:
   ```bash
   ls /dev/cu.*
   ```
   `/dev/cu.usbmodem…` 또는 `/dev/cu.wchusbserial…` 형태로 보입니다.
   안 보이면 케이블이 충전 전용인지 먼저 확인하고, 그래도 없으면 WCH 공식 CH34x macOS 드라이버를 설치하세요.
3. 플래시:
   ```bash
   idf.py -p /dev/cu.usbmodemXXXX flash
   ```
4. 연결이 안 되면: **BOOT 버튼을 누른 채 RST를 눌렀다 떼고**, BOOT를 뗀 뒤 다시 flash.

## 4. 모니터링 (시리얼 로그)

```bash
idf.py -p /dev/cu.usbmodemXXXX monitor             # 보드를 리셋하고 로그 보기
idf.py -p /dev/cu.usbmodemXXXX monitor --no-reset  # 리셋 없이 지금 상태 그대로 보기
```

- 종료: `Ctrl + ]`. 모니터가 포트를 잡고 있으면 flash가 `Could not exclusively lock port`로 실패하니 먼저 종료하세요(`flash monitor`나 VS Code 🔥 버튼은 알아서 처리).
- 케이블을 뽑으면 `Waiting for the device to reconnect`가 나오고, 다시 꽂으면 자동으로 이어집니다.
- 모니터를 열면 기본적으로 보드가 리셋됩니다. 이미 실행 중인 상태(예: 딥 슬립 직전, 문제 재현 중)를 보려면 `--no-reset`을 쓰세요.
- CH343P 케이블만으로는 키보드(USB-A VBUS)에 전원이 들어가지 않으니, 키보드까지 테스트할 때는 배터리 스위치를 켜 두세요.

주요 로그:

| 로그 | 의미 |
|---|---|
| `main: started (sleep after 600 s idle / 180 s unconnected)` | 부팅 완료, 딥 슬립 타이머 설정 |
| `ble_kbd: advertising` | iPad 연결 대기 (LED 파랑 깜빡임) |
| `ble_kbd: connected` / `paired/encrypted` | iPad 연결·암호화 완료 |
| `ble_kbd: conn params ...` | 연결 간격·slave latency·timeout (iPad는 보통 15ms, latency 4로 바꿈) |
| `usb_kbd: keyboard attached (iface 0)` | 키보드 인식 (LED 초록) |
| `usb_kbd: LEDs -> keyboard: 0x..` | 키보드로 보낸 LED 상태 (Num Lock은 펌웨어가 관리) |
| `main: deep sleep (...)` | 딥 슬립 진입 (스위치를 껐다 켜거나 RST로 깨움) |

## 5. 연결 (단계별 확인)

나눠서 확인하면 문제가 USB 쪽인지 BLE 쪽인지 바로 구분할 수 있습니다.

1. **BLE 확인**: 업로드 후 LED **파랑 깜빡임** + 로그 `advertising`.
2. **페어링**: 아이패드 **설정 → 블루투스 → "USB2BLE Keyboard"** 선택 → LED **노랑**.
3. **배터리 전원 켜기**: 스위치를 켜고 USB-A 소켓 VBUS–GND가 5.0~5.1V인지 확인.
4. **키보드 연결**: USB-A 소켓에 키보드를 꽂기 → LED **초록** + 로그 `keyboard attached`.
5. **타이핑 확인**: 아이패드 메모 앱에서 입력. Num Lock 표시등이 켜져 있으면 키보드의 Num Lock 키로 끕니다.

정상 로그 예:
```
I (xxx) ble_kbd: advertising
I (xxx) usb_kbd: keyboard attached (iface 0)
I (xxx) ble_kbd: connected
I (xxx) ble_kbd: paired/encrypted
I (xxx) usb_kbd: ignoring HID iface 1 (subclass 0, proto 0)   ← 멀티미디어 키 인터페이스, 정상
I (xxx) usb_kbd: LEDs -> keyboard: 0x00 (num lock off)
```

첫 페어링 때 `E BT_GATT: ... GATT_INSUF_AUTHENTICATION`과 `W BT_SMP: FOR LE SC LTK IS USED INSTEAD OF STK`가 찍힐 수 있습니다. iPad가 암호화 전에 HID 설정을 쓰려다 거절당한 뒤 페어링을 시작하는 정상 과정입니다.

## 6. 코드 설명

### main.c: 초기화와 연결

세 모듈을 초기화하고 콜백으로 이어 주기만 합니다.

1. `nvs_flash_init()`: BLE 본딩 키가 NVS에 저장되므로 가장 먼저 초기화합니다. 파티션이 깨졌거나 버전이 다르면 지우고 다시 만듭니다.
2. `status_led_init()`: LED 태스크 시작
3. `ble_kbd_init(DEVICE_NAME, on_ble_leds)`: BLE 키보드 시작, LED 변경 콜백 등록
4. `usb_kbd_init(on_usb_report, on_usb_attach)`: USB 호스트 시작, 키 입력·부착 콜백 등록

| 콜백 | 호출 시점 | 하는 일 |
|---|---|---|
| `on_usb_report` | 키를 누르거나 뗄 때마다 | `ble_kbd_send()`로 8바이트 그대로 전송 |
| `on_usb_attach` | 키보드 꽂음/뽑음 | `s_kbd_attached` 갱신 |
| `on_ble_leds` | 아이패드에서 Caps Lock 등 변경 | `usb_kbd_set_leds()`로 키보드 LED 갱신 |

메인 루프는 200ms마다 BLE 연결과 키보드 연결 여부를 보고 LED 상태(파랑/노랑/초록)를 정합니다. 키 전달은 콜백에서 즉시 처리하므로 루프 주기와 무관합니다.

**8바이트를 그대로 넘기는 이유**: USB boot 키보드 리포트는 `[수식키][예약][키코드 ×6]` 형식입니다. BLE 쪽 리포트 맵을 같은 형식으로 정의했기 때문에 키코드 변환이 필요 없습니다.

### usb_kbd.c: USB 호스트

ESP-IDF `peripherals/usb/host/hid` 예제와 같은 구조로, 태스크 3개가 나눠 맡습니다. 블로킹되는 제어 전송은 모두 앱 태스크에서만 합니다.

| 태스크 | 역할 |
|---|---|
| `usb_lib` | `usb_host_install()` 후 `usb_host_lib_handle_events()` 반복 (USB 버스 이벤트) |
| HID 백그라운드 | `hid_host_install()`이 생성. 드라이버 콜백 실행 |
| `usb_app` | 큐에서 이벤트를 꺼내 장치 열기·LED 설정 |

**키보드를 꽂으면**

1. 드라이버가 인터페이스마다 `hid_driver_cb`를 호출 → 큐에 넣기만 함 (콜백 안에서 제어 전송을 하면 드라이버 태스크가 막힘)
2. `usb_app`이 `open_hid_device()`로 장치를 엶
3. `sub_class == BOOT && proto == KEYBOARD`인 인터페이스만 키보드로 인정. 미디어 키·마우스 등 다른 인터페이스는 열기만 하고 무시
4. `set_protocol(BOOT)`: 항상 8바이트 표준 형식으로 보내게 함
5. `set_idle(0)`: 상태가 바뀔 때만 리포트 전송 (일부 키보드는 거부하므로 에러 무시)
6. `hid_host_device_start()`로 수신 시작

**키를 누르면**: `INPUT_REPORT` 이벤트에서 데이터를 읽어 앞 8바이트를 `on_usb_report`로 넘깁니다. 짧으면 0으로 채웁니다.

**키보드를 뽑으면**: 장치를 닫고 모든 키를 뗀 빈 리포트를 한 번 보냅니다. 키를 누른 채 뽑아도 아이패드에서 키가 눌린 상태로 남지 않게 하기 위함입니다.

**키보드 LED**: `usb_kbd_set_leds()`는 큐에만 넣고, `usb_app`이 `send_leds()`에서 `set_report(OUTPUT)`로 1바이트를 키보드에 보냅니다. 키보드를 꽂을 때는 LED 상태를 항상 한 번 보냅니다(0이어도). 일부 키보드가 Num Lock이 켜진 채로 시작하기 때문입니다.

**Num Lock (로컬 관리)**: 소형 키보드는 U·I·O / J·K·L / M에 숫자패드가 겹쳐 있어, 호스트가 Num Lock을 켜면 K가 "2"로 입력됩니다. iPad는 Num Lock을 관리하지 않으므로:

- `main.c`의 `on_ble_leds()`가 iPad에서 온 LED 값에서 Num Lock 비트(0x01)를 버립니다.
- `usb_kbd.c`가 Num Lock 상태(`s_num_lock`, 시작 시 꺼짐)를 직접 갖고 있습니다. 입력 리포트를 직전 리포트와 비교해 Num Lock 키(0x53)가 **새로 눌린 순간**에만 토글 이벤트를 큐에 넣습니다(누르고 있어도 한 번).
- 키보드로 보내는 값 = `호스트 LED(Num Lock 제외) | 로컬 Num Lock`. 켜지면 키보드가 해당 키를 숫자패드 키코드로 보내고, iPad는 숫자로 입력합니다.

### ble_kbd.c: BLE HID 키보드

Bluedroid 위에 `esp_hid` 컴포넌트로 HID over GATT(HOGP) 키보드를 만듭니다. HID 서비스와 특성은 `esp_hidd_dev_init()`이 리포트 맵을 보고 자동으로 생성합니다.

**초기화 순서**

1. BT 컨트롤러를 BLE 모드로 켜고 Bluedroid 활성화
2. GAP 콜백 등록, 기기 이름·광고 데이터 설정. 광고에 HID 서비스 UUID(0x1812)와 외형 '키보드'를 넣어 아이패드가 키보드 아이콘으로 표시
    - 광고 패킷은 최대 31바이트입니다. flags 3 + 외형 4 + UUID16 4 + 이름 18 = 29바이트가 되도록 송신 출력(tx power)과 선호 연결 간격은 넣지 않습니다(`include_txpower = false`, `min/max_interval = 0`). 넘치면 `BTM_BleWriteAdvData, Partial data write into ADV` 경고가 나고 이름이 잘립니다.
3. 보안: `SC_BOND` + `IO_CAP_NONE` → 화면·키패드가 없으므로 PIN 없는 Just Works 페어링, 본딩 키는 NVS에 저장
4. GATT 콜백으로 `esp_hidd_gatts_event_handler` 등록 후 `esp_hidd_dev_init()`

| HID 이벤트 | 처리 |
|---|---|
| `START` | HID 서비스 등록 완료 → 이때 광고 시작 (서비스 준비 전 연결 방지) |
| `CONNECT` | `s_connected = true` |
| `DISCONNECT` | `s_connected = false`, 광고 재시작 |
| `OUTPUT` | 아이패드가 보낸 LED 1바이트를 `on_ble_leds`로 전달 |

GAP에서는 `SEC_REQ`에 `esp_ble_gap_security_rsp(true)`로 페어링을 수락하고, `AUTH_CMPL`에서 결과를 로그로 남깁니다.

**리포트 맵 (Report ID 1)**

- 입력 8바이트: 수식키 8비트 + 예약 1바이트 + 키코드 6개 (USB boot 리포트와 동일)
- 출력 1바이트: Num/Caps/Scroll/Compose/Kana LED 5비트 + 패딩 3비트
- 키코드 범위 0~255: 흔한 예제는 0x65까지만 허용해 한/영(LANG1, 0x90)과 한자(LANG2, 0x91)가 버려집니다. 여기서는 255까지 열어 한국어 키보드 키가 그대로 전달됩니다.

전송은 `esp_hidd_dev_input_set(dev, 0, 1, report, 8)` 한 줄이며, 연결되지 않은 상태의 입력은 버립니다.

### status_led.c

WS2812 하나를 RMT로 구동합니다. 별도 태스크가 `s_state`에 따라 색을 칠하고, `main.c`는 `status_led_set()`으로 상태만 바꿉니다. 밝기는 `LED_BRIGHTNESS = 8`(0~255)로 낮게 두어 눈부심과 전력을 줄였습니다.

### 설정 파일

| 설정 (`sdkconfig.defaults`) | 이유 |
|---|---|
| `ESPTOOLPY_FLASHSIZE_16MB` | N16R8 = 플래시 16MB |
| `BT_BLUEDROID_ENABLED`, `BT_BLE_ENABLED`, `BT_GATTS_ENABLE` | Bluedroid BLE + GATT 서버 |
| `BT_BLE_42_FEATURES_SUPPORTED=y`, `BT_BLE_50_FEATURES_SUPPORTED=n` | S3 기본값(BLE 5.0)에서는 레거시 광고 API가 꺼져 있어 4.2 방식으로 되돌림 |
| `BT_HID_ENABLED`, `BT_HID_DEVICE_ENABLED` | `esp_hid` 디바이스 역할 |
| `ESP_DEFAULT_CPU_FREQ_MHZ_80` | 키 중계에는 80MHz로 충분, 전력 절감 |

`sdkconfig.defaults`는 `sdkconfig`가 없을 때만 적용됩니다. 값을 바꿨다면 `sdkconfig`를 지우고 다시 빌드하거나 `idf.py menuconfig`로 수정하세요.

## 전원 관리

- CPU 80MHz 고정 (`sdkconfig.defaults`)
- **자동 딥 슬립** (`main.c`): 연결 상태에서 키 입력 없이 10분(`IDLE_TIMEOUT_MS`), 또는 연결 없이 3분(`ADV_TIMEOUT_MS`) 지나면 딥 슬립. 잠들기 전 모든 키 해제 리포트를 보내고 LED를 끕니다.
- **깨우기**: 깨우기 소스 없음. 전원 스위치를 껐다 켜거나 RST 버튼을 누르면 부팅 후 약 1초 만에 iPad에 자동 재연결됩니다. USB 키 입력으로는 깨울 수 없습니다(딥 슬립 중 USB 호스트 꺼짐).
- **한계**: 키보드 VBUS가 5V 라인에 직접 연결돼 있어 딥 슬립 중에도 키보드·부스트 모듈·레귤레이터가 전류를 씁니다. 대기 전력을 0에 가깝게 하려면 전원 스위치나 MOSFET으로 키보드 VBUS를 차단해야 합니다.
- **측정값** (2026-12-03, 배터리 쪽, 소형 멤브레인 키보드): 사용 중 **90mA**, 딥 슬립 **5.5mA**
- 18650 (2500mAh) 기준: 계속 사용 약 23시간, 계속 슬립 약 16일, 하루 8시간 사용 + 16시간 슬립 약 2.5일

## 문제 해결

### 전원·하드웨어

| 증상 | 원인과 해결 |
|---|---|
| 배터리 스위치를 켰는데 빨간 전원 LED만 켜짐 (간헐적) | 칩이 **다운로드 모드**로 부팅됨. USB 전원이 없는 CH343이 켜지는 순간 자동 리셋 회로(Q2)가 GPIO0을 잠깐 LOW로 당김(나중에 재면 GPIO0은 3.3V). **RST 버튼**으로 복구. 빈도 줄이기: RST–GND에 47~100µF(EN 지연, 보드 기본 10µF는 부족), GPIO0–3V3에 1~2.2kΩ 풀업. 근본 해결은 Q2(또는 R7) 제거 후 업로드 시 BOOT 누르기. 확인법: 빨간불 상태에서 `esptool.py -p PORT --before no_reset chip_id`가 접속되면 다운로드 모드 |
| 딥 슬립 후 반응 없음 | 정상. 깨우기 소스가 없으므로 전원 스위치를 껐다 켜거나 RST. USB 케이블이 꽂혀 있으면 스위치로는 안 꺼지므로 RST |
| 키보드에 전원이 안 들어감 | 5Vin 핀은 다이오드(D3) 뒤라 **입력 전용**. CH343P 케이블만으로는 USB-A VBUS에 5V가 없음 → 배터리 스위치 켜기 |
| `keyboard attached` 로그가 안 나옴 | 배터리 스위치가 켜져 있는지(USB-A VBUS 5V), D+/D−가 GPIO20/19에 맞게 연결됐는지(바뀌면 인식 안 됨), 키보드 LED가 켜지는지, 왼쪽 USB-C 포트가 비어 있는지 |
| 깨어난 직후 `E HUB: Root port reset failed` | 딥 슬립 중에도 키보드에 전원이 들어가 있어 첫 리셋에 응답이 늦은 것. 곧이어 `keyboard attached`가 나오면 무시 |

### 키보드·BLE

| 증상 | 원인과 해결 |
|---|---|
| 아이패드 목록에 안 보임 | LED 파랑 깜빡임인지, 로그에 `advertising` 있는지. 3분간 연결이 없으면 딥 슬립에 들어가므로 RST |
| 페어링이 꼬임 | 아이패드에서 "이 기기 지우기" 후 `idf.py -p PORT erase-flash flash` |
| 첫 페어링 때 `GATT_INSUF_AUTHENTICATION`, `LTK IS USED INSTEAD OF STK` | 정상. iPad가 암호화 전에 HID 설정을 쓰려다 거절당한 뒤 페어링을 시작하는 과정 |
| `Partial data write into ADV` 경고 | 광고 패킷 31바이트 초과. 기기 이름을 늘렸다면 줄이거나 이름을 스캔 응답으로 옮기기 |
| K가 "2", J가 "1"처럼 숫자로 입력됨 | Num Lock이 켜짐. 키보드의 Num Lock 키로 끄기 (iPad는 Num Lock을 관리하지 않아 펌웨어가 직접 토글, 시작 시 꺼짐) |
| 한/영 전환 | 아이패드 설정 → 일반 → 키보드 → 하드웨어 키보드에서 Caps Lock/Ctrl+Space 설정 확인 |
| `ignoring HID iface 1` | 정상. 멀티미디어 키 인터페이스는 아직 지원하지 않음 |

### 개발 환경

| 증상 | 원인과 해결 |
|---|---|
| `idf.py` 명령 없음 | `eim shell` 또는 eim activation 명령으로 환경 불러오기 |
| `eim install -p v5.4.5`가 엉뚱하게 설치됨 | `-p`는 설치 경로 옵션. 버전은 `-i`: `eim install -i v5.4.5 -t esp32s3` |
| VS Code `[ChildProcessFailed] idf_tools.py export` | Output → ESP-IDF 로그 확인. `tool esp-rom-elfs has no installed versions`면 `~/.espressif/tools/python/v5.4.5/venv/bin/python3 ~/.espressif/v5.4.5/esp-idf/tools/idf_tools.py install esp-rom-elfs` 후 Reload Window |
| VS Code가 "Select a Kit" 물어봄 | Microsoft CMake Tools 확장의 창. `[Unspecified]` 선택 후 이 워크스페이스에서 CMake Tools 비활성화 (`"cmake.configureOnOpen": false`) |
| 업로드 실패 | CH343P 포트(오른쪽)인지, 데이터 케이블인지, BOOT 누른 채 RST로 다운로드 모드 진입 |
| `Could not exclusively lock port` | 모니터가 포트를 잡고 있음. 모니터 터미널에서 `Ctrl + ]` 또는 터미널 닫기 (`lsof \| grep usbmodem`로 확인) |
| 모니터에 `Waiting for the device to reconnect` | USB 연결이 끊김. 다시 꽂으면 자동 재연결, 멈추려면 `Ctrl + ]` |

## Git

`.gitignore`가 `build/`, `sdkconfig`, `managed_components/`를 제외합니다. `dependencies.lock`은 컴포넌트 버전 고정을 위해 커밋합니다.

## 다음 단계 (추후)

- 배터리 전압 측정 (B+ → 100k/100k 분압 → GPIO1~10 ADC1) + 저전압 시 딥 슬립
- BLE 연결 간격 조정으로 전력 절감
- 멀티미디어 키(iface 1, Consumer Control) 지원: 볼륨·재생 키를 BLE Consumer 리포트로 전달
- Num Lock 상태를 NVS에 저장해 재부팅 후 유지

## 라이선스

[MIT](LICENSE)
