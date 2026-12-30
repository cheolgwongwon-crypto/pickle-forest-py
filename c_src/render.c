/*
 * render.c - PICKLE FOREST DS rolling-log 3D top-screen renderer
 *
 * A soft-rendered "Animal Crossing: Wild World"-style rolling-log world:
 *   - the ground is the outside of a horizontal cylinder (radius RL_R) that
 *     curves up into a hill horizon, with a gentle screen-space arch warp so
 *     the horizon silhouette is the iconic rounded hill line;
 *   - sky gradient, sun/moon, stars and drifting clouds show above the arch;
 *   - trees, houses, the 420 lighthouse, the 조합의 나무 and all 14 consonant
 *     Pickles are pre-rendered pixel sprites blitted as perspective-scaled
 *     billboards with elliptical ground shadows, Z-sorted far -> near;
 *   - sunset / night tint is applied to the whole world, then window glows,
 *     the rotating lighthouse beam, fireflies and particles glow on top.
 */
#include <string.h>
#include "game.h"
#include "ui.h"
#include "font_kr.h"
#include "font.h"

void tint_fb_local(uint16_t *fb, int tr, int tg, int tb, int t);
static const int16_t kCos8[8] = { 4096, 2896, 0, -2896, -4096, -2896, 0, 2896 };
static const int16_t kSin8[8] = { 0, 2896, 4096, 2896, 0, -2896, -4096, -2896 };

/* ====================================================================== */
/*  sprite pool + tiny canvas library                                      */
/* ====================================================================== */

#define SPR_POOL_MAX 90000
static uint16_t spr_pool[SPR_POOL_MAX];
static int spr_used;

typedef struct {
    int w, h;
    uint16_t *px;
} Sprite;

static Sprite spr_blank(void)
{
    Sprite s;
    s.w = 0; s.h = 0; s.px = 0;
    return s;
}

static Sprite spr_make(int w, int h)
{
    Sprite s;
    if (spr_used + w * h > SPR_POOL_MAX) return spr_blank();
    s.w = w; s.h = h;
    s.px = spr_pool + spr_used;
    spr_used += w * h;
    memset(s.px, 0, sizeof(uint16_t) * (size_t)(w * h));
    return s;
}

static void cv_pix(const Sprite *s, int x, int y, uint16_t c)
{
    if ((unsigned)x < (unsigned)s->w && (unsigned)y < (unsigned)s->h) s->px[y * s->w + x] = c;
}

static void cv_fill_rect(const Sprite *s, int x, int y, int w, int h, uint16_t c)
{
    int x0 = x < 0 ? 0 : x, x1 = x + w - 1, y0 = y < 0 ? 0 : y, y1 = y + h - 1, yy, xx;
    if (x1 >= s->w) x1 = s->w - 1;
    if (y1 >= s->h) y1 = s->h - 1;
    for (yy = y0; yy <= y1; yy++)
        for (xx = x0; xx <= x1; xx++) s->px[yy * s->w + xx] = c;
}

static void cv_rect(const Sprite *s, int x, int y, int w, int h, uint16_t c)
{
    cv_fill_rect(s, x, y, w, 1, c);
    cv_fill_rect(s, x, y + h - 1, w, 1, c);
    cv_fill_rect(s, x, y, 1, h, c);
    cv_fill_rect(s, x + w - 1, y, 1, h, c);
}

static int cv_isqrt(int v)
{
    int r = 0;
    if (v <= 0) return 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}

static void cv_fill_ellipse(const Sprite *s, int cx, int cy, int rx, int ry, uint16_t c)
{
    int dy;
    if (rx <= 0 || ry <= 0) return;
    for (dy = -ry; dy <= ry; dy++) {
        int t = ry * ry - dy * dy;
        int hw;
        if (t < 0) t = 0;
        hw = cv_isqrt(rx * rx * t) / ry;
        cv_fill_rect(s, cx - hw, cy + dy, hw * 2 + 1, 1, c);
    }
}

static void cv_fill_circle(const Sprite *s, int cx, int cy, int r, uint16_t c)
{
    cv_fill_ellipse(s, cx, cy, r, r, c);
}

static void cv_line(const Sprite *s, int x0, int y0, int x1, int y1, uint16_t c)
{
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int err;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    err = dx - dy;
    for (;;) {
        cv_pix(s, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        {
            int e2 = err * 2;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 < dx) { err += dx; y0 += sy; }
        }
    }
}

static void cv_round_rect(const Sprite *s, int x, int y, int w, int h, int r, uint16_t col)
{
    int dy;
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    for (dy = 0; dy < h; dy++) {
        int inset = 0;
        if (r > 0) {
            int d = (dy < r) ? (r - 1 - dy) : (dy >= h - r ? dy - (h - r) : r);
            if (d < r) {
                int e = r - d, i;
                inset = r;
                for (i = 0; i <= r; i++) {
                    if (i * i + e * e <= r * r) { inset = r - i; break; }
                }
            }
        }
        cv_fill_rect(s, x + inset, y + dy, w - 2 * inset, 1, col);
    }
}

/* 10x10 consonant mask drawn on a sprite canvas */
static void cv_jamo(const Sprite *s, int x, int y, int jamo, int scale, uint16_t col, uint16_t outline)
{
    int rx, ry, ox, oy;
    const uint16_t *rows;
    if (jamo < 0 || jamo >= KR_JAMO_COUNT) return;
    rows = kr_jamo_single[jamo];
    if (outline) {
        for (oy = -1; oy <= 1; oy++) {
            for (ox = -1; ox <= 1; ox++) {
                if (!ox && !oy) continue;
                for (ry = 0; ry < 10; ry++) {
                    uint16_t bits = rows[ry];
                    if (!bits) continue;
                    for (rx = 0; rx < 10; rx++)
                        if (bits & (1u << rx))
                            cv_fill_rect(s, x + rx * scale + ox, y + ry * scale + oy, scale, scale, outline);
                }
            }
        }
    }
    for (ry = 0; ry < 10; ry++) {
        uint16_t bits = rows[ry];
        if (!bits) continue;
        for (rx = 0; rx < 10; rx++)
            if (bits & (1u << rx))
                cv_fill_rect(s, x + rx * scale, y + ry * scale, scale, scale, col);
    }
}

/* slanted roof band helper */
static void cv_roof(Sprite *s, int cx, int ytop, int ybot, int wtop, int wbot, uint16_t col, uint16_t shade)
{
    int y;
    for (y = ytop; y <= ybot; y++) {
        int t = (y - ytop) * 256 / (ybot - ytop + 1);
        int w = wtop + (((wbot - wtop) * t) >> 8);
        int x0 = cx - w / 2;
        uint16_t c = ((y - ytop) % 5 == 1) ? shade : col;
        cv_fill_rect(s, x0, y, w, 1, c);
        cv_pix(s, x0, y, shade);
        cv_pix(s, x0 + w - 1, y, shade);
    }
}

static void mirror_sprite(const Sprite *src, Sprite *dst)
{
    int x, y;
    for (y = 0; y < src->h; y++)
        for (x = 0; x < src->w; x++)
            dst->px[y * dst->w + (dst->w - 1 - x)] = src->px[y * src->w + x];
}

/* ====================================================================== */
/*  pre-rendered sprite set                                                */
/* ====================================================================== */

#define TREE_MAX 280
typedef struct { int16_t wx, wy; uint8_t variant; } TreePos;

static int spr_ready = 0;
static Sprite s_critter[CONS_TOTAL][2];
static Sprite s_player[PC_COUNT][4][2];
static Sprite s_house, s_shop, s_server, s_johab, s_lighthouse, s_cottage[6];
static Sprite s_tree[2];
static Sprite s_flower[3], s_sprout;
static Sprite s_wood, s_berry, s_fish;
/* v1.1.0 secret island sprites */
static Sprite s_palm[2], s_ancient[2], s_shrine, s_lantern, s_brazier[2], s_boat;
static TreePos trees[TREE_MAX];
static int tree_n;
static TreePos isl_trees[TREE_MAX];
static int isl_tree_n;

static uint32_t h32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

static void build_critter(Sprite *s, int c, int blink)
{
    uint16_t body = cons_color(c);
    uint16_t dark = gfx_shade(body, 5, 12);
    uint16_t blush = RGB8(255, 150, 170);
    uint16_t white = RGB8(255, 255, 255);
    int ex[2] = { 5, 14 }; /* eye boxes 5x5 at x=5..9 and 14..18, y=5..9 */
    int i;
    /* feet */
    cv_fill_rect(s, 6, 24, 4, 2, dark);
    cv_fill_rect(s, 14, 24, 4, 2, dark);
    /* consonant body */
    cv_jamo(s, 2, 2, c, 2, body, dark);
    /* eyes */
    for (i = 0; i < 2; i++) {
        cv_fill_rect(s, ex[i], 5, 5, 5, dark);
        cv_fill_rect(s, ex[i] + 1, 6, 3, 3, white);
        if (blink) cv_fill_rect(s, ex[i] + 1, 7, 3, 1, dark);
        else cv_fill_rect(s, ex[i] + 2, 7, 1, 2, dark);
    }
    /* cheeks + tiny mouth */
    cv_fill_rect(s, 3, 12, 2, 1, blush);
    cv_fill_rect(s, 19, 12, 2, 1, blush);
    cv_fill_rect(s, 11, 14, 2, 1, dark);
}

static void build_player_down(Sprite *s, int ci, int frame)
{
    uint16_t hat = RGB8(player_color_rgb[ci][0], player_color_rgb[ci][1], player_color_rgb[ci][2]);
    uint16_t hat_d = gfx_shade(hat, 11, 16);
    uint16_t shirt = gfx_mix(hat, RGB8(255, 255, 255), 5);
    uint16_t skin = RGB8(255, 222, 184), shoe = RGB8(72, 52, 46);
    uint16_t line = RGB8(54, 42, 54), pants = RGB8(72, 92, 144);
    cv_fill_ellipse(s, 10, 6, 7, 4, hat);
    cv_fill_rect(s, 2, 8, 16, 2, hat_d);
    cv_fill_rect(s, 1, 9, 18, 1, hat);
    cv_round_rect(s, 4, 10, 12, 8, 3, skin);
    cv_fill_rect(s, 6, 12, 2, 2, line);
    cv_fill_rect(s, 12, 12, 2, 2, line);
    cv_fill_rect(s, 8, 15, 4, 1, line);
    cv_round_rect(s, 4, 17, 12, 6, 2, shirt);
    cv_fill_rect(s, 2, 18, 2, 4, skin);
    cv_fill_rect(s, 16, 18, 2, 4, skin);
    if (frame == 0) {
        cv_fill_rect(s, 5, 22, 4, 3, pants); cv_fill_rect(s, 5, 25, 4, 1, shoe);
        cv_fill_rect(s, 11, 22, 4, 2, pants); cv_fill_rect(s, 11, 24, 4, 1, shoe);
    } else {
        cv_fill_rect(s, 5, 22, 4, 2, pants); cv_fill_rect(s, 5, 24, 4, 1, shoe);
        cv_fill_rect(s, 11, 22, 4, 3, pants); cv_fill_rect(s, 11, 25, 4, 1, shoe);
    }
}

static void build_player_up(Sprite *s, int ci, int frame)
{
    uint16_t hat = RGB8(player_color_rgb[ci][0], player_color_rgb[ci][1], player_color_rgb[ci][2]);
    uint16_t hat_d = gfx_shade(hat, 11, 16);
    uint16_t shirt = gfx_mix(hat, RGB8(255, 255, 255), 5);
    uint16_t hair = RGB8(126, 88, 62), pack = RGB8(196, 144, 86);
    uint16_t skin = RGB8(255, 222, 184), shoe = RGB8(72, 52, 46), pants = RGB8(72, 92, 144);
    cv_fill_ellipse(s, 10, 6, 7, 4, hat);
    cv_fill_rect(s, 2, 8, 16, 2, hat_d);
    cv_fill_rect(s, 1, 9, 18, 1, hat);
    cv_round_rect(s, 4, 10, 12, 7, 3, hair);
    cv_fill_rect(s, 4, 16, 12, 2, skin);
    cv_round_rect(s, 4, 17, 12, 6, 2, shirt);
    cv_round_rect(s, 6, 18, 8, 5, 1, pack);
    cv_fill_rect(s, 6, 19, 8, 1, RGB8(150, 104, 60));
    cv_fill_rect(s, 2, 18, 2, 4, skin);
    cv_fill_rect(s, 16, 18, 2, 4, skin);
    if (frame == 0) {
        cv_fill_rect(s, 5, 22, 4, 3, pants); cv_fill_rect(s, 5, 25, 4, 1, shoe);
        cv_fill_rect(s, 11, 22, 4, 2, pants); cv_fill_rect(s, 11, 24, 4, 1, shoe);
    } else {
        cv_fill_rect(s, 5, 22, 4, 2, pants); cv_fill_rect(s, 5, 24, 4, 1, shoe);
        cv_fill_rect(s, 11, 22, 4, 3, pants); cv_fill_rect(s, 11, 25, 4, 1, shoe);
    }
}

static void build_player_left(Sprite *s, int ci, int frame)
{
    uint16_t hat = RGB8(player_color_rgb[ci][0], player_color_rgb[ci][1], player_color_rgb[ci][2]);
    uint16_t hat_d = gfx_shade(hat, 11, 16);
    uint16_t shirt = gfx_mix(hat, RGB8(255, 255, 255), 5);
    uint16_t hair = RGB8(126, 88, 62), pack = RGB8(196, 144, 86);
    uint16_t skin = RGB8(255, 222, 184), shoe = RGB8(72, 52, 46);
    uint16_t line = RGB8(54, 42, 54), pants = RGB8(72, 92, 144);
    cv_fill_ellipse(s, 9, 6, 7, 4, hat);
    cv_fill_rect(s, 1, 8, 16, 2, hat_d);
    cv_fill_rect(s, 0, 9, 17, 1, hat);
    cv_round_rect(s, 3, 10, 10, 8, 3, skin);
    cv_fill_rect(s, 11, 10, 3, 6, hair);
    cv_fill_rect(s, 5, 12, 2, 2, line);
    cv_fill_rect(s, 3, 15, 2, 1, line);
    cv_round_rect(s, 4, 17, 11, 6, 2, shirt);
    cv_round_rect(s, 13, 17, 5, 6, 1, pack);
    if (frame == 0) {
        cv_fill_rect(s, 6, 22, 4, 3, pants); cv_fill_rect(s, 5, 25, 5, 1, shoe);
        cv_fill_rect(s, 10, 22, 4, 2, pants); cv_fill_rect(s, 10, 24, 4, 1, shoe);
    } else {
        cv_fill_rect(s, 6, 22, 4, 2, pants); cv_fill_rect(s, 5, 24, 5, 1, shoe);
        cv_fill_rect(s, 10, 22, 4, 3, pants); cv_fill_rect(s, 10, 25, 4, 1, shoe);
    }
}

static void build_house(Sprite *s)
{
    uint16_t wall = RGB8(246, 232, 204), wline = RGB8(150, 120, 90);
    uint16_t roof = RGB8(226, 96, 86), roof_d = RGB8(186, 66, 60);
    /* chimney */
    cv_fill_rect(s, 27, 2, 6, 12, RGB8(176, 112, 92));
    cv_fill_rect(s, 26, 1, 8, 3, RGB8(120, 74, 62));
    /* wall */
    cv_round_rect(s, 4, 24, 32, 20, 2, wall);
    cv_rect(s, 4, 24, 32, 20, wline);
    cv_roof(s, 20, 4, 25, 12, 44, roof, roof_d);
    cv_fill_rect(s, 11, 6, 18, 1, RGB8(250, 160, 140));
    /* door + knob */
    cv_round_rect(s, 16, 30, 10, 14, 2, RGB8(150, 96, 58));
    cv_fill_rect(s, 23, 37, 2, 2, COL_GOLD);
    /* windows */
    cv_fill_rect(s, 7, 29, 7, 7, RGB8(110, 84, 66));
    cv_fill_rect(s, 8, 30, 5, 5, RGB8(150, 214, 244));
    cv_fill_rect(s, 26, 29, 7, 7, RGB8(110, 84, 66));
    cv_fill_rect(s, 27, 30, 5, 5, RGB8(150, 214, 244));
    /* flower box */
    cv_fill_rect(s, 7, 37, 7, 2, RGB8(120, 190, 110));
    cv_pix(s, 8, 37, RGB8(255, 150, 190)); cv_pix(s, 10, 37, COL_GOLD); cv_pix(s, 12, 37, RGB8(255, 150, 190));
    cv_fill_rect(s, 13, 42, 16, 2, RGB8(204, 194, 178));
}

static void build_shop(Sprite *s)
{
    uint16_t wall = RGB8(252, 240, 206), roof = RGB8(88, 176, 120), roof_d = RGB8(56, 128, 88);
    cv_round_rect(s, 3, 16, 40, 26, 2, wall);
    cv_rect(s, 3, 16, 40, 26, RGB8(160, 140, 100));
    cv_roof(s, 23, 1, 16, 18, 46, roof, roof_d);
    /* sign with ㄴ */
    cv_round_rect(s, 14, 4, 18, 13, 3, RGB8(36, 84, 64));
    cv_rect(s, 14, 4, 18, 13, RGB8(240, 230, 190));
    cv_jamo(s, 18, 5, CONS_NIEUN, 1, RGB8(255, 255, 255), 0);
    /* striped awning */
    {
        int x;
        for (x = 4; x < 42; x++)
            cv_fill_rect(s, x, 19, 1, 5, (((x - 4) / 5) & 1) ? RGB8(244, 112, 122) : RGB8(255, 255, 255));
        cv_fill_rect(s, 4, 24, 38, 1, RGB8(190, 90, 100));
    }
    /* door + shop window */
    cv_round_rect(s, 10, 28, 11, 14, 2, RGB8(150, 96, 58));
    cv_fill_rect(s, 18, 35, 2, 2, COL_GOLD);
    cv_fill_rect(s, 26, 27, 13, 10, RGB8(110, 84, 66));
    cv_fill_rect(s, 27, 28, 11, 8, RGB8(150, 214, 244));
    cv_fill_rect(s, 29, 30, 3, 3, RGB8(255, 170, 190));
    cv_fill_rect(s, 33, 31, 3, 2, RGB8(255, 220, 120));
    /* crates */
    cv_fill_rect(s, 2, 36, 5, 6, RGB8(186, 136, 84));
    cv_fill_rect(s, 39, 35, 6, 7, RGB8(186, 136, 84));
}

static void build_server(Sprite *s)
{
    uint16_t wall = RGB8(96, 120, 168), wall_d = RGB8(60, 78, 112), panel = RGB8(28, 42, 78);
    /* antenna */
    cv_line(s, 44, 10, 44, 1, RGB8(200, 210, 224));
    cv_fill_rect(s, 43, 0, 3, 2, RGB8(250, 90, 90));
    /* sign ㅋ */
    cv_jamo(s, 2, 0, CONS_KIEUK, 1, RGB8(238, 228, 200), RGB8(34, 44, 66));
    cv_round_rect(s, 4, 12, 46, 28, 3, wall);
    cv_rect(s, 4, 12, 46, 28, wall_d);
    cv_fill_rect(s, 6, 13, 42, 2, RGB8(130, 154, 200));
    /* two LED panels */
    cv_round_rect(s, 8, 17, 11, 15, 1, panel);
    cv_round_rect(s, 37, 17, 11, 15, 1, panel);
    /* door */
    cv_round_rect(s, 21, 19, 12, 21, 2, RGB8(54, 72, 110));
    cv_rect(s, 21, 19, 12, 21, wall_d);
    cv_fill_rect(s, 30, 30, 2, 2, COL_GOLD);
    cv_fill_rect(s, 23, 22, 3, 2, RGB8(120, 230, 150));
    cv_fill_rect(s, 24, 27, 6, 2, RGB8(120, 230, 150));
    cv_fill_rect(s, 23, 32, 4, 1, RGB8(255, 200, 90));
    /* LEDs */
    cv_pix(s, 10, 19, RGB8(120, 230, 150)); cv_pix(s, 14, 19, RGB8(255, 200, 90));
    cv_pix(s, 10, 23, RGB8(120, 230, 150)); cv_pix(s, 15, 23, RGB8(120, 230, 150));
    cv_pix(s, 10, 27, RGB8(255, 200, 90)); cv_pix(s, 14, 27, RGB8(120, 230, 150));
    cv_pix(s, 39, 19, RGB8(120, 230, 150)); cv_pix(s, 43, 19, RGB8(120, 230, 150));
    cv_pix(s, 39, 23, RGB8(255, 200, 90)); cv_pix(s, 43, 27, RGB8(120, 230, 150));
    cv_pix(s, 39, 27, RGB8(120, 230, 150)); cv_pix(s, 43, 23, RGB8(120, 230, 150));
    cv_fill_rect(s, 2, 39, 50, 2, RGB8(64, 78, 110));
}

static void build_cottage(Sprite *s, int v)
{
    static const uint8_t roof_rgb[6][3] = {
        { 244, 150, 180 }, { 120, 224, 196 }, { 190, 160, 244 },
        { 130, 200, 250 }, { 250, 220, 120 }, { 250, 180, 130 }
    };
    uint16_t roof = RGB8(roof_rgb[v][0], roof_rgb[v][1], roof_rgb[v][2]);
    uint16_t roof_d = gfx_shade(roof, 12, 16);
    uint16_t wall = RGB8(248, 236, 214);
    cv_fill_rect(s, 24, 3, 5, 9, RGB8(180, 140, 110));
    cv_fill_rect(s, 23, 2, 7, 2, RGB8(130, 92, 76));
    cv_round_rect(s, 4, 16, 28, 17, 2, wall);
    cv_rect(s, 4, 16, 28, 17, RGB8(158, 132, 102));
    cv_roof(s, 18, 2, 16, 8, 36, roof, roof_d);
    cv_fill_rect(s, 10, 6, 16, 1, gfx_mix(roof, COL_WHITE, 8));
    cv_fill_rect(s, 7, 20, 7, 7, RGB8(110, 84, 66));
    cv_fill_rect(s, 8, 21, 5, 5, RGB8(154, 216, 246));
    cv_fill_rect(s, 22, 20, 7, 7, RGB8(110, 84, 66));
    cv_fill_rect(s, 23, 21, 5, 5, RGB8(154, 216, 246));
    cv_round_rect(s, 14, 23, 8, 10, 2, RGB8(152, 98, 60));
    cv_pix(s, 20, 28, COL_GOLD);
    cv_fill_rect(s, 12, 32, 12, 2, RGB8(200, 190, 174));
}

static void build_johab(Sprite *s)
{
    uint16_t trunk = RGB8(122, 84, 56), trunk_l = RGB8(160, 116, 80);
    uint16_t g0 = RGB8(38, 114, 64), g1 = RGB8(52, 142, 78), g2 = RGB8(78, 176, 98), g3 = RGB8(116, 210, 122);
    /* trunk & roots */
    cv_fill_rect(s, 27, 52, 10, 30, trunk);
    cv_fill_rect(s, 29, 54, 2, 26, trunk_l);
    cv_fill_rect(s, 20, 78, 8, 3, trunk);
    cv_fill_rect(s, 36, 78, 8, 3, trunk);
    cv_line(s, 30, 60, 20, 46, trunk);
    cv_line(s, 34, 58, 44, 44, trunk);
    /* layered canopy */
    cv_fill_circle(s, 32, 28, 22, g0);
    cv_fill_circle(s, 16, 38, 14, g0);
    cv_fill_circle(s, 48, 38, 14, g0);
    cv_fill_circle(s, 24, 20, 13, g1);
    cv_fill_circle(s, 42, 22, 13, g1);
    cv_fill_circle(s, 32, 12, 11, g1);
    cv_fill_circle(s, 22, 22, 8, g2);
    cv_fill_circle(s, 40, 24, 8, g2);
    cv_fill_circle(s, 30, 14, 6, g2);
    cv_fill_circle(s, 24, 18, 4, g3);
    cv_fill_circle(s, 40, 20, 4, g3);
    /* starlight dots */
    cv_pix(s, 14, 30, COL_GOLD); cv_pix(s, 50, 30, COL_GOLD);
    cv_pix(s, 30, 6, COL_GOLD); cv_pix(s, 20, 14, COL_WHITE); cv_pix(s, 44, 16, COL_GOLD);
    cv_pix(s, 26, 26, COL_GOLD); cv_pix(s, 38, 30, COL_WHITE); cv_pix(s, 32, 20, COL_GOLD);
    cv_pix(s, 10, 40, COL_WHITE); cv_pix(s, 52, 42, COL_GOLD);
}

static void build_lighthouse(Sprite *s)
{
    uint16_t white = RGB8(246, 242, 232), red = RGB8(226, 80, 74), dark = RGB8(70, 82, 104);
    int y;
    cv_fill_rect(s, 8, 78, 16, 5, RGB8(122, 126, 140));
    cv_fill_rect(s, 7, 76, 18, 3, RGB8(150, 154, 168));
    for (y = 26; y <= 76; y++) {
        int t = (y - 26) * 256 / 50;
        int w = 10 + ((4 * t) >> 8);
        uint16_t c = (((y - 26) / 8) & 1) ? red : white;
        cv_fill_rect(s, 16 - w / 2, y, w, 1, c);
    }
    /* small tower windows */
    cv_fill_rect(s, 15, 60, 3, 4, dark);
    cv_fill_rect(s, 15, 42, 3, 4, dark);
    /* gallery + lamp room */
    cv_fill_rect(s, 5, 23, 22, 3, dark);
    cv_fill_rect(s, 4, 21, 2, 4, dark);
    cv_fill_rect(s, 26, 21, 2, 4, dark);
    cv_fill_rect(s, 9, 11, 14, 12, RGB8(255, 238, 150));
    cv_fill_rect(s, 9, 11, 14, 1, dark);
    cv_fill_rect(s, 9, 22, 14, 1, dark);
    cv_fill_rect(s, 12, 11, 1, 12, dark);
    cv_fill_rect(s, 19, 11, 1, 12, dark);
    cv_roof(s, 16, 2, 11, 4, 18, red, RGB8(170, 56, 54));
    /* door */
    cv_round_rect(s, 12, 66, 8, 12, 3, RGB8(84, 62, 52));
    cv_pix(s, 18, 72, COL_GOLD);
}

static void build_tree(Sprite *s, int v)
{
    uint16_t trunk = RGB8(120, 84, 56), trunk_l = RGB8(152, 112, 76);
    uint16_t c0 = v ? RGB8(46, 128, 70) : RGB8(40, 120, 64);
    uint16_t c1 = v ? RGB8(70, 160, 86) : RGB8(62, 154, 82);
    uint16_t c2 = v ? RGB8(112, 202, 112) : RGB8(104, 194, 108);
    cv_fill_rect(s, 12, 23, 4, 12, trunk);
    cv_fill_rect(s, 12, 25, 1, 9, trunk_l);
    cv_fill_rect(s, 10, 33, 2, 2, trunk);
    cv_fill_rect(s, 16, 33, 2, 2, trunk);
    if (v == 0) {
        cv_fill_circle(s, 14, 15, 11, c0);
        cv_fill_circle(s, 9, 13, 7, c1);
        cv_fill_circle(s, 19, 12, 7, c1);
        cv_fill_circle(s, 14, 9, 7, c1);
        cv_fill_circle(s, 11, 11, 4, c2);
        cv_fill_circle(s, 18, 13, 3, c2);
    } else {
        cv_fill_circle(s, 14, 14, 10, c0);
        cv_fill_circle(s, 14, 8, 9, c1);
        cv_fill_circle(s, 8, 15, 6, c1);
        cv_fill_circle(s, 20, 15, 6, c1);
        cv_fill_circle(s, 12, 10, 4, c2);
        cv_fill_circle(s, 17, 14, 3, c2);
    }
}

static void build_flower(Sprite *s, int v)
{
    static const uint8_t petal_rgb[3][3] = { { 255, 130, 180 }, { 255, 220, 80 }, { 200, 140, 255 } };
    uint16_t petal = RGB8(petal_rgb[v][0], petal_rgb[v][1], petal_rgb[v][2]);
    uint16_t stem = RGB8(70, 160, 80), leaf = RGB8(110, 200, 110);
    cv_fill_rect(s, 6, 9, 2, 10, stem);
    cv_fill_rect(s, 3, 13, 3, 2, leaf);
    cv_fill_rect(s, 8, 15, 3, 2, leaf);
    cv_fill_circle(s, 7, 6, 4, petal);
    cv_fill_circle(s, 3, 7, 2, petal);
    cv_fill_circle(s, 11, 7, 2, petal);
    cv_fill_circle(s, 7, 3, 2, petal);
    cv_fill_rect(s, 6, 5, 2, 2, COL_GOLD);
}

static void build_sprout(Sprite *s)
{
    uint16_t stem = RGB8(70, 160, 80), leaf = RGB8(110, 200, 110);
    cv_fill_rect(s, 4, 5, 2, 6, stem);
    cv_fill_rect(s, 1, 4, 3, 2, leaf);
    cv_fill_rect(s, 6, 6, 3, 2, leaf);
}

static void build_gather(Sprite *s, int berry)
{
    if (!berry) {
        cv_round_rect(s, 1, 5, 12, 4, 2, RGB8(150, 104, 66));
        cv_round_rect(s, 5, 2, 12, 4, 2, RGB8(178, 126, 80));
        cv_fill_rect(s, 2, 7, 2, 2, RGB8(214, 176, 120));
        cv_fill_rect(s, 6, 4, 2, 2, RGB8(224, 188, 132));
        cv_fill_rect(s, 7, 1, 4, 1, RGB8(100, 180, 100));
        cv_fill_rect(s, 9, 0, 1, 1, RGB8(100, 180, 100));
    } else {
        cv_fill_circle(s, 9, 9, 7, RGB8(40, 126, 68));
        cv_fill_circle(s, 5, 8, 4, RGB8(62, 154, 84));
        cv_fill_circle(s, 13, 8, 4, RGB8(62, 154, 84));
        cv_fill_rect(s, 6, 5, 2, 2, RGB8(244, 80, 110));
        cv_fill_rect(s, 11, 6, 2, 2, RGB8(244, 80, 110));
        cv_fill_rect(s, 8, 10, 2, 2, RGB8(244, 80, 110));
        cv_fill_rect(s, 13, 11, 2, 2, RGB8(244, 80, 110));
        cv_pix(s, 7, 4, RGB8(120, 210, 120));
    }
}

static void build_fish(Sprite *s)
{
    cv_fill_ellipse(s, 6, 3, 5, 2, RGB8(26, 54, 100));
    cv_fill_rect(s, 0, 2, 2, 1, RGB8(26, 54, 100));
    cv_fill_rect(s, 0, 4, 2, 1, RGB8(26, 54, 100));
    cv_pix(s, 8, 3, RGB8(140, 200, 255));
}

/* ---- v1.1.0: 비밀 섬 sprites ---- */

static void build_palm(Sprite *s, int v)
{
    uint16_t trunk = RGB8(156, 114, 72), trunk_d = RGB8(116, 82, 54);
    uint16_t leaf = RGB8(40, 172, 112), leaf2 = RGB8(92, 220, 138), leaf3 = RGB8(24, 132, 98);
    int i;
    for (i = 0; i < 28; i++) {
        int y = 39 - i;
        int x = 13 + ((i * 5) / 28) * (v ? 1 : -1) / 2 + (v ? 1 : 0);
        cv_fill_rect(s, x, y, 4, 1, (i % 4 == 0) ? trunk_d : trunk);
    }
    {
        int cx = 16 + (v ? 2 : 0), cy = 12;
        cv_fill_ellipse(s, cx - 8, cy, 8, 3, leaf);
        cv_fill_ellipse(s, cx + 8, cy, 8, 3, leaf);
        cv_fill_ellipse(s, cx - 5, cy - 5, 6, 3, leaf2);
        cv_fill_ellipse(s, cx + 5, cy - 5, 6, 3, leaf2);
        cv_fill_ellipse(s, cx, cy + 1, 4, 7, leaf3);
        cv_fill_circle(s, cx, cy - 1, 4, leaf2);
        cv_fill_circle(s, cx - 3, cy + 4, 2, RGB8(124, 88, 54));
        cv_fill_circle(s, cx + 4, cy + 4, 2, RGB8(124, 88, 54));
        cv_pix(s, cx - 9, cy - 1, leaf3);
        cv_pix(s, cx + 10, cy - 1, leaf3);
    }
}

static void build_ancient(Sprite *s, int v)
{
    uint16_t trunk = RGB8(98, 84, 78), trunk_d = RGB8(68, 58, 56), root = RGB8(78, 66, 62);
    uint16_t c0 = RGB8(20, 126, 116), c1 = RGB8(38, 168, 146), c2 = RGB8(86, 218, 190);
    int i;
    cv_fill_rect(s, 13, 22, 7, 18, trunk);
    cv_fill_rect(s, 14, 24, 2, 14, RGB8(126, 110, 100));
    cv_fill_rect(s, 8, 37, 6, 3, root);
    cv_fill_rect(s, 19, 37, 6, 3, root);
    for (i = 0; i < 4; i++) cv_fill_rect(s, 6 + i * 6, 40, 5, 2, root);
    if (v == 0) {
        cv_fill_circle(s, 16, 16, 13, c0);
        cv_fill_circle(s, 9, 18, 8, c1);
        cv_fill_circle(s, 23, 18, 8, c1);
        cv_fill_circle(s, 16, 10, 9, c1);
        cv_fill_circle(s, 12, 13, 5, c2);
        cv_fill_circle(s, 21, 15, 4, c2);
    } else {
        cv_fill_circle(s, 16, 15, 12, c0);
        cv_fill_circle(s, 16, 8, 9, c1);
        cv_fill_circle(s, 8, 15, 6, c1);
        cv_fill_circle(s, 24, 15, 6, c1);
        cv_fill_circle(s, 13, 10, 4, c2);
        cv_fill_circle(s, 20, 17, 3, c2);
    }
    cv_pix(s, 8, 12, COL_GOLD); cv_pix(s, 24, 12, COL_GOLD);
    cv_pix(s, 16, 5, RGB8(255, 240, 170)); cv_pix(s, 14, 20, COL_GOLD);
    cv_pix(s, 22, 22, RGB8(255, 240, 170)); cv_pix(s, 10, 24, COL_GOLD);
    (void)trunk_d;
}

static void build_shrine(Sprite *s)
{
    uint16_t stone = RGB8(176, 170, 208), stone_l = RGB8(214, 210, 238), stone_d = RGB8(116, 110, 154);
    uint16_t moss = RGB8(86, 176, 120), gold = RGB8(255, 216, 110), cyan = RGB8(130, 236, 240);
    int y;
    /* stepped stone platform */
    cv_fill_rect(s, 4, 68, 52, 5, stone_d);
    cv_fill_rect(s, 8, 63, 44, 5, stone);
    cv_fill_rect(s, 12, 58, 36, 5, stone_l);
    /* two great pillars */
    cv_fill_rect(s, 7, 20, 12, 39, stone);
    cv_fill_rect(s, 7, 20, 3, 39, stone_l);
    cv_fill_rect(s, 16, 20, 3, 39, stone_d);
    cv_fill_rect(s, 41, 20, 12, 39, stone);
    cv_fill_rect(s, 41, 20, 3, 39, stone_l);
    cv_fill_rect(s, 50, 20, 3, 39, stone_d);
    /* pillar caps */
    cv_fill_rect(s, 5, 17, 16, 4, stone_d);
    cv_fill_rect(s, 39, 17, 16, 4, stone_d);
    /* broken arch lintel */
    cv_fill_rect(s, 5, 13, 20, 5, stone);
    cv_fill_rect(s, 35, 13, 20, 5, stone);
    cv_fill_rect(s, 24, 10, 12, 3, stone_l);
    /* glowing rune seams on pillars */
    for (y = 26; y <= 52; y += 7) {
        cv_fill_rect(s, 11, y, 4, 2, cyan);
        cv_fill_rect(s, 45, y, 4, 2, cyan);
    }
    cv_fill_rect(s, 12, 33, 2, 2, gold);
    cv_fill_rect(s, 46, 40, 2, 2, gold);
    /* central golden orb + halo */
    cv_fill_circle(s, 30, 33, 11, RGB8(120, 96, 48));
    cv_fill_circle(s, 30, 33, 9, gold);
    cv_fill_circle(s, 30, 33, 5, RGB8(255, 248, 214));
    cv_fill_circle(s, 30, 33, 2, COL_WHITE);
    /* rays */
    cv_line(s, 30, 18, 30, 22, gold);
    cv_line(s, 15, 33, 19, 33, gold);
    cv_line(s, 41, 33, 45, 33, gold);
    cv_line(s, 20, 23, 23, 26, gold);
    cv_line(s, 40, 23, 37, 26, gold);
    cv_line(s, 20, 43, 23, 40, gold);
    cv_line(s, 40, 43, 37, 40, gold);
    /* three rune slots at the base */
    cv_fill_circle(s, 21, 47, 3, stone_d);
    cv_fill_circle(s, 30, 47, 3, stone_d);
    cv_fill_circle(s, 39, 47, 3, stone_d);
    cv_pix(s, 21, 47, cyan); cv_pix(s, 30, 47, gold); cv_pix(s, 39, 47, gold);
    /* moss & vines */
    cv_fill_rect(s, 6, 56, 4, 3, moss);
    cv_fill_rect(s, 49, 50, 4, 4, moss);
    cv_line(s, 19, 20, 21, 30, moss);
    cv_line(s, 41, 22, 39, 34, moss);
    cv_fill_rect(s, 14, 60, 3, 3, moss);
    cv_fill_rect(s, 40, 62, 5, 2, moss);
    /* cracks */
    cv_line(s, 9, 38, 14, 44, stone_d);
    cv_line(s, 47, 28, 51, 34, stone_d);
}

static void build_lantern(Sprite *s)
{
    uint16_t stone = RGB8(168, 160, 196), stone_d = RGB8(112, 104, 146);
    uint16_t gold = RGB8(255, 212, 92), gold_d = RGB8(196, 142, 52), white = RGB8(255, 248, 216);
    cv_fill_rect(s, 5, 50, 14, 5, stone_d);
    cv_fill_rect(s, 7, 46, 10, 5, stone);
    cv_fill_rect(s, 9, 30, 6, 17, stone);
    cv_fill_rect(s, 9, 30, 2, 17, RGB8(206, 200, 230));
    /* lantern box */
    cv_round_rect(s, 4, 15, 16, 16, 2, gold_d);
    cv_fill_rect(s, 6, 17, 12, 12, RGB8(80, 62, 40));
    cv_fill_rect(s, 8, 19, 8, 8, gold);
    cv_fill_rect(s, 10, 21, 4, 4, white);
    cv_fill_rect(s, 11, 22, 2, 2, COL_WHITE);
    /* lattice */
    cv_fill_rect(s, 12, 17, 1, 12, RGB8(80, 62, 40));
    cv_fill_rect(s, 6, 23, 12, 1, RGB8(80, 62, 40));
    /* roof */
    cv_fill_rect(s, 2, 13, 20, 3, gold);
    cv_fill_rect(s, 7, 9, 10, 4, gold_d);
    cv_fill_rect(s, 10, 4, 4, 5, gold);
    cv_fill_circle(s, 12, 3, 2, white);
    /* tassel & 420 dots */
    cv_fill_rect(s, 11, 31, 2, 5, gold_d);
    cv_fill_circle(s, 12, 37, 2, gold);
    cv_pix(s, 12, 21, gold_d); /* tiny 420-like emblem */
    cv_pix(s, 10, 24, gold_d); cv_pix(s, 14, 24, gold_d);
}

static void build_brazier(Sprite *s, int lit)
{
    uint16_t stone = RGB8(146, 140, 172), stone_d = RGB8(92, 86, 122);
    cv_fill_rect(s, 3, 16, 10, 3, stone_d);
    cv_fill_rect(s, 2, 10, 12, 6, stone);
    cv_fill_rect(s, 4, 8, 8, 3, stone_d);
    cv_fill_rect(s, 4, 18, 2, 2, stone_d);
    cv_fill_rect(s, 10, 18, 2, 2, stone_d);
    if (lit) {
        cv_fill_circle(s, 8, 6, 4, RGB8(255, 128, 48));
        cv_fill_circle(s, 8, 4, 3, RGB8(255, 186, 64));
        cv_fill_circle(s, 8, 5, 2, RGB8(255, 244, 180));
        cv_pix(s, 5, 2, RGB8(255, 200, 90));
        cv_pix(s, 11, 1, RGB8(255, 220, 120));
    } else {
        cv_fill_rect(s, 5, 7, 6, 2, RGB8(66, 60, 88));
        cv_pix(s, 7, 6, RGB8(120, 114, 150));
    }
}

static void build_boat(Sprite *s)
{
    uint16_t hull = RGB8(176, 116, 68), hull_d = RGB8(118, 76, 48), trim = RGB8(238, 196, 128);
    /* hull */
    cv_fill_ellipse(s, 23, 20, 21, 7, hull_d);
    cv_fill_ellipse(s, 23, 19, 19, 6, hull);
    cv_fill_rect(s, 5, 17, 36, 2, trim);
    cv_fill_rect(s, 4, 14, 4, 4, hull_d);
    cv_fill_rect(s, 38, 13, 4, 5, hull_d);
    cv_line(s, 6, 22, 40, 22, hull_d);
    /* mast + sail with ㅍ */
    cv_fill_rect(s, 22, 1, 2, 19, RGB8(118, 84, 56));
    cv_round_rect(s, 11, 3, 23, 15, 3, RGB8(248, 240, 222));
    cv_rect(s, 11, 3, 23, 15, RGB8(196, 178, 150));
    cv_fill_rect(s, 12, 9, 21, 1, RGB8(228, 214, 190));
    cv_jamo(s, 18, 5, CONS_PIEUP, 1, RGB8(34, 132, 86), 0);
    /* little golden prow lantern */
    cv_fill_circle(s, 41, 11, 3, COL_GOLD);
    cv_fill_circle(s, 41, 11, 1, COL_WHITE);
    cv_line(s, 41, 8, 38, 14, hull_d);
}

/* ====================================================================== */
/*  ground tile textures                                                   */
/* ====================================================================== */

static uint16_t tile_tex[T_COUNT][16][16];
static uint16_t water_tex[2][16][16];
static uint16_t isl_tex[T_COUNT][16][16];
static uint16_t sea_tex[2][16][16];
static uint8_t kind_map[WORLD_H][WORLD_W];
static int kind_map_area = -1;

static void build_kind_map(int area)
{
    int x, y;
    for (y = 0; y < WORLD_H; y++)
        for (x = 0; x < WORLD_W; x++) kind_map[y][x] = (uint8_t)map_tile_kind_area(area, x, y);
    kind_map_area = area;
}

static void build_textures(void)
{
    int x, y;
    build_kind_map(0);

    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            uint32_t h = h32((uint32_t)(x * 73 + y * 191 + 7));
            /* grass */
            {
                uint16_t c = RGB8(122, 196, 108);
                if (((x + y) & 7) == 0) c = RGB8(114, 186, 102);
                if ((h & 31) == 0) c = RGB8(142, 214, 122);
                if ((h & 63) == 1) c = RGB8(100, 172, 92);
                tile_tex[T_GRASS][y][x] = c;
            }
            /* meadow: grass + tiny flowers */
            {
                uint16_t c = RGB8(120, 194, 108);
                if ((h & 31) == 0) c = RGB8(146, 216, 126);
                if (y == 3 && (x == 3 || x == 11)) c = RGB8(255, 176, 206);
                if (y == 4 && (x == 3 || x == 11)) c = RGB8(255, 232, 140);
                if (y == 10 && x == 7) c = RGB8(255, 255, 255);
                if (y == 1 && x == 13) c = RGB8(190, 160, 255);
                if (y == 12 && x == 2) c = RGB8(255, 176, 206);
                tile_tex[T_MEADOW][y][x] = c;
            }
            /* stone / plaza bricks */
            {
                uint16_t c = RGB8(232, 220, 188);
                if ((y % 5) == 4) c = RGB8(196, 180, 146);
                if (((x + ((y / 5) & 1) * 4) % 8) == 0 && (y % 5) != 4) c = RGB8(208, 194, 160);
                if ((h & 127) == 3) c = RGB8(242, 232, 204);
                tile_tex[T_STONE][y][x] = c;
            }
            /* dirt path */
            {
                uint16_t c = RGB8(196, 152, 104);
                if ((h & 31) == 0) c = RGB8(170, 128, 86);
                if ((h & 127) == 1) c = RGB8(214, 172, 124);
                if ((y & 7) == 0) c = RGB8(186, 142, 96);
                tile_tex[T_DIRT][y][x] = c;
            }
            /* soil (flower bed) */
            {
                uint16_t c = RGB8(120, 84, 56);
                if (x == 0 || x == 15 || y == 0 || y == 15) c = RGB8(86, 58, 38);
                if ((y % 4) == 2) c = RGB8(104, 72, 48);
                tile_tex[T_SOIL][y][x] = c;
            }
            /* bridge (wood planks, vertical travel) */
            {
                uint16_t c = RGB8(178, 124, 72);
                if ((x % 4) == 0) c = RGB8(132, 88, 50);
                if (x == 0 || x == 15) c = RGB8(104, 68, 44);
                if (y == 0 || y == 15) c = RGB8(150, 102, 60);
                if ((h & 31) == 5) c = RGB8(198, 144, 90);
                tile_tex[T_BRIDGE][y][x] = c;
            }
            /* water variant 0 & 1 */
            {
                uint16_t c0 = RGB8(64, 138, 214), c1 = RGB8(58, 128, 204);
                if (y == 4 && ((x + 2) % 8) < 4) c0 = RGB8(118, 182, 240);
                if (y == 5 && ((x + 2) % 8) < 2) c0 = RGB8(92, 162, 228);
                if (y == 11 && ((x + 5) % 8) < 4) c0 = RGB8(104, 174, 236);
                if ((h & 127) == 2) c0 = RGB8(140, 198, 246);
                if (y == 2 && ((x + 6) % 8) < 3) c1 = RGB8(118, 182, 240);
                if (y == 9 && ((x + 1) % 8) < 4) c1 = RGB8(92, 162, 228);
                if (y == 13 && ((x + 3) % 8) < 2) c1 = RGB8(140, 198, 246);
                if ((h & 127) == 2) c1 = RGB8(126, 190, 244);
                water_tex[0][y][x] = c0;
                water_tex[1][y][x] = c1;
            }
            /* v1.1.0: sand + secret island tiles + turquoise sea */
            {
                uint16_t c = RGB8(238, 216, 164);
                if ((y & 7) == 3) c = RGB8(228, 202, 148);
                if ((y & 7) == 4 && ((x + y) & 3) == 0) c = RGB8(244, 224, 176);
                if ((h & 63) == 4) c = RGB8(250, 236, 196);
                if (y == 11 && x == 5) c = RGB8(255, 170, 190);
                if (y == 2 && x == 12) c = RGB8(255, 244, 214);
                tile_tex[T_SAND][y][x] = c;
                isl_tex[T_SAND][y][x] = c;
            }
            /* island lush grass */
            {
                uint16_t c = RGB8(96, 198, 132);
                if (((x + y) & 7) == 0) c = RGB8(88, 188, 124);
                if ((h & 31) == 0) c = RGB8(120, 220, 152);
                if ((h & 63) == 1) c = RGB8(76, 172, 114);
                isl_tex[T_GRASS][y][x] = c;
            }
            /* island meadow */
            {
                uint16_t c = RGB8(98, 200, 136);
                if ((h & 31) == 0) c = RGB8(128, 226, 160);
                if (y == 3 && (x == 3 || x == 11)) c = RGB8(255, 176, 206);
                if (y == 4 && (x == 3 || x == 11)) c = RGB8(255, 232, 140);
                if (y == 11 && x == 7) c = RGB8(255, 255, 255);
                if (y == 12 && x == 2) c = RGB8(190, 160, 255);
                isl_tex[T_MEADOW][y][x] = c;
            }
            /* island ruin stone: lavender stone with golden seams */
            {
                uint16_t c = RGB8(196, 188, 224);
                if ((y % 5) == 4) c = RGB8(150, 142, 186);
                if (((x + ((y / 5) & 1) * 4) % 8) == 0 && (y % 5) != 4) c = RGB8(172, 164, 204);
                if ((h & 127) == 3) c = RGB8(214, 206, 240);
                if (y == 6 && (x == 2 || x == 12)) c = RGB8(255, 220, 120);
                isl_tex[T_STONE][y][x] = c;
            }
            /* island warm sand path */
            {
                uint16_t c = RGB8(216, 184, 130);
                if ((h & 31) == 0) c = RGB8(196, 164, 114);
                if ((h & 127) == 1) c = RGB8(232, 204, 150);
                if ((y & 7) == 0) c = RGB8(206, 174, 124);
                isl_tex[T_DIRT][y][x] = c;
            }
            /* island pale wood dock */
            {
                uint16_t c = RGB8(204, 156, 104);
                if ((x % 4) == 0) c = RGB8(156, 112, 74);
                if (x == 0 || x == 15) c = RGB8(124, 88, 60);
                if (y == 0 || y == 15) c = RGB8(176, 128, 86);
                if ((h & 31) == 5) c = RGB8(224, 176, 124);
                isl_tex[T_BRIDGE][y][x] = c;
            }
            isl_tex[T_SOIL][y][x] = RGB8(150, 114, 82);
            /* turquoise island sea (two animation frames) */
            {
                uint16_t s0 = RGB8(46, 188, 200), s1 = RGB8(40, 170, 190);
                if (y == 3 && ((x + 1) % 8) < 4) s0 = RGB8(120, 228, 232);
                if (y == 4 && ((x + 1) % 8) < 2) s0 = RGB8(86, 212, 224);
                if (y == 10 && ((x + 4) % 8) < 4) s0 = RGB8(104, 220, 228);
                if ((h & 127) == 2) s0 = RGB8(152, 240, 242);
                if (y == 1 && ((x + 5) % 8) < 3) s1 = RGB8(120, 228, 232);
                if (y == 8 && ((x + 2) % 8) < 4) s1 = RGB8(86, 212, 224);
                if (y == 13 && ((x + 3) % 8) < 2) s1 = RGB8(152, 240, 242);
                if ((h & 127) == 2) s1 = RGB8(140, 234, 240);
                sea_tex[0][y][x] = s0;
                sea_tex[1][y][x] = s1;
                isl_tex[T_WATER][y][x] = s0;
            }
        }
    }
}

/* ====================================================================== */
/*  rolling-log projection LUT                                             */
/* ====================================================================== */

#define RL_F        160
#define RL_HOR      130
#define RL_HC       85
#define RL_R        300
#define RL_D0       140
#define RL_CAM_BACK 60
#define RL_ARCH_A   34
#define RL_LUT      512

static int32_t rl_z_q8[RL_LUT + 2];
static int32_t rl_y_q8[RL_LUT + 2];
static int32_t rl_s_max_q8;
static int32_t dx2_tab[VIEW_W];
static int32_t curve_q[VIEW_H];
static int32_t row_z_q8[VIEW_H];
static int32_t row_wy_q8[VIEW_H];

static int32_t row_step_q16[VIEW_H];
static int32_t row_base_q16[VIEW_H];

static double rl_dcos(double x)
{
    double x2 = x * x, term = 1.0, sum = 1.0;
    int n;
    for (n = 1; n < 16; n++) { term *= -x2 / (double)((2 * n - 1) * (2 * n)); sum += term; }
    return sum;
}
static double rl_dsin(double x)
{
    double x2 = x * x, term = x, sum = x;
    int n;
    for (n = 1; n < 16; n++) { term *= -x2 / (double)((2 * n) * (2 * n + 1)); sum += term; }
    return sum;
}

static void build_rl_lut(void)
{
    double alpha_max = 0.0, best_y = 1e9;
    int i;
    /* find the tangent (highest projected ground point) */
    for (i = 0; i <= 2000; i++) {
        double al = (double)i / 2000.0 * 3.14159265 * 0.98;
        double Z = RL_D0 + RL_R * (1.0 - rl_dcos(al));
        double Y = RL_R * rl_dsin(al);
        double y = RL_HOR - RL_F * (Y - RL_HC) / Z;
        if (y < best_y) { best_y = y; alpha_max = al; }
    }
    for (i = 0; i <= RL_LUT; i++) {
        double al = alpha_max * (double)i / (double)RL_LUT;
        double Z = RL_D0 + RL_R * (1.0 - rl_dcos(al));
        double Y = RL_R * rl_dsin(al);
        double y = RL_HOR - RL_F * (Y - RL_HC) / Z;
        rl_z_q8[i] = (int32_t)(Z * 256.0 + 0.5);
        rl_y_q8[i] = (int32_t)(y * 256.0 + 0.5);
    }
    rl_z_q8[RL_LUT + 1] = rl_z_q8[RL_LUT];
    rl_y_q8[RL_LUT + 1] = rl_y_q8[RL_LUT];
    rl_s_max_q8 = (int32_t)(RL_R * alpha_max * 256.0);

    for (i = 0; i < VIEW_W; i++) { int d = i - 128; dx2_tab[i] = d * d; }
    for (i = 0; i < VIEW_H; i++) {
        double g;
        if (i < 60) g = 1.0;
        else if (i >= 150) g = 0.0;
        else g = (double)(150 - i) / 90.0;
        curve_q[i] = (int32_t)(4.0 * RL_ARCH_A * g);
    }
}

/* build the per-screen-row tables for this frame */
static void rl_build_rows(int py)
{
    int yy;
    int32_t cam_base_q8 = (py + RL_CAM_BACK) << 8;
    int32_t prev_y = rl_y_q8[0], prev_z = rl_z_q8[0];
    int32_t prev_s = 0;
    int i;
    for (yy = 0; yy < VIEW_H; yy++) { row_z_q8[yy] = -1; row_wy_q8[yy] = 0; }
    for (i = 1; i <= RL_LUT; i++) {
        int32_t y = rl_y_q8[i];
        int32_t z = rl_z_q8[i];
        int32_t s = (int32_t)(((int64_t)rl_s_max_q8 * i) / RL_LUT);
        if (y < prev_y) {
            int y0 = (y + 255) >> 8;
            int y1 = prev_y >> 8;
            if (y0 < 0) y0 = 0;
            if (y1 > VIEW_H - 1) y1 = VIEW_H - 1;
            for (yy = y0; yy <= y1; yy++) {
                int32_t den = prev_y - y;
                int32_t t_q8;
                if (den <= 0) continue;
                t_q8 = ((prev_y - (yy << 8)) << 8) / den;
                row_z_q8[yy] = prev_z + (((z - prev_z) * t_q8) >> 8);
                row_wy_q8[yy] = cam_base_q8 - (prev_s + (((s - prev_s) * t_q8) >> 8));
            }
            prev_y = y; prev_z = z; prev_s = s;
        }
    }
    for (yy = 0; yy < VIEW_H; yy++) {
        if (row_z_q8[yy] > 0) {
            int32_t zq = row_z_q8[yy];
            row_step_q16[yy] = (zq << 8) / RL_F;   /* (Z/160) px per screen px in Q16 */
        } else {
            row_step_q16[yy] = 0;
        }
    }
    (void)row_base_q16;
}

/* project a world point standing on the cylinder ground */
static int rl_project(const Game *g, int wx, int wy, int *sx, int *by, int *scale_q8)
{
    int cam_base_q8 = (g->py + RL_CAM_BACK) << 8;
    int s_q8 = cam_base_q8 - wy * 256;
    int idx_q8, idx, frac, z_q8, y_q8, x, yc, arch;
    if (s_q8 <= 0 || s_q8 >= rl_s_max_q8) return 0;
    idx_q8 = (int)(((int64_t)s_q8 * RL_LUT << 8) / rl_s_max_q8);
    idx = idx_q8 >> 8;
    if (idx < 0) idx = 0;
    if (idx >= RL_LUT) idx = RL_LUT - 1;
    frac = idx_q8 & 255;
    z_q8 = rl_z_q8[idx] + (((rl_z_q8[idx + 1] - rl_z_q8[idx]) * frac) >> 8);
    y_q8 = rl_y_q8[idx] + (((rl_y_q8[idx + 1] - rl_y_q8[idx]) * frac) >> 8);
    if (z_q8 <= 0) return 0;
    x = 128 + (int)(((int64_t)(wx * 256 - g->cam_x_q8) * RL_F) / z_q8);
    yc = y_q8 >> 8;
    if (yc < 0) yc = 0;
    if (yc > VIEW_H - 1) yc = VIEW_H - 1;
    arch = (dx2_tab[x < 0 ? 0 : (x > VIEW_W - 1 ? VIEW_W - 1 : x)] * curve_q[yc]) >> 16;
    if (sx) *sx = x;
    if (by) *by = (y_q8 >> 8) + arch;
    if (scale_q8) *scale_q8 = (RL_F * 65536) / z_q8;
    return z_q8;
}

/* ====================================================================== */
/*  sky + ground                                                           */
/* ====================================================================== */

static void sky_colors(int phase, uint16_t *top, uint16_t *mid, uint16_t *bot)
{
    if (phase == TIME_SUNSET) {
        *top = RGB8(64, 48, 128); *mid = RGB8(228, 120, 110); *bot = RGB8(255, 206, 128);
    } else if (phase == TIME_NIGHT) {
        *top = RGB8(8, 12, 40); *mid = RGB8(18, 28, 74); *bot = RGB8(40, 52, 110);
    } else {
        *top = RGB8(96, 176, 248); *mid = RGB8(150, 214, 255); *bot = RGB8(214, 240, 255);
    }
}

static void draw_sky(uint16_t *fb, const Game *g, int phase)
{
    uint16_t c0, c1, c2;
    int y, x, i;
    sky_colors(phase, &c0, &c1, &c2);
    for (y = 0; y < VIEW_H; y++) {
        uint16_t c;
        if (y < 96) c = gfx_mix(c0, c1, (y * 16) / 96);
        else c = gfx_mix(c1, c2, ((y - 96) * 16) / 96);
        gfx_hline(fb, 0, VIEW_W - 1, y, c);
    }
    /* stars at night (or golden mode glow) */
    if (phase == TIME_NIGHT) {
        for (i = 0; i < 70; i++) {
            uint32_t h = h32((uint32_t)(i * 977 + 13));
            int sx = (int)(h % VIEW_W);
            int sy = (int)((h >> 9) % 120);
            int tw = (int)((g->frames / 6 + i * 5) % 16);
            uint16_t col = (tw < 8) ? RGB8(240, 244, 255) : RGB8(150, 170, 230);
            if (i % 7 == 0) gfx_star4(fb, sx, sy, 2, col);
            else gfx_pixel(fb, sx, sy, col);
            if (i % 5 == 0) gfx_pixel(fb, sx + 1, sy, col);
        }
    }
    /* sun / moon */
    if (phase == TIME_DAY) {
        int sx = 206, sy = 42;
        gfx_fill_circle(fb, sx, sy, 18, RGB8(255, 246, 190));
        gfx_fill_circle(fb, sx, sy, 13, RGB8(255, 236, 120));
        gfx_fill_circle(fb, sx, sy, 8, RGB8(255, 250, 220));
    } else if (phase == TIME_SUNSET) {
        int sx = 178, sy = 78;
        gfx_fill_circle(fb, sx, sy, 26, RGB8(255, 190, 120));
        gfx_fill_circle(fb, sx, sy, 20, RGB8(255, 158, 96));
        gfx_fill_circle(fb, sx, sy, 13, RGB8(255, 214, 140));
    } else {
        int sx = 208, sy = 38;
        gfx_fill_circle(fb, sx, sy, 15, RGB8(180, 196, 240));
        gfx_fill_circle(fb, sx, sy, 12, RGB8(248, 244, 214));
        gfx_fill_circle(fb, sx - 4, sy - 3, 3, RGB8(220, 214, 186));
        gfx_fill_circle(fb, sx + 4, sy + 4, 2, RGB8(220, 214, 186));
        gfx_fill_circle(fb, sx + 2, sy - 6, 2, RGB8(226, 220, 192));
    }
    /* drifting clouds */
    for (i = 0; i < 5; i++) {
        int cx = (int)(((int64_t)(i * 71 + g->frames / 5) % (VIEW_W + 96)) - 48);
        int cy = 16 + i * 12 + (i & 1) * 5;
        uint16_t cc = phase == TIME_DAY ? RGB8(252, 253, 255)
                    : (phase == TIME_SUNSET ? RGB8(255, 206, 186) : RGB8(52, 64, 116));
        uint16_t cd = phase == TIME_DAY ? RGB8(226, 240, 255)
                    : (phase == TIME_SUNSET ? RGB8(240, 160, 150) : RGB8(40, 52, 100));
        gfx_fill_circle(fb, cx, cy + 4, 8, cd);
        gfx_fill_circle(fb, cx - 10, cy + 5, 6, cd);
        gfx_fill_circle(fb, cx + 11, cy + 5, 7, cd);
        gfx_fill_circle(fb, cx, cy + 1, 7, cc);
        gfx_fill_circle(fb, cx - 9, cy + 3, 5, cc);
        gfx_fill_circle(fb, cx + 10, cy + 3, 6, cc);
    }
    (void)x;
}

static void draw_ground(uint16_t *fb, const Game *g)
{
    int x, y;
    int cam_x_px = g->cam_x_q8 >> 8;
    int isl = (g->area == 1);
    if (kind_map_area != g->area) build_kind_map(g->area);
    for (y = 0; y < VIEW_H; y++) {
        int cq = curve_q[y];
        int row_off = y * VIEW_W;
        for (x = 0; x < VIEW_W; x++) {
            int arch = (dx2_tab[x] * cq) >> 16;
            int yy = y - arch;
            int32_t zq, wx_q16, wx;
            int tx, ty;
            uint16_t c;
            if (yy < 0 || yy >= VIEW_H) continue;
            zq = row_z_q8[yy];
            if (zq < 0) continue;
            wx_q16 = (cam_x_px << 16) + (x - 128) * row_step_q16[yy];
            wx = wx_q16 >> 16;
            tx = wx >> 4;
            ty = row_wy_q8[yy] >> 12;
            if ((unsigned)tx < WORLD_W && (unsigned)ty < WORLD_H) {
                uint8_t kind = kind_map[ty][tx];
                if (isl) {
                    if (kind == T_WATER) {
                        int v = ((g->frames >> 4) + tx + ty) & 1;
                        c = sea_tex[v][(row_wy_q8[yy] >> 8) & 15][wx & 15];
                    } else {
                        c = isl_tex[kind][(row_wy_q8[yy] >> 8) & 15][wx & 15];
                    }
                } else if (kind == T_WATER) {
                    int v = ((g->frames >> 4) + tx + ty) & 1;
                    c = water_tex[v][(row_wy_q8[yy] >> 8) & 15][wx & 15];
                } else {
                    c = tile_tex[kind][(row_wy_q8[yy] >> 8) & 15][wx & 15];
                }
            } else if (isl) {
                c = sea_tex[((g->frames >> 4)) & 1][(row_wy_q8[yy] >> 8) & 15][wx & 15];
            } else {
                c = tile_tex[T_GRASS][(row_wy_q8[yy] >> 8) & 15][wx & 15];
            }
            fb[row_off + x] = c;
        }
    }
}

/* soft bluish haze toward the horizon */
static void draw_haze(uint16_t *fb, const Game *g, int phase)
{
    uint16_t hz = phase == TIME_DAY ? RGB8(196, 228, 255)
                : (phase == TIME_SUNSET ? RGB8(255, 196, 140) : RGB8(54, 66, 128));
    int x, y;
    for (y = 0; y < 100; y++) {
        int cq = curve_q[y];
        int t = ((100 - y) * 5) / 100;
        if (t <= 0) continue;
        for (x = 0; x < VIEW_W; x++) {
            int arch = (dx2_tab[x] * cq) >> 16;
            int yy = y - arch;
            if (yy < 0 || yy >= VIEW_H) continue;
            if (row_z_q8[yy] < 0) continue;
            gfx_pixel_mix(fb, x, y, hz, t);
        }
    }
    (void)g;
}

/* ====================================================================== */
/*  sprite blitting, shadows                                               */
/* ====================================================================== */

static void blit_sprite(uint16_t *fb, const Sprite *s, int cx, int by, int scale_q8, int sway_px)
{
    int dw, dh, x0, y0, anchor, dy;
    if (!s || !s->px || s->w <= 0 || s->h <= 0) return;
    dw = (s->w * scale_q8) >> 8;
    dh = (s->h * scale_q8) >> 8;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    if (dw > 380 || dh > 380) return;
    x0 = cx - dw / 2;
    y0 = by - dh;
    anchor = (dh * 7) / 10;
    for (dy = 0; dy < dh; dy++) {
        int py = y0 + dy;
        int sy, off = 0;
        const uint16_t *row;
        uint32_t acc = 0, step;
        int base_x, dx;
        if (py < 0 || py >= VIEW_H) continue;
        sy = (dy * s->h) / dh;
        if (sy >= s->h) sy = s->h - 1;
        row = s->px + sy * s->w;
        if (sway_px && dy < anchor) off = (sway_px * (anchor - dy)) / anchor;
        base_x = x0 + off;
        step = ((uint32_t)s->w << 16) / (uint32_t)dw;
        for (dx = 0; dx < dw; dx++) {
            int sx = (int)(acc >> 16);
            uint16_t c;
            acc += step;
            if (sx >= s->w) sx = s->w - 1;
            c = row[sx];
            if (!c) continue;
            {
                int px = base_x + dx;
                if ((unsigned)px < VIEW_W) fb[py * VIEW_W + px] = c;
            }
        }
    }
}

static void draw_shadow(uint16_t *fb, int cx, int by, int rx, int ry)
{
    uint16_t sh = RGB8(24, 32, 46);
    int dy;
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;
    for (dy = -ry; dy <= ry; dy++) {
        int py = by + dy;
        int hw;
        if (py < 0 || py >= VIEW_H) continue;
        hw = (rx * rx * (ry * ry - dy * dy));
        if (hw < 0) continue;
        hw = cv_isqrt(hw) / ry;
        {
            int dx;
            for (dx = -hw; dx <= hw; dx++) {
                int px = cx + dx;
                if ((unsigned)px < VIEW_W) gfx_pixel_mix(fb, px, py, sh, 8);
            }
        }
    }
}

/* ====================================================================== */
/*  world object collection + drawing                                      */
/* ====================================================================== */

#define ITEM_MAX 176
typedef struct {
    const Sprite *spr;
    int wx, wy;
    int sway;       /* 1 = gentle wind sway */
    int flip;       /* flip x */
    int shadow;     /* shadow half width in world px */
    int wx_h;       /* wall glow override (unused) */
    int z;
    int sx, by, sc;
    int bob;        /* screen bob px */
    int lift;       /* light lift */
} WorldItem;

static WorldItem items[ITEM_MAX];
static int item_n;

static void gen_world_trees(void)
{
    int x, y;
    tree_n = 0;
    for (y = 0; y < WORLD_H && tree_n < TREE_MAX; y++)
        for (x = 0; x < WORLD_W && tree_n < TREE_MAX; x++) {
            if (map_char(x, y) == 'T') {
                uint32_t h = h32((uint32_t)(x * 131 + y * 977));
                trees[tree_n].wx = (int16_t)(x * 16 + 8);
                trees[tree_n].wy = (int16_t)(y * 16 + 13);
                trees[tree_n].variant = (uint8_t)(h & 1);
                tree_n++;
            }
        }
    /* outer forest ring so the curved horizon stays lush */
    for (x = -144; x <= 528 && tree_n < TREE_MAX; x += 24) {
        int r;
        for (r = 0; r < 2; r++) {
            uint32_t h = h32((uint32_t)(x * 57 + r * 913 + 3));
            trees[tree_n].wx = (int16_t)(x + (int)(h % 9) - 4);
            trees[tree_n].wy = (int16_t)(-12 - r * 24 - (int)((h >> 5) % 7));
            trees[tree_n].variant = (uint8_t)((h >> 3) & 1);
            tree_n++;
            if (tree_n >= TREE_MAX) break;
        }
    }
    for (y = -8; y <= 296 && tree_n < TREE_MAX; y += 24) {
        int r;
        for (r = 0; r < 2; r++) {
            uint32_t h = h32((uint32_t)(y * 77 + r * 331 + 11));
            trees[tree_n].wx = (int16_t)(-12 - r * 24 - (int)((h >> 4) % 7));
            trees[tree_n].wy = (int16_t)(y + (int)(h % 9) - 4);
            trees[tree_n].variant = (uint8_t)((h >> 2) & 1);
            tree_n++;
            if (tree_n >= TREE_MAX) break;
            if (tree_n < TREE_MAX) {
                trees[tree_n].wx = (int16_t)(396 + r * 24 + (int)((h >> 4) % 7));
                trees[tree_n].wy = (int16_t)(y + (int)((h >> 8) % 9) - 4);
                trees[tree_n].variant = (uint8_t)((h >> 6) & 1);
                tree_n++;
            }
        }
    }
}

static void gen_island_trees(void)
{
    int x, y;
    isl_tree_n = 0;
    for (y = 0; y < WORLD_H && isl_tree_n < TREE_MAX; y++)
        for (x = 0; x < WORLD_W && isl_tree_n < TREE_MAX; x++) {
            if (map_char_area(1, x, y) == 'T') {
                isl_trees[isl_tree_n].wx = (int16_t)(x * 16 + 8);
                isl_trees[isl_tree_n].wy = (int16_t)(y * 16 + 13);
                /* beach-edge palms, interior ancient luminous trees */
                isl_trees[isl_tree_n].variant = (uint8_t)((x < 7 || x > 16 || y >= 12) ? 0 : 1);
                isl_tree_n++;
            }
        }
}

static void add_item(const Game *g, const Sprite *spr, int wx, int wy, int sway, int shadow_w, int bob, int flip)
{
    int sx, by, sc, z;
    WorldItem *it;
    if (item_n >= ITEM_MAX || !spr || !spr->px) return;
    if (wx < g->cam_x_q8 / 256 - 230 || wx > g->cam_x_q8 / 256 + 230) return;
    z = rl_project(g, wx, wy, &sx, &by, &sc);
    if (z <= 0) return;
    if (sx < -120 || sx > VIEW_W + 120) return;
    it = &items[item_n++];
    it->spr = spr; it->wx = wx; it->wy = wy;
    it->sway = sway; it->shadow = shadow_w; it->flip = flip;
    it->z = z; it->sx = sx; it->by = by; it->sc = sc;
    it->bob = bob;
    it->lift = 0;
}

static void draw_items(uint16_t *fb, const Game *g)
{
    int i, j;
    /* insertion sort: far (large z) first */
    for (i = 1; i < item_n; i++) {
        WorldItem key = items[i];
        j = i - 1;
        while (j >= 0 && items[j].z < key.z) { items[j + 1] = items[j]; j--; }
        items[j + 1] = key;
    }
    for (i = 0; i < item_n; i++) {
        WorldItem *it = &items[i];
        if (it->shadow > 0) {
            int rx = (it->shadow * it->sc) >> 8;
            int ry = rx * 2 / 5;
            if (ry < 1) ry = 1;
            draw_shadow(fb, it->sx, it->by, rx, ry);
        }
        {
            int sway_px = 0;
            if (it->sway) {
                static const int8_t swt[16] = { 0, 1, 1, 2, 1, 0, -1, -1, -2, -1, 0, 1, 1, 2, 1, 0 };
                sway_px = swt[((g->frames >> 3) + (it->wx >> 4)) & 15];
            }
            blit_sprite(fb, it->spr, it->sx, it->by - it->bob, it->sc, sway_px);
        }
    }
    (void)g;
}

/* ====================================================================== */
/*  windows / lighthouse beam / fireflies / particles                      */
/* ====================================================================== */

typedef struct { int8_t dx, dy, w, h; } GlowRect; /* dx from centre, dy relative to bottom (negative up) */

static void draw_glows(uint16_t *fb, const Game *g, int phase)
{
    int i;
    uint16_t warm = RGB8(255, 232, 150);
    uint16_t warm2 = RGB8(255, 206, 110);
    if (phase == TIME_DAY && g->area == 0) return;

    if (g->area == 0) {
        for (i = 0; i < STR_COUNT_TOTAL; i++) {
            const StructureDef *d = &str_defs[i];
            int wx = ((int)d->tx * 2 + (int)d->tw) * 8;
            int wy = ((int)d->ty + (int)d->th) * 16 - 2;
            int sx, by, sc, z;
            z = rl_project(g, wx, wy, &sx, &by, &sc);
            if (z <= 0) continue;
            if (d->kind == STR_HOUSE) {
                int gx[2] = { -10, 9 }, gy = -15;
                int k;
                for (k = 0; k < 2; k++) {
                    int px = sx + ((gx[k] * sc) >> 8);
                    int py = by + ((gy * sc) >> 8);
                    int w = (5 * sc) >> 8, h = (5 * sc) >> 8;
                    if (w < 2) w = 2;
                    if (h < 2) h = 2;
                    gfx_fill_rect(fb, px, py, w, h, warm);
                    gfx_pixel_mix(fb, px, py, warm2, 8);
                }
            } else if (d->kind == STR_SHOP) {
                int gx[2] = { -12, 8 }, gy = -15;
                int k;
                for (k = 0; k < 2; k++) {
                    int px = sx + ((gx[k] * sc) >> 8);
                    int py = by + ((gy * sc) >> 8);
                    int w = (8 * sc) >> 8, h = (6 * sc) >> 8;
                    if (w < 3) w = 3;
                    if (h < 2) h = 2;
                    gfx_fill_rect(fb, px, py, w, h, warm);
                }
            } else if (d->kind == STR_SERVER) {
                int k;
                for (k = 0; k < 2; k++) {
                    int px = sx + (((k ? 4 : -18) * sc) >> 8);
                    int py = by + ((-22 * sc) >> 8);
                    gfx_fill_rect(fb, px, py, (3 * sc) >> 8, (2 * sc) >> 8, RGB8(120, 230, 150));
                }
            } else if (d->kind == STR_COTTAGE) {
                int gx[2] = { -8, 6 }, gy = -13;
                int k;
                for (k = 0; k < 2; k++) {
                    int px = sx + ((gx[k] * sc) >> 8);
                    int py = by + ((gy * sc) >> 8);
                    int w = (4 * sc) >> 8, h = (4 * sc) >> 8;
                    if (w < 2) w = 2;
                    if (h < 2) h = 2;
                    gfx_fill_rect(fb, px, py, w, h, warm);
                }
            }
        }
        /* 420 lighthouse: lamp glow + rotating beacon beam after Ch.3 / at night */
        if (g->flags & F_LIGHT_LIT) {
            int wx = 192, wy = 48;
            int sx, by, sc, z;
            z = rl_project(g, wx, wy, &sx, &by, &sc);
            if (z > 0) {
                int lx = sx, ly = by - ((64 * sc) >> 8);
                int k;
                gfx_fill_circle(fb, lx, ly, 3 + ((g->frames >> 4) & 1), RGB8(255, 246, 180));
                gfx_fill_circle(fb, lx, ly, 2, COL_WHITE);
                {
                    int ang = (g->frames * 3) & 255;
                    int dir = ang < 128 ? 1 : -1;
                    int span = (ang & 127) * 2;
                    int lean = 56 - (span * 56) / 254;
                    for (k = -2; k <= 2; k++) {
                        int tx = lx + dir * (70 + k * 9);
                        int ty = ly - lean + k * 6;
                        gfx_line(fb, lx, ly, tx, ty, RGB8(255, 238, 160));
                    }
                    gfx_pixel_mix(fb, lx + dir * 15, ly - lean / 4, RGB8(255, 240, 170), 8);
                }
            }
            if (g->flags & F_GOLD_GLOW) {
                int k;
                for (k = 0; k < 8; k++) {
                    int a = (g->frames * 4 + k * 32) & 255;
                    int gx = 192 + ((int)(kCos8[a >> 5]) * 26) / 4096;
                    int gy = 44 + ((int)(kSin8[a >> 5]) * 14) / 4096;
                    int psx, pby, psc;
                    if (rl_project(g, gx, gy, &psx, &pby, &psc) > 0)
                        gfx_star4(fb, psx, pby - 34 - (k & 3) * 2, 2, COL_GOLD);
                }
            }
        }
        return;
    }

    /* ---------------- secret island glows ---------------- */
    {
        int sx, by, sc, z, ax, ay, pulse = (g->frames >> 3) & 3;
        /* 조합의 제단 (shrine): golden orb halo + three rune lights */
        island_structure_anchor(0, &ax, &ay);
        z = rl_project(g, ax, (5 * 16) - 2, &sx, &by, &sc);
        if (z > 0) {
            int dh = (74 * sc) >> 8;
            int ly = by - dh + ((33 * sc) >> 8);
            int k;
            gfx_circle(fb, sx, ly, 14 + pulse, RGB8(255, 232, 150));
            gfx_circle(fb, sx, ly, 18 + pulse, RGB8(210, 170, 80));
            for (k = 0; k < 6; k++) {
                int a = (g->frames * 2 + k * 43) & 255;
                int ox = sx + ((int)(kCos8[a >> 5]) * (22 + pulse)) / 4096;
                int oy = ly + ((int)(kSin8[a >> 5]) * (14 + pulse)) / 4096;
                gfx_star4(fb, ox, oy, (k & 1) ? 2 : 1, (k & 1) ? COL_GOLD : RGB8(255, 250, 220));
            }
            /* three rune slots light up as runes are gathered */
            for (k = 0; k < 3; k++) {
                int rx = sx + (k - 1) * ((8 * sc) >> 8) - ((2 * sc) >> 8);
                int ry = by - ((18 * sc) >> 8);
                int have = (g->rune_mask & (1 << k)) != 0;
                uint16_t rc = have ? ((k == 1) ? RGB8(120, 230, 255) : COL_GOLD) : RGB8(96, 90, 130);
                gfx_star4(fb, rx, ry, have ? 3 : 2, rc);
            }
        }
        /* 황금 420 shrine lantern */
        island_structure_anchor(1, &ax, &ay);
        z = rl_project(g, ax, (7 * 16) - 2, &sx, &by, &sc);
        if (z > 0) {
            int dh = (56 * sc) >> 8;
            int ly = by - dh + ((23 * sc) >> 8);
            int lit = (g->flags & F_ISLAND_LANTERN) != 0;
            int dormant = !(g->flags & F_ISLAND_FREE);
            if (lit || dormant) {
                int k, rr = lit ? 15 + pulse : 6;
                gfx_circle(fb, sx, ly, rr, lit ? RGB8(255, 224, 110) : RGB8(180, 150, 90));
                if (lit) {
                    gfx_circle(fb, sx, ly, rr + 5, RGB8(200, 160, 70));
                    for (k = 0; k < 8; k++) {
                        int a = (g->frames * 3 + k * 32) & 255;
                        int ox = sx + ((int)(kCos8[a >> 5]) * (rr + 8)) / 4096;
                        int oy = ly + ((int)(kSin8[a >> 5]) * (rr + 8)) / 4096;
                        gfx_star4(fb, ox, oy, 2, (k & 1) ? COL_GOLD : COL_WHITE);
                    }
                    for (k = 0; k < 6; k++) {
                        int a = (g->frames * 2 + k * 43 + 20) & 255;
                        int ox = sx + ((int)(kCos8[a >> 5]) * (26 + (k & 3) * 4)) / 4096;
                        int oy = ly + ((int)(kSin8[a >> 5]) * (24 + (k & 3) * 3)) / 4096;
                        gfx_star4(fb, ox, oy, 1 + (k & 1), RGB8(255, 240, 170));
                    }
                }
            }
        }
        /* lit brazier flames */
        for (i = 0; i < BRAZIER_COUNT; i++) {
            int bx, byy, fx, fy;
            if (!(g->brazier_mask & (1 << i))) continue;
            brazier_center(i, &bx, &byy);
            z = rl_project(g, bx, byy, &sx, &by, &sc);
            if (z <= 0) continue;
            fy = by - ((20 * sc) >> 8);
            fx = sx + (((g->frames / 4 + i * 3) & 1) ? 1 : -1);
            gfx_fill_circle(fb, fx, fy, 2, RGB8(255, 170, 60));
            gfx_star4(fb, fx, fy - 1, 3, RGB8(255, 224, 120));
            gfx_pixel_mix(fb, fx, fy - 4, RGB8(255, 236, 160), 10);
        }
        /* awakened ㅃ golden aura */
        if (g->flags & F_SSANG_AWAKENED) {
            int wx, wy, hop, k;
            npc_pos(g, CONS_SSANG, &wx, &wy, &hop);
            z = rl_project(g, wx, wy, &sx, &by, &sc);
            if (z > 0) {
                for (k = 0; k < 4; k++) {
                    int a = (g->frames * 2 + k * 64) & 255;
                    int ox = sx + ((int)(kCos8[a >> 5]) * 16) / 4096;
                    int oy = by - ((26 * sc) >> 8) + ((int)(kSin8[a >> 5]) * 8) / 4096;
                    gfx_star4(fb, ox, oy, 1 + (k & 1), COL_GOLD);
                }
            }
        }
    }
}

static void draw_fireflies(uint16_t *fb, const Game *g, int phase)
{
    int i;
    if (phase != TIME_NIGHT) return;
    for (i = 0; i < 10; i++) {
        uint32_t h = h32((uint32_t)(i * 733 + 19));
        int bx = 60 + (int)(h % 260);
        int by = 120 + (int)((h >> 8) % 130);
        int ph = g->frames + i * 37;
        int wx = bx + ((ph / 14 + i * 3) % 18) - 9;
        int wy = by + ((ph / 19 + i * 5) % 12) - 6;
        int sx, sby, sc;
        if (rl_project(g, wx, wy, &sx, &sby, &sc) > 0) {
            int tw = (ph / 9) % 6;
            if (tw < 4) gfx_pixel(fb, sx, sby - 10 - (tw & 1), tw < 2 ? RGB8(255, 250, 180) : RGB8(200, 240, 140));
        }
    }
}

static void draw_particles(uint16_t *fb, const Game *g)
{
    int i;
    for (i = 0; i < g->part_n; i++) {
        const Particle *p = &g->parts[i];
        int sx, by, sc, z;
        int lift = 0;
        if (p->kind == 1) lift = 46 + ((p->life % 5) * 2);
        else if (p->kind == 2) lift = 30;
        z = rl_project(g, p->x, p->y, &sx, &by, &sc);
        if (z <= 0) continue;
        {
            int py = by - lift;
            if (p->kind == 1 || p->kind == 2) {
                int r = (p->kind == 1 ? 3 : 2) + ((p->life >> 2) & 1);
                if (p->life < 8) r = 1;
                gfx_star4(fb, sx, py, r, (uint16_t)p->col);
                if (p->life > 16) gfx_pixel(fb, sx, py, COL_WHITE);
            } else if (p->kind == 3) {
                gfx_fill_rect(fb, sx, py, 2, 1, (uint16_t)p->col);
                gfx_pixel(fb, sx + 1, py - 1, (uint16_t)p->col);
            } else {
                if (p->life < 6 && (g->frames & 1)) continue;
                gfx_star4(fb, sx, py, 2, (uint16_t)p->col);
            }
        }
    }
}

/* ====================================================================== */
/*  top-screen overlay HUD                                                 */
/* ====================================================================== */

static void pf_pill(uint16_t *fb, int x, int y, int w, int h, uint16_t fill, uint16_t border)
{
    gfx_fill_round_rect(fb, x, y, w, h, h / 2 > 6 ? 6 : h / 2, border);
    gfx_fill_round_rect(fb, x + 1, y + 1, w - 2, h - 2, h / 2 > 6 ? 6 : h / 2, fill);
}

static void render_top_overlays(uint16_t *fb, const Game *g, int phase)
{
    char buf[96];
    int w;
    /* left pill: town name (or 비밀 섬) + time */
    if (g->area == 1) pf_copy(buf, sizeof(buf), "비밀 섬");
    else pf_copy(buf, sizeof(buf), g->town_name);
    pf_cat(buf, sizeof(buf), " · ");
    if (g->area == 0 && g->chapter == 5) pf_cat(buf, sizeof(buf), "별빛 축제");
    else if (g->area == 1 && (g->flags & F_ISLAND_LANTERN)) pf_cat(buf, sizeof(buf), "황금 420 등불");
    else pf_cat(buf, sizeof(buf), time_name(phase));
    w = gfx_text_width(buf, 1) + 16;
    pf_pill(fb, 4, 4, w, 16, RGB8(20, 30, 54), COL_BORDER);
    gfx_text(fb, 12, 8, buf, COL_TEXT, 1);

    /* right pill: coins */
    pf_copy(buf, sizeof(buf), "코인 ");
    pf_cat_int(buf, sizeof(buf), (int)g->coins);
    pf_cat(buf, sizeof(buf), "c");
    w = gfx_text_width(buf, 1) + 22;
    pf_pill(fb, VIEW_W - 4 - w, 4, w, 16, RGB8(20, 30, 54), COL_GOLD);
    gfx_fill_circle(fb, VIEW_W - 4 - w + 9, 12, 4, COL_GOLD);
    gfx_fill_circle(fb, VIEW_W - 4 - w + 9, 12, 2, RGB8(255, 244, 180));
    gfx_text(fb, VIEW_W - 4 - w + 16, 8, buf, COL_TEXT, 1);

    /* pet link badge pill */
    if (g->pet.linked) {
        char badge[64];
        game_pet_badge_line(g, badge);
        w = gfx_text_width(badge, 1) + 14;
        if (w > 200) w = 200;
        pf_pill(fb, 4, 22, w, 14, RGB8(30, 26, 50), RGB8(255, 170, 220));
        gfx_text(fb, 11, 25, badge, RGB8(255, 224, 240), 1);
    }

    /* action prompt "A" bubble above the nearest interactable */
    if (g->state == ST_PLAY && g->bot_mode == BOT_HUD && !g->dlg.active && g->act_kind != ACT_NONE) {
        int sx, by, sc, z;
        z = rl_project(g, g->act_wx, g->act_wy, &sx, &by, &sc);
        if (z > 0) {
            int bounce = ((g->frames / 10) & 1) ? 2 : 0;
            int bx = sx - 8, byy = by - 20 - bounce;
            if (bx < 2) bx = 2;
            if (bx > VIEW_W - 18) bx = VIEW_W - 18;
            if (byy < 2) byy = 2;
            gfx_fill_round_rect(fb, bx, byy, 16, 15, 5, COL_GOLD);
            gfx_fill_round_rect(fb, bx + 1, byy + 1, 14, 13, 4, RGB8(40, 50, 80));
            gfx_text_center(fb, bx + 8, byy + 3, "A", COL_GOLD, 1);
            gfx_fill_tri(fb, bx + 5, byy + 15, bx + 11, byy + 15, bx + 8, byy + 19, COL_GOLD);
        }
    }

    /* chapter banner */
    if (g->chapter_banner_frames > 0) {
        const char *t = g->chapter_banner;
        int sc = gfx_text_width(t, 2) <= 240 ? 2 : 1;
        int bh = sc == 2 ? 34 : 24;
        int bw = gfx_text_width(t, sc) + 28;
        int bx, byy;
        if (bw > 252) bw = 252;
        bx = (VIEW_W - bw) / 2;
        byy = 58 - ((g->chapter_banner_frames > 150) ? (g->chapter_banner_frames - 150) : 0);
        gfx_fill_round_rect(fb, bx, byy, bw, bh, 7, COL_GOLD);
        gfx_fill_round_rect(fb, bx + 1, byy + 1, bw - 2, bh - 2, 6, RGB8(24, 34, 62));
        gfx_text_center(fb, VIEW_W / 2, byy + (bh - (sc == 2 ? 14 : 10)) / 2, t, COL_GOLD, sc);
    }

    /* toast pill (wraps to 2 lines when long) */
    if (g->toast_frames > 0 && g->toast[0]) {
        char lines[4][72];
        int nl = game_text_wrap(g->toast, 236, lines, 2);
        int th = (nl > 1 ? nl : 1) * 12 + 8;
        int ty = VIEW_H - th - 4;
        int i;
        if (nl > 2) nl = 2;
        gfx_fill_round_rect(fb, 6, ty, VIEW_W - 12, th, 6, RGB8(70, 110, 160));
        gfx_fill_round_rect(fb, 7, ty + 1, VIEW_W - 14, th - 2, 5, RGB8(18, 26, 46));
        for (i = 0; i < nl; i++)
            gfx_text_center(fb, VIEW_W / 2, ty + 4 + i * 12 - 2, lines[i], COL_TEXT, 1);
    }
}

/* ====================================================================== */
/*  world top renderer                                                     */
/* ====================================================================== */

void render_world_top(const Game *g, uint16_t *fb)
{
    int phase = day_phase(g->day_time);
    int i;
    int isl = (g->area == 1);
    if (!spr_ready) return;
    if (!isl && g->chapter == 5) phase = TIME_NIGHT;

    draw_sky(fb, g, phase);
    rl_build_rows(g->py);
    draw_ground(fb, g);
    draw_haze(fb, g, phase);

    item_n = 0;

    if (!isl) {
        /* village structures */
        for (i = 0; i < STR_COUNT_TOTAL; i++) {
            const StructureDef *d = &str_defs[i];
            const Sprite *spr = 0;
            int sh = 14;
            int wx = ((int)d->tx * 2 + (int)d->tw) * 8;
            int wy = ((int)d->ty + (int)d->th) * 16 - 2;
            switch (d->kind) {
                case STR_HOUSE: spr = &s_house; sh = 16; break;
                case STR_SHOP: spr = &s_shop; sh = 18; break;
                case STR_SERVER: spr = &s_server; sh = 22; break;
                case STR_JOHAB: spr = &s_johab; sh = 20; break;
                case STR_LIGHTHOUSE: spr = &s_lighthouse; sh = 12; break;
                case STR_COTTAGE: spr = &s_cottage[i >= 5 ? (i - 5) % 6 : 0]; sh = 13; break;
                default: break;
            }
            add_item(g, spr, wx, wy, 0, sh, 0, 0);
        }
        /* village trees (near camera) + outer forest ring */
        for (i = 0; i < tree_n; i++)
            add_item(g, &s_tree[trees[i].variant & 1], trees[i].wx, trees[i].wy, 1, 9, 0, 0);
        /* gather spots */
        for (i = 0; i < GATHER_COUNT; i++) {
            int sx, sy;
            if (g->gather_mask & (1 << i)) continue;
            spot_center(i, &sx, &sy);
            add_item(g, spot_tiles[i][0] == 0 ? &s_wood : &s_berry, sx, sy, 0, 6, 0, 0);
        }
        /* flowers */
        for (i = 0; i < BED_COUNT; i++) {
            int bx, by;
            if (g->flower_state[i] == 0) continue;
            bed_center(i, &bx, &by);
            add_item(g, g->flower_state[i] == 2 ? &s_flower[i % 3] : &s_sprout, bx, by - 2, 1, 5, 0, 0);
        }
    } else {
        /* ---- secret island structures ---- */
        for (i = 0; i < ISLAND_STR_COUNT; i++) {
            const StructureDef *d = &island_str_defs[i];
            int ax, ay;
            island_structure_anchor(i, &ax, &ay);
            {
                int wy = ((int)d->ty + (int)d->th) * 16 - 2;
                if (d->kind == STR_SHRINE) add_item(g, &s_shrine, ax, wy, 0, 22, 0, 0);
                else if (d->kind == STR_LANTERN) add_item(g, &s_lantern, ax, wy, 0, 12, 0, 0);
            }
        }
        /* three ancient braziers */
        for (i = 0; i < BRAZIER_COUNT; i++) {
            int bx, by;
            brazier_center(i, &bx, &by);
            add_item(g, &s_brazier[(g->brazier_mask & (1 << i)) ? 1 : 0], bx, by + 2, 0, 5, 0, 0);
        }
        /* island palms & ancient trees */
        for (i = 0; i < isl_tree_n; i++) {
            const Sprite *spr = isl_trees[i].variant ? &s_ancient[isl_trees[i].variant & 1] : &s_palm[isl_trees[i].variant & 1];
            add_item(g, spr, isl_trees[i].wx, isl_trees[i].wy, 1, 10, 0, 0);
        }
    }

    /* the Pickles (14 villagers + awakened ㅃ on the island) */
    for (i = 0; i < CONS_TOTAL; i++) {
        int wx, wy, hop, blink, bob;
        if (!npc_active(g, i)) continue;
        npc_pos(g, i, &wx, &wy, &hop);
        blink = ((g->frames + i * 23) % 170) < 7;
        bob = hop;
        if (g->dlg.active && g->dlg.speaker == i) bob += ((g->frames / 5) & 1) ? 3 : 0;
        if (!isl && g->chapter == 5 && i < CONS_COUNT) bob = ((g->frames / 6 + i * 3) & 1) * 2;
        add_item(g, &s_critter[i][blink ? 1 : 0], wx, wy, 0, 9, bob, 0);
    }
    /* sleeping ㅃ beside the altar before awakening */
    if (isl && !(g->flags & F_SSANG_AWAKENED)) {
        int wx, wy, hop;
        npc_pos(g, CONS_SSANG, &wx, &wy, &hop);
        add_item(g, &s_critter[CONS_SSANG][1], wx, wy, 0, 9, 0, 0);
    }
    /* player */
    {
        int bob = 0;
        if (g->moving) bob = g->pwalk ? 2 : 0;
        else bob = ((g->frames / 26) & 1);
        add_item(g, &s_player[g->player_color][g->pdir & 3][g->pwalk & 1], g->px, g->py, 0, 9, bob, 0);
    }
    /* moored boat (village pond from Ch.6; always at the island dock) */
    if (isl || g->chapter >= 6) {
        int bx, by;
        boat_pos(g, &bx, &by);
        add_item(g, &s_boat, bx, by, 0, 12, (g->frames / 12) & 1, 0);
    }
    /* pond fish silhouettes (village only) */
    if (!isl) {
        int t, wxa, wxb;
        t = (g->frames + 20) % 180;
        if (t > 90) t = 180 - t;
        wxa = 36 + t;
        t = (g->frames + 110) % 180;
        if (t > 90) t = 180 - t;
        wxb = 132 - t;
        add_item(g, &s_fish, wxa, 13 * 16 + 8, 0, 0, 0, 0);
        add_item(g, &s_fish, wxb, 14 * 16 + 8, 0, 0, 0, 1);
    }

    draw_items(fb, g);

    /* day/sunset/night tint across the whole world */
    if (phase == TIME_SUNSET) tint_fb_local(fb, 31, 15, 10, 3);
    else if (phase == TIME_NIGHT) tint_fb_local(fb, 3, 5, 15, 7);

    draw_glows(fb, g, phase);
    draw_fireflies(fb, g, phase);
    draw_particles(fb, g);
    render_top_overlays(fb, g, phase);
}

/* fast 5-bit tint (kept in render.c so game.c stays pure logic) */
void tint_fb_local(uint16_t *fb, int tr, int tg, int tb, int t);
void tint_fb_local(uint16_t *fb, int tr, int tg, int tb, int t)
{
    int i;
    for (i = 0; i < SCREEN_W * SCREEN_H; i++) {
        uint16_t c = fb[i];
        int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        r += ((tr - r) * t) >> 4;
        g += ((tg - g) * t) >> 4;
        b += ((tb - b) * t) >> 4;
        if (r < 0) r = 0;
        if (r > 31) r = 31;
        if (g < 0) g = 0;
        if (g > 31) g = 31;
        if (b < 0) b = 0;
        if (b > 31) b = 31;
        fb[i] = (uint16_t)(0x8000u | (uint16_t)r | ((uint16_t)g << 5) | ((uint16_t)b << 10));
    }
}

/* ====================================================================== */
/*  sprite set initialisation                                              */
/* ====================================================================== */

void render_ensure_init(void)
{
    int c, ci, d, f, i;
    if (spr_ready) return;
    spr_used = 0;
    for (c = 0; c < CONS_TOTAL; c++) {
        s_critter[c][0] = spr_make(24, 26);
        s_critter[c][1] = spr_make(24, 26);
        build_critter(&s_critter[c][0], c, 0);
        build_critter(&s_critter[c][1], c, 1);
    }
    for (ci = 0; ci < PC_COUNT; ci++) {
        for (d = 0; d < 4; d++) {
            for (f = 0; f < 2; f++) {
                s_player[ci][d][f] = spr_make(20, 26);
                if (d == 0) build_player_down(&s_player[ci][d][f], ci, f);
                else if (d == 1) build_player_up(&s_player[ci][d][f], ci, f);
                else if (d == 2) build_player_left(&s_player[ci][d][f], ci, f);
                else {
                    Sprite tmp = spr_make(20, 26);
                    build_player_left(&tmp, ci, f);
                    mirror_sprite(&tmp, &s_player[ci][d][f]);
                }
            }
        }
    }
    s_house = spr_make(46, 46);
    build_house(&s_house);
    s_shop = spr_make(46, 44);
    build_shop(&s_shop);
    s_server = spr_make(54, 42);
    build_server(&s_server);
    s_johab = spr_make(64, 84);
    build_johab(&s_johab);
    s_lighthouse = spr_make(32, 84);
    build_lighthouse(&s_lighthouse);
    for (i = 0; i < 6; i++) {
        s_cottage[i] = spr_make(36, 36);
        build_cottage(&s_cottage[i], i);
    }
    for (i = 0; i < 2; i++) {
        s_tree[i] = spr_make(28, 36);
        build_tree(&s_tree[i], i);
    }
    for (i = 0; i < 3; i++) {
        s_flower[i] = spr_make(14, 20);
        build_flower(&s_flower[i], i);
    }
    s_sprout = spr_make(10, 12);
    build_sprout(&s_sprout);
    s_wood = spr_make(18, 12);
    build_gather(&s_wood, 0);
    s_berry = spr_make(18, 18);
    build_gather(&s_berry, 1);
    s_fish = spr_make(12, 6);
    build_fish(&s_fish);
    /* v1.1.0 secret island sprite set */
    for (i = 0; i < 2; i++) {
        s_palm[i] = spr_make(30, 42);
        build_palm(&s_palm[i], i);
        s_ancient[i] = spr_make(32, 44);
        build_ancient(&s_ancient[i], i);
        s_brazier[i] = spr_make(16, 20);
        build_brazier(&s_brazier[i], i);
    }
    s_shrine = spr_make(60, 76);
    build_shrine(&s_shrine);
    s_lantern = spr_make(24, 58);
    build_lantern(&s_lantern);
    s_boat = spr_make(48, 30);
    build_boat(&s_boat);

    build_textures();
    build_rl_lut();
    gen_world_trees();
    gen_island_trees();
    spr_ready = 1;
}

/* ====================================================================== */
/*  v1.1.0 boat voyage cutscene top screen (rolling-log moonlit waves)     */
/* ====================================================================== */

static void render_boat_top(const Game *g, uint16_t *fb)
{
    int t = g->boat_frames;
    int q = (t * 100) / BOAT_CUTSCENE_FRAMES;
    int x, y, i;
    if (q > 100) q = 100;

    /* moonlit night sky */
    for (y = 0; y < VIEW_H; y++) {
        uint16_t c;
        if (y < 80) c = gfx_mix(RGB8(6, 10, 38), RGB8(20, 28, 78), (y * 16) / 80);
        else if (y < 120) c = gfx_mix(RGB8(20, 28, 78), RGB8(54, 58, 120), ((y - 80) * 16) / 40);
        else c = RGB8(20, 28, 78);
        gfx_hline(fb, 0, VIEW_W - 1, y, c);
    }
    /* stars */
    for (i = 0; i < 90; i++) {
        uint32_t h = h32((uint32_t)(i * 977 + 41));
        int sx = (int)(h % VIEW_W);
        int sy = (int)((h >> 9) % 110);
        int tw = (int)((g->frames / 6 + i * 5) % 16);
        uint16_t col = (tw < 8) ? RGB8(240, 244, 255) : RGB8(140, 160, 220);
        if (i % 7 == 0) gfx_star4(fb, sx, sy, 2, col);
        else gfx_pixel(fb, sx, sy, col);
    }
    /* big moon */
    {
        int mx = 196, my = 40;
        gfx_fill_circle(fb, mx, my, 24, RGB8(80, 84, 140));
        gfx_fill_circle(fb, mx, my, 20, RGB8(250, 246, 214));
        gfx_fill_circle(fb, mx, my, 17, RGB8(255, 252, 232));
        gfx_fill_circle(fb, mx - 6, my - 5, 4, RGB8(228, 222, 190));
        gfx_fill_circle(fb, mx + 6, my + 6, 3, RGB8(228, 222, 190));
        gfx_fill_circle(fb, mx + 3, my - 9, 2, RGB8(232, 226, 194));
    }
    /* soft night clouds */
    for (i = 0; i < 4; i++) {
        int cx = (int)(((int64_t)(i * 83 + g->frames / 7) % (VIEW_W + 80)) - 40);
        int cy = 22 + i * 16;
        uint16_t cc = RGB8(40, 50, 96), cd = RGB8(30, 40, 82);
        gfx_fill_circle(fb, cx, cy + 4, 8, cd);
        gfx_fill_circle(fb, cx - 10, cy + 5, 6, cd);
        gfx_fill_circle(fb, cx + 11, cy + 5, 7, cd);
        gfx_fill_circle(fb, cx, cy + 1, 7, cc);
        gfx_fill_circle(fb, cx - 9, cy + 3, 5, cc);
        gfx_fill_circle(fb, cx + 10, cy + 3, 6, cc);
    }
    /* rolling-log curved ocean (arch-warped turquoise wave rows) */
    for (y = 0; y < VIEW_H; y++) {
        int cq = curve_q[y];
        int row_off = y * VIEW_W;
        for (x = 0; x < VIEW_W; x++) {
            int arch = (dx2_tab[x] * cq) >> 16;
            int yy = y - arch;
            if (yy < 84) continue;
            {
                int depth = yy - 84;
                int v = (((g->frames >> 4) + (depth >> 3)) & 1);
                int tx = (x + g->frames / 3 + (depth >> 2)) & 15;
                int ty = (depth + g->frames / 4) & 15;
                uint16_t c = sea_tex[v][ty][tx];
                c = gfx_mix(c, RGB8(12, 30, 76), (depth > 70) ? 11 : 8);
                if (depth < 2) c = gfx_mix(c, RGB8(210, 244, 255), 10);
                fb[row_off + x] = c;
            }
        }
    }
    /* moon reflection on the waves */
    for (i = 0; i < 26; i++) {
        int ry = 100 + i * 3;
        int rx, arch, py;
        if (ry >= VIEW_H) break;
        rx = 192 + (int)(h32((uint32_t)(i * 37 + 5)) % 29) - 14 + (((g->frames / 4 + i) & 1) ? 2 : -2);
        arch = (dx2_tab[rx < 0 ? 0 : (rx > VIEW_W - 1 ? VIEW_W - 1 : rx)] * curve_q[ry]) >> 16;
        py = ry + arch;
        if (py >= 0 && py < VIEW_H && ((g->frames / 5 + i) % 5) < 3)
            gfx_fill_rect(fb, rx, py, 2 + (i & 1), 1, RGB8(255, 250, 220));
    }
    /* 420 lighthouse shrinking behind on the left */
    {
        int lx = 78 - (q * 46) / 100;
        int ly = 112 + ((dx2_tab[lx] * curve_q[112]) >> 16);
        int scq = 340 - q * 180;   /* 1.33x -> 0.63x */
        int lampy;
        blit_sprite(fb, &s_lighthouse, lx, ly, scq, 0);
        lampy = ly - ((64 * scq) >> 8);
        gfx_fill_circle(fb, lx, lampy, 2, RGB8(255, 244, 180));
        gfx_line(fb, lx, lampy, lx + 36, lampy - 10, RGB8(255, 236, 150));
        gfx_line(fb, lx, lampy, lx + 34, lampy + 8, RGB8(255, 226, 130));
    }
    /* secret island growing ahead on the right */
    {
        int icx = 172 + (q * 26) / 100;
        int iby = 108 + ((dx2_tab[icx] * curve_q[108]) >> 16);
        int wdt = 22 + (q * 72) / 100;
        int hgt = 6 + (q * 16) / 100;
        int k;
        gfx_fill_ellipse(fb, icx, iby, wdt, hgt, RGB8(242, 220, 170));
        gfx_fill_ellipse(fb, icx, iby - 2, (wdt * 2) / 3, (hgt * 2) / 3, RGB8(36, 142, 110));
        for (k = 0; k < 3; k++) {
            int px = icx - wdt / 2 + (k * wdt) / 3 + wdt / 8;
            int ph = (hgt * 3) / 2 + 5 + k * 2;
            gfx_line(fb, px, iby - 1, px + (k == 1 ? 2 : -2), iby - ph, RGB8(40, 62, 54));
            gfx_fill_circle(fb, px - 4, iby - ph, 4, RGB8(28, 128, 104));
            gfx_fill_circle(fb, px + 5, iby - ph, 4, RGB8(34, 148, 116));
            gfx_fill_circle(fb, px, iby - ph - 3, 4, RGB8(52, 176, 134));
        }
        {
            int sx = icx;
            int sh = hgt + 12 + (q * 12) / 100;
            gfx_fill_rect(fb, sx - 6, iby - sh + 4, 12, sh - 4, RGB8(170, 162, 206));
            gfx_fill_rect(fb, sx - 2, iby - sh - 3, 4, 8, RGB8(214, 206, 238));
            gfx_fill_circle(fb, sx, iby - sh + 8, 3 + ((g->frames >> 4) & 1), COL_GOLD);
            gfx_fill_circle(fb, sx, iby - sh + 8, 2, RGB8(255, 250, 220));
            for (k = 0; k < 4; k++) {
                int a = (g->frames * 3 + k * 64) & 255;
                gfx_star4(fb, sx + ((int)(kCos8[a >> 5]) * (10 + (q / 12))) / 4096,
                          iby - sh + 8 + ((int)(kSin8[a >> 5]) * 8) / 4096, 2, COL_GOLD);
            }
        }
        gfx_fill_circle(fb, icx - wdt / 2 + 4, iby - 7, 2, COL_GOLD);
    }
    /* the little boat with ㅍ 피읖이 & the player */
    {
        static const int8_t bobt[16] = { 0, 1, 2, 1, 0, -1, -2, -1, 0, 1, 2, 1, 0, -1, -2, -1 };
        int bob = bobt[(g->frames >> 2) & 15];
        int bx = 128, by = 162 + bob;
        for (i = 0; i < 7; i++) {
            int wx = bx - 58 - i * 9 - ((g->frames / 3 + i * 5) % 8);
            int wy = by + 4 + ((i & 1) ? 2 : -1);
            if (wx > 2 && ((g->frames / 4 + i) & 1)) gfx_fill_rect(fb, wx, wy, 5 - (i / 3), 1, RGB8(220, 248, 255));
            if (wx > 4 && (i % 2) == 0) gfx_star4(fb, wx, wy - 3, 1, RGB8(255, 250, 210));
        }
        for (i = 0; i < 5; i++) {
            int wx = bx + 34 + i * 6;
            int wy = by + 3 + ((i & 1) ? 2 : 0);
            if ((g->frames / 3 + i) & 1) gfx_fill_rect(fb, wx, wy, 3, 1, RGB8(220, 248, 255));
        }
        blit_sprite(fb, &s_boat, bx, by + 8, 512, 0);
        {
            int blink = ((g->frames + 11) % 150) < 7 ? 1 : 0;
            blit_sprite(fb, &s_critter[CONS_PIEUP][blink], bx - 14, by - 6, 300, 0);
        }
        {
            int px = bx + 16, py = by - 12;
            uint16_t hat = RGB8(player_color_rgb[g->player_color][0], player_color_rgb[g->player_color][1], player_color_rgb[g->player_color][2]);
            gfx_fill_ellipse(fb, px, py - 4, 8, 4, hat);
            gfx_fill_rect(fb, px - 7, py - 2, 14, 2, gfx_shade(hat, 11, 16));
            gfx_fill_circle(fb, px, py + 3, 6, RGB8(255, 222, 184));
            gfx_fill_rect(fb, px - 3, py + 2, 2, 2, RGB8(54, 42, 54));
            gfx_fill_rect(fb, px + 2, py + 2, 2, 2, RGB8(54, 42, 54));
            gfx_fill_rect(fb, px - 1, py + 6, 3, 1, RGB8(54, 42, 54));
        }
        gfx_star4(fb, bx + 40, by - 2, 2 + ((g->frames >> 3) & 1), RGB8(255, 250, 220));
        gfx_star4(fb, bx - 34, by + 6, 2, RGB8(180, 240, 255));
    }
    /* top pill + progress dots + skip hint */
    {
        const char *txt = g->boat_dir ? "달빛 항해 · 피클의 숲으로" : "달빛 항해 · 비밀 섬으로";
        int w = gfx_text_width(txt, 1) + 20;
        int px = (VIEW_W - w) / 2;
        pf_pill(fb, px, 6, w, 16, RGB8(16, 24, 48), COL_GOLD);
        gfx_text(fb, px + 10, 10, txt, COL_TEXT, 1);
    }
    {
        int k, dots = 10;
        for (k = 0; k < dots; k++) {
            int dx = 120 - (dots * 7) / 2 + k * 7;
            gfx_fill_circle(fb, dx, 182, 2, k < (q * dots) / 100 ? COL_GOLD : RGB8(70, 90, 130));
        }
        gfx_text_right(fb, VIEW_W - 6, 178, "A: 건너뛰기", COL_DIM, 1);
    }
}

/* defined in ui.c */
void game_render_top(const Game *g, uint16_t *fb)
{
    render_ensure_init();
    if (g->state == ST_TITLE) { ui_render_title_top(g, fb); return; }
    if (g->state == ST_ARRIVAL) { ui_render_arrival_top(g, fb); return; }
    if (g->bot_mode == BOT_BOAT) { render_boat_top(g, fb); return; }
    if (g->bot_mode == BOT_TRUE_ENDING) { ui_render_true_ending_top(g, fb); return; }
    render_world_top(g, fb);
}
