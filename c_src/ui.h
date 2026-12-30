/* ui.h - internal shared prototypes between render.c (3D world) and ui.c */
#ifndef PICKLE_FOREST_UI_H
#define PICKLE_FOREST_UI_H

#include <stdint.h>
#include "game.h"

/* small UTF-8 safe string helpers (inline so each render TU can use them) */
static inline int pf_seq_len(const char *s)
{
    const unsigned char c = (unsigned char)s[0];
    int len, i;
    if (c < 0x80u) return 1;
    if ((c & 0xE0u) == 0xC0u) len = 2;
    else if ((c & 0xF0u) == 0xE0u) len = 3;
    else if ((c & 0xF8u) == 0xF0u) len = 4;
    else return 1;
    for (i = 1; i < len; i++)
        if ((s[i] & 0xC0u) != 0x80u) return 1;
    return len;
}
static inline void pf_copy(char *dst, int cap, const char *src)
{
    int n = 0;
    if (!dst || cap <= 0) return;
    if (!src) { dst[0] = 0; return; }
    while (*src && n < cap - 1) {
        int len = pf_seq_len(src);
        if (n + len > cap - 1) break;
        while (len--) dst[n++] = *src++;
    }
    dst[n] = 0;
}
static inline void pf_cat(char *dst, int cap, const char *src)
{
    int n = 0;
    while (dst[n] && n < cap) n++;
    if (n >= cap - 1) return;
    while (*src && n < cap - 1) {
        int len = pf_seq_len(src);
        if (n + len > cap - 1) break;
        while (len--) dst[n++] = *src++;
    }
    dst[n] = 0;
}
static inline void pf_cat_int(char *dst, int cap, int v)
{
    char tmp[12];
    int n = 0;
    unsigned int u;
    char one[2];
    if (v < 0) { pf_cat(dst, cap, "-"); u = (unsigned int)(-v); }
    else u = (unsigned int)v;
    if (u == 0) tmp[n++] = '0';
    while (u > 0 && n < 11) { tmp[n++] = (char)('0' + (u % 10)); u /= 10; }
    one[1] = 0;
    while (n > 0) { one[0] = tmp[--n]; pf_cat(dst, cap, one); }
}

/* top-screen scenes rendered by ui.c */
void ui_render_title_top(const Game *g, uint16_t *fb);
void ui_render_arrival_top(const Game *g, uint16_t *fb);
void ui_render_true_ending_top(const Game *g, uint16_t *fb);

/* rolling-log world top screen (render.c) */
void render_world_top(const Game *g, uint16_t *fb);

/* palette shared by both files */
#define COL_BG      RGB8(16, 26, 46)
#define COL_PANEL   RGB8(28, 42, 70)
#define COL_PANEL2  RGB8(40, 60, 96)
#define COL_BORDER  RGB8(96, 160, 214)
#define COL_TEXT    RGB8(240, 246, 255)
#define COL_DIM     RGB8(152, 172, 204)
#define COL_GOLD    RGB8(255, 214, 90)
#define COL_GREEN   RGB8(120, 230, 150)
#define COL_PINK    RGB8(255, 140, 180)
#define COL_RED     RGB8(240, 96, 96)
#define COL_WHITE   RGB8(255, 255, 255)
#define COL_DARK    RGB8(12, 18, 32)

#endif /* PICKLE_FOREST_UI_H */