/*
 * forest_py_api.c - 얇은 C ABI 래퍼 (Python ctypes용)
 *
 * 모여봐요 피클의 숲 DS v1.1.1 의 순수 C99 코어(game.c / gfx.c / render.c / ui.c)를
 * 전혀 수정하지 않고 그대로 링크해서, 파이썬이 ctypes 로 부를 수 있는 함수만
 * 얇게 감싼다. 파일 입출력(세이브 .sav)은 여기서 하지 않고 파이썬 쪽에서 한다.
 *
 * 키 비트(game.h 와 동일, NDS 키패드 레이아웃):
 *   A=0x0001 B=0x0002 SELECT=0x0004 START=0x0008
 *   RIGHT=0x0010 LEFT=0x0020 UP=0x0040 DOWN=0x0080
 *   R=0x0100 L=0x0200 X=0x0400 Y=0x0800
 *
 * 빌드: build_lib.sh 참고 (zig cc -shared)
 */
#include <stdint.h>
#include <string.h>
#include "game.h"

#if defined(_WIN32)
#define PF_API __declspec(dllexport)
#elif defined(__GNUC__)
#define PF_API __attribute__((visibility("default")))
#else
#define PF_API
#endif

#define PF_W SCREEN_W           /* 256 */
#define PF_H SCREEN_H           /* 192 */
#define PF_NPIX (PF_W * PF_H)
#define PF_KEYS_MASK 0x0FFFu
#define PF_VERSION_STR "v1.1.1"

static Game pf_g;
static uint16_t pf_top555[PF_NPIX];
static uint16_t pf_bot555[PF_NPIX];
static uint32_t pf_top32[PF_NPIX];      /* 0xFFRRGGBB */
static uint32_t pf_bot32[PF_NPIX];
static uint8_t  pf_toprgb[PF_NPIX * 3]; /* R,G,B 바이트 (tkinter PPM 용) */
static uint8_t  pf_botrgb[PF_NPIX * 3];

static uint16_t pf_keys_prev;
static int pf_touch_prev;
static uint32_t pf_input_keys;
static int pf_input_touch;
static int pf_input_tx, pf_input_ty;
static uint32_t pf_frame_count;

static uint8_t pf_save_pending[SAVE_FILE_SIZE];
static int pf_save_pending_flag;

/* NDS BGR555(0x8000|r5|g5<<5|b5<<10) -> 8비트 RGB */
static void pf_convert(const uint16_t *src, uint32_t *dst32, uint8_t *dst8)
{
    int i;
    for (i = 0; i < PF_NPIX; i++) {
        uint16_t p = src[i];
        uint32_t r5 = (uint32_t)(p & 31u);
        uint32_t g5 = (uint32_t)((p >> 5) & 31u);
        uint32_t b5 = (uint32_t)((p >> 10) & 31u);
        uint32_t r8 = (r5 * 255u) / 31u;
        uint32_t g8 = (g5 * 255u) / 31u;
        uint32_t b8 = (b5 * 255u) / 31u;
        dst32[i] = 0xFF000000u | (r8 << 16) | (g8 << 8) | b8;
        dst8[i * 3 + 0] = (uint8_t)r8;
        dst8[i * 3 + 1] = (uint8_t)g8;
        dst8[i * 3 + 2] = (uint8_t)b8;
    }
}

static uint32_t pf_seed_mix(uint32_t acc, uint32_t v)
{
    acc ^= v;
    acc *= 0x9E3779B1u;
    acc ^= acc >> 15;
    return acc;
}

static void pf_render_and_convert(void)
{
    game_render_top(&pf_g, pf_top555);
    game_render_bottom(&pf_g, pf_bot555);
    pf_convert(pf_top555, pf_top32, pf_toprgb);
    pf_convert(pf_bot555, pf_bot32, pf_botrgb);
}

/* ------------------------------------------------------------ lifecycle -- */

/* 게임 초기화. 타이틀 화면 첫 프레임까지 렌더해 둔다. */
PF_API void pf_init(void)
{
    game_init(&pf_g);
    game_set_save_available(&pf_g, 1);   /* 세이브 요청은 파이썬이 파일로 처리 */
    pf_g.rng = 0x4200C0DEu;
    pf_keys_prev = 0;
    pf_touch_prev = 0;
    pf_input_keys = 0;
    pf_input_touch = 0;
    pf_input_tx = 0;
    pf_input_ty = 0;
    pf_frame_count = 0;
    pf_save_pending_flag = 0;
    memset(pf_save_pending, 0, sizeof(pf_save_pending));
    pf_render_and_convert();
}

/* 지금 눌려 있는 키(비트 합)와 하단 화면 터치 상태.
 * keys: NDS 키 비트(위 주석), touch_down: 1 = 지금 손가락이 화면에 닿아 있음,
 * tx,ty: 0..255 / 0..191 터치 좌표. pf_step 이 눌림/뗌의 '순간'을 알아서 계산한다. */
PF_API void pf_set_input(uint32_t keys, int touch_down, int tx, int ty)
{
    pf_input_keys = keys & PF_KEYS_MASK;
    pf_input_touch = touch_down ? 1 : 0;
    pf_input_tx = tx;
    pf_input_ty = ty;
}

/* 1프레임(60Hz) 진행하고 상/하단 화면을 다시 그린다. */
PF_API void pf_step(void)
{
    GameInput in;
    uint16_t keys = (uint16_t)(pf_input_keys & PF_KEYS_MASK);
    int touch = pf_input_touch ? 1 : 0;
    int tx = pf_input_tx;
    int ty = pf_input_ty;

    if (tx < 0) tx = 0;
    if (tx > PF_W - 1) tx = PF_W - 1;
    if (ty < 0) ty = 0;
    if (ty > PF_H - 1) ty = PF_H - 1;

    in.keys_held = keys;
    in.keys_down = (uint16_t)(keys & (uint16_t)(~pf_keys_prev));
    in.touch = touch;
    in.touch_down = (touch && !pf_touch_prev) ? 1 : 0;
    in.tx = tx;
    in.ty = ty;
    pf_keys_prev = keys;
    pf_touch_prev = touch;

    pf_g.rng ^= pf_seed_mix(0x4200C0DEu, pf_frame_count);
    if (pf_g.rng == 0) pf_g.rng = 0x4200C0DEu;
    pf_frame_count++;

    game_update(&pf_g, &in);

    /* 세이브 요청(수동 저장 버튼 / 챕터 진행 자동 저장 등) 처리:
     * C 안에는 파일 시스템이 없으므로 결과 바이트를 잠시 보관하고
     * pf_take_save() 로 파이썬이 꺼내 파일로 쓴다. */
    if (pf_g.save_request) {
        int n = game_export_save(&pf_g, pf_save_pending, (int)sizeof(pf_save_pending));
        int ok = (n == SAVE_FILE_SIZE);
        if (ok) pf_save_pending_flag = 1;
        game_save_done(&pf_g, ok, pf_g.save_manual);
    }
    pf_g.sfx_n = 0;   /* 사운드는 NDS PSG 전용이라 여기서는 비운다 */

    pf_render_and_convert();
}

/* -------------------------------------------------------- frame buffers -- */

/* 256x192 uint32_t 픽셀 포인터. 값 = 0xFFRRGGBB */
PF_API const uint32_t *pf_top_fb(void) { return pf_top32; }
PF_API const uint32_t *pf_bot_fb(void) { return pf_bot32; }
/* 256x192 RGB888 바이트 포인터 (256*192*3 = 147,456 바이트, PPM/PNG 용) */
PF_API const uint8_t *pf_top_rgb(void) { return pf_toprgb; }
PF_API const uint8_t *pf_bot_rgb(void) { return pf_botrgb; }

/* ---------------------------------------------------------------- save -- */

/* pickle_forest.sav 한 개의 크기 (v2 = 160 바이트) */
PF_API int pf_save_size(void) { return SAVE_FILE_SIZE; }

/* 현재 게임 상태를 세이브 바이트로 덤프. 성공 시 쓴 바이트 수(160), 실패 0 */
PF_API int pf_save_dump(uint8_t *out, int cap)
{
    return game_export_save(&pf_g, out, cap);
}

/* 세이브 바이트를 게임에 로드. v1(120B)/v2(160B) 모두 허용, 성공 1 실패 0.
 * (로드만 하고 화면 상태는 그대로 둔다. 타이틀의 '이어하기'로 들어간다.) */
PF_API int pf_save_load(const uint8_t *data, int len)
{
    return game_import_save(&pf_g, data, len);
}

/* 게임이 스스로 요청한 세이브(진행 저장/수동 저장)가 있으면 꺼내 온다.
 * 반환: 160 (바이트 수), 없으면 0 */
PF_API int pf_take_save(uint8_t *out, int cap)
{
    if (!pf_save_pending_flag) return 0;
    if (!out || cap < SAVE_FILE_SIZE) return 0;
    memcpy(out, pf_save_pending, SAVE_FILE_SIZE);
    pf_save_pending_flag = 0;
    return SAVE_FILE_SIZE;
}

/* ------------------------------------------------------ TREVOR PET link -- */

/* trevor_pet.sav (TRVP v3, 336B) 읽기 전용 연동. 성공 1(배지 표시), 실패 0(연동 해제) */
PF_API int pf_load_pet_save(const uint8_t *data, int len)
{
    PetLink info;
    if (data && pet_link_parse(data, len, &info)) {
        game_link_pet_info(&pf_g, &info);
        return 1;
    }
    game_link_pet_info(&pf_g, 0);
    return 0;
}

/* "권은우님 · 우주 트래버" 같은 배지 문구. 연동 없으면 빈 문자열 "" */
PF_API const char *pf_pet_badge(void)
{
    static char badge[64];
    game_pet_badge_line(&pf_g, badge);
    return badge;
}

/* ---------------------------------------------------------- info / test -- */

PF_API const char *pf_version(void) { return PF_VERSION_STR; }
PF_API int pf_state(void) { return pf_g.state; }            /* 0 타이틀 1 도착연출 2 플레이 */
PF_API int pf_bot_mode(void) { return pf_g.bot_mode; }      /* 0 HUD, 1 대화 ... */
PF_API int pf_chapter(void) { return pf_g.chapter; }
PF_API int pf_coins(void) { return (int)pf_g.coins; }
PF_API int pf_px(void) { return pf_g.px; }
PF_API int pf_py(void) { return pf_g.py; }
PF_API int pf_save_loaded(void) { return pf_g.save_loaded; }
PF_API int pf_pet_linked(void) { return pf_g.pet.linked; }
PF_API uint32_t pf_frames(void) { return pf_frame_count; }

/* 테스트/재현을 위해 RNG 씨앗을 직접 바꾸는 선택 함수 */
PF_API void pf_set_rng(uint32_t seed)
{
    pf_g.rng = seed ? seed : 0x4200C0DEu;
}
