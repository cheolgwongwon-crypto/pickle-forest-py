#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
모여봐요 피클의 숲 DS v1.1.1 — Python ctypes 실행기
====================================================

DS 게임의 순수 C99 코어(game.c / gfx.c / render.c / ui.c)를 공유 라이브러리로
빌드해 두고, 파이썬은 ctypes 로 그 함수들을 부르기만 한다.
  - 외부 패키지 0개! (표준 라이브러리 ctypes + tkinter + zlib + struct 만 사용)
  - 실행:  python play_forest.py
  - 테스트(창 없이):  python3 play_forest.py --headless-test [PNG저장폴더]

ctypes 핵심 구조 (딱 이 정도면 게임이 돌아간다):
    lib = ctypes.CDLL("libpickleforest.so")               # 1. 라이브러리 열기
    lib.pf_init()                                          # 2. 게임 초기화
    lib.pf_set_input(keys, touch_down, tx, ty)             # 3. 이번 프레임 입력
    lib.pf_step()                                          # 4. 60Hz 한 프레임 진행 + 렌더
    rgb = ctypes.string_at(lib.pf_top_rgb(), 256*192*3)    # 5. 상단 화면 픽셀 꺼내기
    rgb = ctypes.string_at(lib.pf_bot_rgb(), 256*192*3)    #    하단 화면 픽셀 꺼내기
"""
import ctypes
import os
import struct
import sys
import time
import zlib

# ---------------------------------------------------------------- 상수 ----
W, H = 256, 192                # DS 한 화면 크기 (두 화면 = 256x384)
SCREEN_PIXELS = W * H
RGB_BYTES = SCREEN_PIXELS * 3
SAVE_SIZE = 160                # pickle_forest.sav v2 (v1 120바이트도 로드 가능)
PET_SAVE_SIZE = 336            # trevor_pet.sav (TRVP v3, 읽기 전용)

# NDS 키 비트 (게임의 game.h GK_* 와 동일)
GK_A = 0x0001
GK_B = 0x0002
GK_SELECT = 0x0004
GK_START = 0x0008
GK_RIGHT = 0x0010
GK_LEFT = 0x0020
GK_UP = 0x0040
GK_DOWN = 0x0080
GK_R = 0x0100
GK_L = 0x0200
GK_X = 0x0400
GK_Y = 0x0800

# 키보드 -> DS 버튼 (tkinter keysym 기준, 소문자로 정규화)
KEYMAP = {
    "Up": GK_UP, "Down": GK_DOWN, "Left": GK_LEFT, "Right": GK_RIGHT,
    "w": GK_UP, "s": GK_DOWN, "a": GK_LEFT, "d": GK_RIGHT,
    "z": GK_A, "Return": GK_A, "KP_Enter": GK_A, "space": GK_A,
    "x": GK_B, "Escape": GK_B,
    "c": GK_X,
    "v": GK_Y,
    "Shift_L": GK_START, "Shift_R": GK_START,
    "BackSpace": GK_SELECT,
    "q": GK_L, "e": GK_R,
}


# ------------------------------------------------------- 라이브러리 찾기 ----
def app_dir():
    """세이브 파일을 둘 폴더: PyInstaller .exe면 exe 옆, 아니면 이 .py 옆."""
    if getattr(sys, "frozen", False):
        return os.path.dirname(os.path.abspath(sys.executable))
    return os.path.dirname(os.path.abspath(__file__))


def find_library():
    """OS에 맞는 공유 라이브러리 파일 경로를 찾는다."""
    if os.name == "nt":
        names = ["pickleforest.dll"]
    elif sys.platform == "darwin":
        names = ["libpickleforest.dylib", "libpickleforest.so"]
    else:
        names = ["libpickleforest.so", "pickleforest.dll"]
    dirs = []
    meipass = getattr(sys, "_MEIPASS", None)   # PyInstaller --onefile 이 푸는 임시 폴더
    if meipass:
        dirs.append(meipass)
    dirs.append(app_dir())
    for d in dirs:
        for n in names:
            p = os.path.join(d, n)
            if os.path.isfile(p):
                return p
    raise FileNotFoundError(
        "공유 라이브러리를 찾을 수 없습니다 (%s).\n"
        "  - Linux: bash build_lib.sh 로 libpickleforest.so 를 만들거나\n"
        "  - Windows: pickleforest.dll 이 play_forest.py 와 같은 폴더에 있어야 합니다.\n"
        "찾아본 폴더: %s" % (", ".join(names), ", ".join(dirs)))


# ------------------------------------------------- ctypes 바인딩 (핵심!) ----
def bind_lib(path):
    lib = ctypes.CDLL(path)

    # 반환형/인자형을 정해 두면 파이썬 int 와 C 타입이 알아서 변환된다.
    lib.pf_init.argtypes = []
    lib.pf_init.restype = None

    lib.pf_set_input.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    lib.pf_set_input.restype = None

    lib.pf_step.argtypes = []
    lib.pf_step.restype = None

    lib.pf_top_rgb.restype = ctypes.POINTER(ctypes.c_uint8)   # 256*192*3 RGB 바이트
    lib.pf_bot_rgb.restype = ctypes.POINTER(ctypes.c_uint8)
    lib.pf_top_fb.restype = ctypes.POINTER(ctypes.c_uint32)   # 256*192 uint32 (0xFFRRGGBB)
    lib.pf_bot_fb.restype = ctypes.POINTER(ctypes.c_uint32)

    lib.pf_save_size.argtypes = []
    lib.pf_save_size.restype = ctypes.c_int
    lib.pf_save_dump.argtypes = [ctypes.c_void_p, ctypes.c_int]
    lib.pf_save_dump.restype = ctypes.c_int
    lib.pf_save_load.argtypes = [ctypes.c_char_p, ctypes.c_int]
    lib.pf_save_load.restype = ctypes.c_int
    lib.pf_take_save.argtypes = [ctypes.c_void_p, ctypes.c_int]
    lib.pf_take_save.restype = ctypes.c_int
    lib.pf_load_pet_save.argtypes = [ctypes.c_char_p, ctypes.c_int]
    lib.pf_load_pet_save.restype = ctypes.c_int

    lib.pf_version.restype = ctypes.c_char_p
    lib.pf_pet_badge.restype = ctypes.c_char_p
    return lib


def read_rgb(lib):
    """상/하단 화면 RGB888 바이트를 복사해 온다 (각각 147,456 바이트)."""
    top = ctypes.string_at(lib.pf_top_rgb(), RGB_BYTES)
    bot = ctypes.string_at(lib.pf_bot_rgb(), RGB_BYTES)
    return top, bot


# --------------------------------------------- 순수 파이썬 PNG/PPM 인코더 ----
def rgb_to_png(raw, w, h, level=6):
    """RGB888(raw, w*h*3바이트) -> PNG bytes (zlib + struct 만 사용, 외부 라이브러리 0).

    Tk 8.6 의 tk.PhotoImage(data=png_bytes, format="png") 에 바로 넣을 수 있는 8bit RGB PNG.
    """
    stride = w * 3
    if len(raw) != stride * h:
        raise ValueError("rgb_to_png: %d바이트가 필요하지만 %d바이트" % (stride * h, len(raw)))
    scan = bytearray()
    for y in range(h):
        scan.append(0)                              # 필터 없음 (None)
        scan += raw[y * stride:(y + 1) * stride]

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)   # 8bit RGB
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(bytes(scan), level))
            + chunk(b"IEND", b""))


def rgb_to_ppm(raw, w, h):
    """RGB888(raw, w*h*3바이트) -> 바이너리 PPM(P6) bytes.

    Tk 8.6 의 tk.PhotoImage(data=ppm_bytes, format="ppm") 에 그대로 넣는 용도.
    """
    if len(raw) != w * h * 3:
        raise ValueError("rgb_to_ppm: %d바이트가 필요하지만 %d바이트" % (w * h * 3, len(raw)))
    return b"P6\n%d %d\n255\n" % (w, h) + raw


def write_png(path, width, height, rgb):
    """RGB 바이트 -> PNG 파일 (rgb_to_png 로 인코딩, zlib + struct 만 사용)."""
    with open(path, "wb") as f:
        f.write(rgb_to_png(rgb, width, height, 9))


def combine_screens(top, bot, scale=2, gap=8):
    """상단(256x192) + 하단(256x192)을 세로로 합쳐 2배 확대한 RGB 이미지로."""
    bg = bytes((24, 26, 34)) * W

    def scale_row(row):
        out = bytearray(W * scale * 3)
        for x in range(W):
            px = row[x * 3:x * 3 + 3]
            for s in range(scale):
                o = (x * scale + s) * 3
                out[o:o + 3] = px
        return bytes(out)

    rows = []
    for img in (top, bot):
        for y in range(H):
            r = scale_row(img[y * W * 3:(y + 1) * W * 3])
            for _ in range(scale):
                rows.append(r)
        if img is top:
            g = scale_row(bg)
            for _ in range(gap):
                rows.append(g)
    return W * scale, (H * 2 * scale + gap), b"".join(rows)


def diff_pixels(a, b):
    """두 RGB 이미지에서 다른 픽셀 수."""
    n = 0
    for i in range(0, len(a), 3):
        if a[i:i + 3] != b[i:i + 3]:
            n += 1
    return n


def nonuniform_pixels(rgb):
    """한 가지 색만 칠해진 게 아닌 픽셀 수 (화면에 뭔가 그려졌는지 확인)."""
    return diff_pixels(rgb, rgb[:3] * SCREEN_PIXELS)


def make_pet_save(stage=3, level=42, form=2):
    """테스트용 trevor_pet.sav (TRVP v3, 336B) 한 개를 직접 조립한다."""
    b = bytearray(PET_SAVE_SIZE)
    b[0:4] = b"TRVP"
    struct.pack_into("<HH", b, 4, 3, PET_SAVE_SIZE)   # version 3, size 336
    b[16] = stage                                    # 0 알, 1 아기, 2 꼬마, 3 프로
    struct.pack_into("<I", b, 26, level)             # level
    b[180] = form                                    # 0 없음, 1 황금 왕, 2 사이버 420, 3 우주
    struct.pack_into("<I", b, 8, zlib.crc32(bytes(b[12:])) & 0xFFFFFFFF)
    return bytes(b)


# ------------------------------------------------------- --headless-test ----
def run_headless(outdir):
    """창 없이(tkinter 없이) .so 를 ctypes 로 열어 게임을 실제로 돌려 본다."""
    os.makedirs(outdir, exist_ok=True)
    checks = []

    def check(cond, msg):
        checks.append((bool(cond), msg))
        print(("  [PASS] " if cond else "  [FAIL] ") + msg)

    path = find_library()
    print("[headless] library:", path, "(%d bytes)" % os.path.getsize(path))
    lib = bind_lib(path)
    lib.pf_init()
    lib.pf_set_rng(0x1234567)
    total_frames = 0

    def step(n=1, keys=0, touch=0, tx=0, ty=0):
        nonlocal total_frames
        for _ in range(n):
            lib.pf_set_input(keys, touch, tx, ty)
            lib.pf_step()
            total_frames += 1

    def press_a():
        step(1, keys=GK_A)
        step(2)

    ver = lib.pf_version().decode("ascii")
    check(ver == "v1.1.1", "pf_version() == %r" % ver)
    check(lib.pf_save_size() == SAVE_SIZE, "pf_save_size() == %d" % lib.pf_save_size())
    check(lib.pf_state() == 0, "시작 상태 = 타이틀 (state 0)")

    # ---- 1) 타이틀 화면 프레임 ----
    step(3)
    top, bot = read_rgb(lib)
    nu_top, nu_bot = nonuniform_pixels(top), nonuniform_pixels(bot)
    check(nu_top > 2000 and nu_bot > 2000, "타이틀 상/하단 렌더 (비균일 픽셀 %d / %d)" % (nu_top, nu_bot))
    tw, th, trgb = combine_screens(top, bot)
    p1 = os.path.join(outdir, "01_title.png")
    write_png(p1, tw, th, trgb)
    print("  [PNG]", p1, "%dx%d" % (tw, th))

    # ---- 2) 하단 터치로 '새로 시작' -> 도착 연출 -> A 연타로 선택지 통과 ----
    step(1, touch=1, tx=44 + 168 // 2, ty=40 + 32 // 2)   # TI_NEW 버튼 중심 (128, 56)
    step(2)                                                # 손가락 떼기
    check(lib.pf_state() == 1, "타이틀에서 '새로 시작' 터치 -> 도착 연출 (state 1)")
    presses = 0
    while lib.pf_state() != 2 and presses < 200:
        press_a()
        presses += 1
    check(lib.pf_state() == 2 and lib.pf_bot_mode() == 0,
          "A 연타 %d번으로 도착 연출 통과 -> 플레이 시작" % presses)
    check(lib.pf_chapter() == 1, "챕터 1에서 시작 (chapter %d)" % lib.pf_chapter())

    # ---- 3) 입력 주입: 오른쪽으로 걷기 ----
    px0 = lib.pf_px()
    step(40, keys=GK_RIGHT)
    px1 = lib.pf_px()
    check(px1 > px0 + 20, "RIGHT 40프레임 주입 -> px %d -> %d" % (px0, px1))
    step(2)
    top, bot = read_rgb(lib)
    nu_top, nu_bot = nonuniform_pixels(top), nonuniform_pixels(bot)
    check(nu_top > 5000 and nu_bot > 2500, "월드 상/하단 렌더 (비균일 픽셀 %d / %d)" % (nu_top, nu_bot))
    tw, th, trgb = combine_screens(top, bot)
    p2 = os.path.join(outdir, "02_world.png")
    write_png(p2, tw, th, trgb)
    print("  [PNG]", p2, "%dx%d" % (tw, th))

    # 애니메이션(물결/나뭇잎 등)으로 프레임이 실제로 변하는지
    step(30)
    top2, bot2 = read_rgb(lib)
    d_anim = diff_pixels(top, top2)
    check(d_anim > 200, "30프레임 뒤 월드 화면 변화 (다른 픽셀 %d개)" % d_anim)

    # ---- 4) 하단 가방 버튼 터치 -> 가방 화면 PNG ----
    step(1, touch=1, tx=2 + 30, ty=150 + 18)   # HUD 버튼 0 (가방) 중심 (32, 168)
    step(2)
    check(lib.pf_bot_mode() == 4, "HUD 가방 버튼 터치 -> 가방 화면 (bot_mode %d)" % lib.pf_bot_mode())
    top, bot = read_rgb(lib)
    check(nonuniform_pixels(bot) > 1500, "가방 화면 렌더 (비균일 픽셀 %d)" % nonuniform_pixels(bot))
    tw, th, trgb = combine_screens(top, bot)
    p3 = os.path.join(outdir, "03_bag.png")
    write_png(p3, tw, th, trgb)
    print("  [PNG]", p3, "%dx%d" % (tw, th))
    step(1, keys=GK_B)   # B 로 가방 닫기
    step(2)
    check(lib.pf_bot_mode() == 0, "B 로 가방 닫기 -> HUD")

    # ---- 5) pickle_forest.sav dump/load 왕복 ----
    buf = ctypes.create_string_buffer(SAVE_SIZE)
    n = lib.pf_save_dump(buf, SAVE_SIZE)
    dumped = buf.raw[:n]
    check(n == SAVE_SIZE and dumped[:4] == b"PKFR" and dumped[4] == 2,
          "pf_save_dump -> %d바이트, magic PKFR, v2" % n)
    bad = bytearray(dumped)
    bad[40] ^= 0x55
    check(lib.pf_save_load(bytes(bad), SAVE_SIZE) == 0, "손상된 세이브(CRC 불일치)는 거부")
    check(lib.pf_save_load(dumped, SAVE_SIZE) == 1, "pf_save_load -> 성공")
    check(lib.pf_save_loaded() == 1, "save_loaded == 1")
    buf2 = ctypes.create_string_buffer(SAVE_SIZE)
    n2 = lib.pf_save_dump(buf2, SAVE_SIZE)
    check(n2 == SAVE_SIZE and buf2.raw[:n2] == dumped, "dump -> load -> 재dump 바이트 동일 (왕복 검증)")

    # 새 게임(새 프로세스처럼 pf_init)에 세이브 로드 -> 타이틀 '이어하기'로 진입
    lib.pf_init()
    lib.pf_set_rng(0x1234567)
    check(lib.pf_save_loaded() == 0, "pf_init 후에는 저장 없음 상태")
    check(lib.pf_save_load(dumped, SAVE_SIZE) == 1 and lib.pf_save_loaded() == 1,
          "새 게임에 세이브 로드 성공")
    step(2)
    step(1, touch=1, tx=44 + 168 // 2, ty=78 + 32 // 2)   # TI_CONT 버튼 중심 (128, 94)
    step(2)
    check(lib.pf_state() == 2 and lib.pf_bot_mode() == 0, "타이틀 '이어하기' 터치 -> 저장된 월드로 진입")

    # ---- 6) 게임이 스스로 요청한 세이브(HUD 저장 버튼) 꺼내기 ----
    step(1, touch=1, tx=2 + 3 * (60 + 4) + 30, ty=150 + 18)   # HUD 버튼 3 (저장) 중심 (224, 168)
    step(2)
    tbuf = ctypes.create_string_buffer(SAVE_SIZE)
    got = lib.pf_take_save(tbuf, SAVE_SIZE)
    check(got == SAVE_SIZE and tbuf.raw[:4] == b"PKFR",
          "HUD 저장 버튼 -> pf_take_save 가 %d바이트 반환" % got)
    check(lib.pf_take_save(tbuf, SAVE_SIZE) == 0, "꺼낸 세이브는 한 번만 (두 번째 호출 0)")

    # ---- 7) TREVOR PET DS 세이브 연동 배지 (읽기 전용) ----
    pet = make_pet_save(stage=3, level=42, form=2)
    check(lib.pf_load_pet_save(pet, len(pet)) == 1, "합성 trevor_pet.sav(프로 · 사이버 420) 연동 성공")
    badge = lib.pf_pet_badge().decode("utf-8")
    check(lib.pf_pet_linked() == 1 and badge == "사이버 420",
          "pet badge = %r (주인 이름 없음)" % badge)
    badpet = bytearray(pet)
    badpet[20] ^= 0x55
    check(lib.pf_load_pet_save(bytes(badpet), len(badpet)) == 0 and lib.pf_pet_linked() == 0,
          "CRC 깨진 trevor_pet.sav 는 거부되고 연동 해제")
    check(lib.pf_load_pet_save(pet[:100], 100) == 0, "크기 틀린 pet 세이브 거부")

    # ---- 8) 120프레임 이상 진행 확인 ----
    check(total_frames >= 120, "총 %d프레임 진행 (>= 120)" % total_frames)

    failed = [m for ok, m in checks if not ok]
    print("\n[headless] %d/%d PASS%s" % (len(checks) - len(failed), len(checks),
                                         "  *** ALL PASS ***" if not failed else "  FAILED"))
    if failed:
        for m in failed:
            print("  FAILED:", m)
        return 1
    return 0


# ------------------------------------------------------------- tkinter GUI ----
def run_gui():
    import base64
    import tkinter as tk

    path = find_library()
    lib = bind_lib(path)
    lib.pf_init()
    lib.pf_set_rng((int(time.time() * 1000) ^ os.getpid()) & 0xFFFFFFFF or 0x4200C0DE)

    base = app_dir()
    sav_path = os.path.join(base, "pickle_forest.sav")
    pet_path = os.path.join(base, "trevor_pet.sav")
    save_buf = ctypes.create_string_buffer(SAVE_SIZE)

    # --- 세이브 자동 로드 (같은 폴더의 pickle_forest.sav) ---
    if os.path.isfile(sav_path):
        try:
            with open(sav_path, "rb") as f:
                data = f.read()
            if lib.pf_save_load(data, len(data)):
                print("[load] %s (%d바이트) 불러옴 - 타이틀에서 '이어하기'를 고르세요" % (sav_path, len(data)))
            else:
                print("[load] 세이브가 손상되어 무시했습니다:", sav_path)
        except OSError as ex:
            print("[load] 세이브 읽기 실패:", ex)

    # --- TREVOR PET DS 연동 배지 (trevor_pet.sav 는 읽기만 함) ---
    if os.path.isfile(pet_path):
        try:
            with open(pet_path, "rb") as f:
                pdata = f.read()
            if lib.pf_load_pet_save(pdata, len(pdata)):
                print("[pet] trevor_pet.sav 연동:", lib.pf_pet_badge().decode("utf-8", "replace"))
            else:
                print("[pet] trevor_pet.sav 가 없거나 형식이 달라 연동하지 않음")
        except OSError as ex:
            print("[pet] pet 세이브 읽기 실패:", ex)

    # --- 창 만들기: 상단 화면 라벨 + 하단 화면 라벨 (각 2배 확대 = 512x384) ---
    SCALE = 2
    root = tk.Tk()
    root.title("모여봐요 피클의 숲 DS v1.1.1 - Python ctypes")
    root.resizable(False, False)
    top_label = tk.Label(root, borderwidth=0, highlightthickness=0, bg="#181a22")
    top_label.pack()
    bot_label = tk.Label(root, borderwidth=0, highlightthickness=0, bg="#181a22", cursor="crosshair")
    bot_label.pack()

    # Tk 8.6 PhotoImage 는 base64 문자열로 넘긴 P6 PPM 은 알아보지 못한다(Windows 실기 보고).
    # 그래서 3단 안전 구조로 화면을 만든다:
    #   1순위  PPM(P6) raw bytes + format="ppm"       (base64 없이 바이트 그대로)
    #   2순위  rgb_to_png() raw bytes + format="png"  (표준 라이브러리만 쓰는 PNG 폴백)
    #   3순위  그 PNG 를 base64 문자열로 (Tk 8.6 은 PNG 는 자동으로 알아본다)
    # 한 번 성공한 단계는 기억해 두고, 다음 프레임부터는 그 단계부터 시도한다.
    photo_path = {"step": 1, "pixel_ok": False}

    def valid_photo(img, raw):
        """크기 확인 + 첫 성공 때 한 번만 픽셀 3개를 원본 RGB 와 대조."""
        if img.width() != W or img.height() != H:
            return False
        if not photo_path["pixel_ok"]:
            for x, y in ((0, 0), (W // 2, H // 2), (W - 1, H - 1)):
                o = (y * W + x) * 3
                if tuple(img.get(x, y)) != (raw[o], raw[o + 1], raw[o + 2]):
                    return False
            photo_path["pixel_ok"] = True
        return True

    def make_photo(raw):
        """RGB888 bytes -> tk.PhotoImage (3단 안전 구조)."""
        if photo_path["step"] == 1:
            try:
                img = tk.PhotoImage(data=rgb_to_ppm(raw, W, H), format="ppm")
                if valid_photo(img, raw):
                    return img
            except tk.TclError:
                pass
            photo_path["step"] = 2
        png = rgb_to_png(raw, W, H, 1)          # 폴백은 속도를 위해 압축 level 1
        if photo_path["step"] == 2:
            try:
                img = tk.PhotoImage(data=png, format="png")
                if valid_photo(img, raw):
                    return img
            except tk.TclError:
                pass
            photo_path["step"] = 3
        return tk.PhotoImage(data=base64.b64encode(png).decode("ascii"))

    def to_photo(ptr):
        """C 프레임버퍼(RGB) -> tk PhotoImage -> 2배 확대."""
        img = make_photo(ctypes.string_at(ptr, RGB_BYTES))
        return img.zoom(SCALE, SCALE) if SCALE != 1 else img

    # --- 입력 상태 ---
    held = set()                 # 지금 눌린 키
    rel_tok = {}                 # 키 자동반복(KeyRelease 연타) 대비 토큰
    touch = {"down": False, "x": 0, "y": 0}

    def norm(sym):
        return sym.lower() if len(sym) == 1 else sym

    def on_key_press(e):
        k = norm(e.keysym)
        if k in KEYMAP:
            held.add(k)
            rel_tok[k] = rel_tok.get(k, 0) + 1

    def on_key_release(e):
        k = norm(e.keysym)
        if k in KEYMAP:
            tok = rel_tok.get(k, 0) + 1
            rel_tok[k] = tok

            def drop(kk=k, tt=tok):
                if rel_tok.get(kk) == tt:      # 그 사이 다시 눌리지 않았을 때만 뗌
                    held.discard(kk)
            root.after(40, drop)

    def touch_pos(e):
        x = max(0, min(W - 1, int(e.x) // SCALE))
        y = max(0, min(H - 1, int(e.y) // SCALE))
        return x, y

    def on_touch_down(e):
        touch["down"] = True
        touch["x"], touch["y"] = touch_pos(e)

    def on_touch_move(e):
        if touch["down"]:
            touch["x"], touch["y"] = touch_pos(e)

    def on_touch_up(e):
        touch["down"] = False

    root.bind("<KeyPress>", on_key_press)
    root.bind("<KeyRelease>", on_key_release)
    bot_label.bind("<Button-1>", on_touch_down)
    bot_label.bind("<B1-Motion>", on_touch_move)
    bot_label.bind("<ButtonRelease-1>", on_touch_up)

    # --- 저장 도우미 ---
    def write_save_bytes(n):
        tmp = sav_path + ".tmp"
        with open(tmp, "wb") as f:
            f.write(save_buf.raw[:n])
        os.replace(tmp, sav_path)          # 반쯤 쓰인 파일이 남지 않게

    def flush_pending_save():
        # 게임이 요청한 저장(챕터 진행 자동 저장, HUD 저장 버튼 등)
        n = lib.pf_take_save(save_buf, SAVE_SIZE)
        if n:
            try:
                write_save_bytes(n)
            except OSError as ex:
                print("[save] 실패:", ex)

    def save_on_exit():
        # 플레이 중이거나 세이브를 불러온 상태면 종료할 때 자동 저장
        if lib.pf_state() != 2 and not lib.pf_save_loaded():
            return
        n = lib.pf_save_dump(save_buf, SAVE_SIZE)
        if n:
            try:
                write_save_bytes(n)
                print("[save] %s (%d바이트) 저장 완료" % (sav_path, n))
            except OSError as ex:
                print("[save] 실패:", ex)

    def on_close():
        save_on_exit()
        root.destroy()

    root.protocol("WM_DELETE_WINDOW", on_close)
    root.focus_set()

    # --- 60Hz 루프 ---
    STEP = 1.0 / 60.0
    state = {"last": time.perf_counter(), "acc": 0.0}

    def tick():
        now = time.perf_counter()
        dt = now - state["last"]
        state["last"] = now
        if dt > 0.25:                       # 창을 잠깐 멈췄다 돌아온 경우 보정
            dt = 0.25
        state["acc"] += dt
        steps = int(state["acc"] / STEP)
        if steps < 1:
            steps = 1
        if steps > 3:                       # 최대 3프레임 따라잡기
            steps = 3
        state["acc"] -= steps * STEP
        if state["acc"] < 0:
            state["acc"] = 0.0

        keys = 0
        for k in held:
            keys |= KEYMAP[k]
        lib.pf_set_input(keys, 1 if touch["down"] else 0, touch["x"], touch["y"])
        for _ in range(steps):
            lib.pf_step()

        flush_pending_save()

        # 화면 갱신
        ti = to_photo(lib.pf_top_rgb())
        bi = to_photo(lib.pf_bot_rgb())
        top_label.configure(image=ti)
        bot_label.configure(image=bi)
        top_label.image = ti                # 참조 유지(가비지 컬렉션 방지)
        bot_label.image = bi

        root.after(16, tick)

    print("=== 모여봐요 피클의 숲 DS %s (Python ctypes) ===" % lib.pf_version().decode("ascii"))
    print("이동: 방향키/WASD  A: Z·Enter·Space  B: X·Esc  X: C  Y: V  START: Shift")
    print("터치: 하단 화면을 마우스로 클릭/드래그")
    tick()
    root.mainloop()


def main(argv):
    if "--headless-test" in argv:
        i = argv.index("--headless-test")
        if i + 1 < len(argv) and not argv[i + 1].startswith("-"):
            outdir = argv[i + 1]
        else:
            outdir = os.path.join(app_dir(), "frames")
        return run_headless(outdir)
    if "-h" in argv or "--help" in argv:
        print(__doc__)
        return 0
    try:
        run_gui()
    except FileNotFoundError as ex:
        print(ex)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
