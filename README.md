# 🐍 피클의 숲 DS — Python ctypes 팩

`모여봐요 피클의 숲 DS v1.1.1` 의 **순수 C99 코어**(game.c / gfx.c / render.c / ui.c, 조합(Johab) 4KB 한글 폰트 포함)를
공유 라이브러리(`.so` / `.dll`)로 빌드하고, 파이썬이 `ctypes` 로 불러서 돌리는 팩입니다.
파이썬은 화면 창·키보드/마우스·세이브 파일만 담당하고, 게임 로직·렌더링은 DSi 버전과 **똑같은 C 코드**가 합니다.

## 한 줄 실행

```bash
python play_forest.py
```

- 외부 패키지 **0개** (표준 라이브러리 `ctypes` + `tkinter` + `zlib` + `struct` 만 사용)
- 창 없이 자동 테스트 + 스크린샷 PNG 저장:

```bash
python3 play_forest.py --headless-test frames
```

## ctypes 동작 원리 (3줄)

1. `zig cc` 로 C99 코어를 `libpickleforest.so` (Linux) / `pickleforest.dll` (Windows) 로 빌드한다.
2. 파이썬에서 `lib = ctypes.CDLL("libpickleforest.so")` 로 열고, `pf_init()` → `pf_set_input(키, 터치)` → `pf_step()` 를 60Hz 로 부른다.
3. `pf_top_rgb()` / `pf_bot_rgb()` 가 돌려주는 `256×192` RGB 픽셀 포인터를 `ctypes.string_at()` 으로 복사해 tkinter 창에 2배(512×384)로 띄운다.

```python
lib = ctypes.CDLL("libpickleforest.so")                # 라이브러리 열기
lib.pf_init()                                          # 게임 초기화
lib.pf_set_input(keys, touch_down, tx, ty)             # 이번 프레임 입력
lib.pf_step()                                          # 60Hz 한 프레임 진행 + 상/하단 렌더
rgb = ctypes.string_at(lib.pf_top_rgb(), 256*192*3)    # 상단 화면 픽셀 꺼내기
```

## 조작키

| 컴퓨터 키 | DS 버튼 |
|---|---|
| 방향키 / `W` `A` `S` `D` | 십자키 (이동) |
| `Z` / `Enter` / `Space` | A (말 걸기·확인) |
| `X` / `Esc` | B (닫기·취소) |
| `C` | X (가방) |
| `V` | Y (도감) |
| `Shift` | START |
| `BackSpace` | SELECT |
| `Q` / `E` | L / R |
| **하단 화면 마우스 클릭·드래그** | DS 터치 (버튼·선택지·낚시) |

## 세이브 파일 (크로스 세이브)

- `play_forest.py` 와 같은 폴더의 `pickle_forest.sav` 를 **자동 로드**(타이틀의 `이어하기`)하고, 게임이 저장을 요청하거나(챕터 진행·HUD `저장` 버튼) 창을 닫을 때 **자동 저장**합니다.
- 세이브 형식은 DSi 실기와 **완전히 동일**합니다 (`PKFR` v2, 160바이트, CRC32). v1.0.0 세이브(120바이트)도 자동 이전됩니다.
- 옆에 `trevor_pet.sav` (TREVOR PET DS, 336바이트 `TRVP` v3)가 있으면 **읽기 전용**으로 자동 연동되어 타이틀에 반려동물 배지가 붙습니다. (DSi ↔ PC 세이브 복사만 하면 그대로 이어서 플레이!)

## 직접 다시 빌드하기 (zig cc)

```bash
bash build_lib.sh
```

안에서 실행되는 명령은 이 두 줄입니다 (소스는 `c_src/` — `pickle-forest-ds` 원본은 건드리지 않습니다):

```bash
zig cc -std=c99 -O2 -Wall -Wextra -Werror -shared -fPIC -target x86_64-linux-gnu   -o libpickleforest.so c_src/forest_py_api.c c_src/game.c c_src/gfx.c c_src/render.c c_src/ui.c
zig cc -std=c99 -O2 -Wall -Wextra -Werror -shared          -target x86_64-windows-gnu -o pickleforest.dll  c_src/forest_py_api.c c_src/game.c c_src/gfx.c c_src/render.c c_src/ui.c
```

## C ABI 한눈에 보기 (`forest_py_api.c`)

| 함수 | 하는 일 |
|---|---|
| `pf_init()` | 게임 초기화 + 타이틀 첫 프레임 준비 |
| `pf_set_input(keys, touch_down, tx, ty)` | 눌린 DS 키 비트 + 하단 터치 좌표 (touch_down=1 이면 손가락이 닿아 있는 상태) |
| `pf_step()` | 60Hz 한 프레임 진행 + 상/하단 렌더링 |
| `pf_top_fb()` / `pf_bot_fb()` | `256×192` `uint32_t*` (0xFFRRGGBB) |
| `pf_top_rgb()` / `pf_bot_rgb()` | `256×192` RGB888 바이트 포인터 |
| `pf_save_size()` / `pf_save_dump(out, cap)` / `pf_save_load(data, len)` | `pickle_forest.sav` 내보내기·읽기 (파일 쓰기는 파이썬이 함) |
| `pf_take_save(out, cap)` | 게임이 요청한 저장(진행 저장·수동 저장) 꺼내기 |
| `pf_load_pet_save(data, len)` / `pf_pet_badge()` | `trevor_pet.sav` 읽기 전용 연동 + 배지 문구 |
| `pf_version()` | `"v1.1.1"` |
| `pf_state()` / `pf_bot_mode()` / `pf_chapter()` / `pf_px()` / `pf_py()` / `pf_coins()` / `pf_save_loaded()` / `pf_pet_linked()` | 상태 확인용 |
| `pf_set_rng(seed)` | RNG 씨앗 지정 (재현/테스트용) |

## Windows 에서 한 줄로 `.exe` 만들기

Windows PC 에 파이썬과 PyInstaller 가 있으면, `pickleforest.dll` 과 `play_forest.py` 가 있는 폴더에서:

```bash
pyinstaller --onefile --noconsole --add-binary "pickleforest.dll;." play_forest.py
```

`dist\play_forest.exe` 하나로 실행됩니다. (`play_forest.py` 는 PyInstaller 가 풀어 주는 `sys._MEIPASS` 폴더를 먼저 보고 `.dll` 을 찾고, 세이브 `pickle_forest.sav` 는 `.exe` 옆에 저장합니다.)

## 파일 목록

```
pickle-forest-py/
├── play_forest.py        # 파이썬 실행기 + --headless-test
├── libpickleforest.so    # Linux x86_64 공유 라이브러리 (zig cc)
├── pickleforest.dll      # Windows x86_64 공유 라이브러리 (zig cc 크로스 컴파일)
├── build_lib.sh          # 다시 빌드하기
├── README.md
└── c_src/                # pickle-forest-ds v1.1.1 C99 소스 복사본 + forest_py_api.c (C ABI 래퍼)
```
