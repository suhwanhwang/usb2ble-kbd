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

## 하드웨어

| 항목 | 내용 |
|---|---|
| 보드 | ESP32-S3-WROOM-1 **N16R8** 개발보드 (CH343P + 네이티브 USB, USB-C 2개) |
| 키보드 연결 | 위쪽 "USB & OTG" 포트 (GPIO19 D−, GPIO20 D+) + USB-C(수)→USB-A(암) OTG 젠더 |
| 업로드·로그·전원 | 아래쪽 "USB to Serial"(CH343P) 포트 + 데이터용 USB-C 케이블 |
| 상태 LED | GPIO48 WS2812 |
| 필수 개조 | **USB-OTG 패드 납땜** (OTG 포트로 키보드에 5V 공급) |
| 배터리 (선택) | 103450 리포 + 충전·부스트 모듈(5.0~5.1V 출력) → 5V0 핀 |

사용 금지 핀: GPIO35~37 (옥탈 PSRAM), GPIO0·3·45·46 (스트래핑)

---

## 1. 개발 환경 설치 (macOS, 한 번만)

ESP-IDF Installation Manager(`eim`)로 설치합니다. 검증된 버전: **ESP-IDF v5.4.5** (요구 사항: v5.3 이상).

**변경 범위**: ESP-IDF와 툴체인을 사용자 폴더(`~/.espressif` 등)에만 설치합니다. OS 설정이나 다른 Python 환경은 바뀌지 않습니다.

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

## 2. 빌드

```bash
cd usb2ble-kbd
idf.py set-target esp32s3     # 처음 한 번 (sdkconfig 생성)
idf.py build
```

첫 빌드 때 `usb_host_hid`, `led_strip` 컴포넌트를 `managed_components/`에 자동으로 내려받습니다.

### 자주 쓰는 명령

| 명령 | 하는 일 |
|---|---|
| `idf.py build` | 빌드 |
| `idf.py -p PORT flash monitor` | 업로드 후 로그 보기 (종료 `Ctrl + ]`) |
| `idf.py menuconfig` | 설정 변경 |
| `idf.py fullclean` | 빌드 폴더 삭제 |
| `idf.py -p PORT erase-flash` | 플래시 전체 삭제 (페어링 정보 포함) |

## 3. 보드에 올리기 (다운로드)

별도 USB to Serial 어댑터는 필요 없습니다 (보드에 CH343P 내장).

1. 데이터용 USB-C 케이블로 보드의 **"USB to Serial"(CH343P) 포트**를 Mac에 연결합니다. (키보드용 "USB & OTG" 포트 아님: 펌웨어가 그 포트를 USB 호스트로 쓰고, OTG 패드 납땜 후에는 PC로 5V가 역류할 수 있음)
2. 포트 이름 확인:
   ```bash
   ls /dev/cu.*
   ```
   `/dev/cu.usbmodem…` 또는 `/dev/cu.wchusbserial…` 형태로 보입니다.
   안 보이면 케이블이 충전 전용인지 먼저 확인하고, 그래도 없으면 WCH 공식 CH34x macOS 드라이버를 설치하세요.
3. 플래시 + 로그 보기:
   ```bash
   idf.py -p /dev/cu.usbmodemXXXX flash monitor
   ```
   모니터 종료: `Ctrl + ]`
4. 연결이 안 되면: **BOOT 버튼을 누른 채 RST를 눌렀다 떼고**, BOOT를 뗀 뒤 다시 flash.

## 4. 연결 (단계별 확인)

나눠서 확인하면 문제가 USB 쪽인지 BLE 쪽인지 바로 구분할 수 있습니다.

1. **BLE 확인**: 업로드 후 LED **파랑 깜빡임** + 로그 `advertising`.
2. **페어링**: 아이패드 **설정 → 블루투스 → "USB2BLE Keyboard"** 선택 → LED **노랑**.
3. **USB-OTG 패드 납땜** (OTG 포트로 키보드 5V 공급).
   ⚠️ 납땜 후에는 OTG 포트를 PC에 꽂지 말 것.
4. **키보드 연결**: C→A OTG 젠더로 "USB & OTG" 포트에 꽂기 → LED **초록** + 로그 `keyboard attached`.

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
| 업로드 실패 | CH343P 포트인지, 데이터 케이블인지, BOOT+RST로 다운로드 모드 진입 |
| `idf.py` 명령 없음 | `eim shell` 또는 activation 명령으로 환경 불러오기 |

## Git

`.gitignore`가 `build/`, `sdkconfig`, `managed_components/`를 제외합니다. `dependencies.lock`은 컴포넌트 버전 고정을 위해 커밋합니다.

## 다음 단계 (추후)

- 배터리 전압 측정 (B+ → 100k/100k 분압 → GPIO1~10 ADC1) + 저전압 시 딥 슬립
- 일정 시간 입력 없으면 딥 슬립, 버튼으로 깨우기
- BLE 연결 간격 조정으로 전력 절감
