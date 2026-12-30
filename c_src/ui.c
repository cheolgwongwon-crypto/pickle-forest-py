/*
 * ui.c - PICKLE FOREST DS bottom-screen UI + title / arrival top scenes
 *
 * Bottom screen: HUD (live minimap, chapter tracker, bag summary, 4 touch
 * buttons), dialogue (portrait + typewriter + choices), fishing minigame,
 * citizen dex, bag, house interior decorating, ending credits, and the
 * inline name/town picker used by the arrival cutscene.
 * Top screen: the sunset forest-bus arrival backdrop and the title scene.
 */
#include <string.h>
#include "game.h"
#include "ui.h"

/* ====================================================================== */
/*  shared UI helpers                                                      */
/* ====================================================================== */

static void s_copy(char *dst, int cap, const char *src) { pf_copy(dst, cap, src); }
static void s_cat(char *dst, int cap, const char *src) { pf_cat(dst, cap, src); }
static void s_cat_int(char *dst, int cap, int v) { pf_cat_int(dst, cap, v); }
static int clampi_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void panel(uint16_t *fb, int x, int y, int w, int h, uint16_t fill, uint16_t border)
{
    gfx_fill_round_rect(fb, x, y, w, h, 5, border);
    gfx_fill_round_rect(fb, x + 1, y + 1, w - 2, h - 2, 4, fill);
}

static int cp_adv(int cp) { return (cp >= 0x20 && cp <= 0x7E) ? 6 : 11; }

/* draw a whole single line (1 scale) */
static void label(uint16_t *fb, int x, int y, const char *s, uint16_t col)
{
    gfx_text(fb, x, y, s, col, 1);
}

/* word-wrapped text, limited to `lines` lines; returns lines drawn */
static int draw_wrap(uint16_t *fb, int x, int y, const char *s, uint16_t col, int maxw, int max_lines, int line_h)
{
    char ls[4][72];
    int n = game_text_wrap(s, maxw, ls, 4);
    int i;
    if (n > max_lines) n = max_lines;
    for (i = 0; i < n; i++) gfx_text(fb, x, y + i * line_h, ls[i], col, 1);
    return n;
}

/* typewriter text: wrap, then reveal only `shown` code points */
static void draw_typed(uint16_t *fb, int x, int y, const char *s, int shown, uint16_t col, int maxw, int line_h)
{
    char ls[4][72];
    int n = game_text_wrap(s, maxw, ls, 4);
    int li, left = shown;
    if (n > 4) n = 4;
    for (li = 0; li < n && left > 0; li++) {
        const char *p = ls[li];
        int cx = x;
        while (*p && left > 0) {
            char one[8];
            int len = pf_seq_len(p);
            int k, cp = 0;
            const char *q = p;
            for (k = 0; k < len && k < 7; k++) one[k] = p[k];
            one[len < 7 ? len : 7] = 0;
            /* decode cp for advance (ASCII 6 else 11) */
            cp = (unsigned char)one[0] < 0x80 ? (int)(unsigned char)one[0] : 0xAC00;
            gfx_text(fb, cx, y + li * line_h, one, col, 1);
            cx += cp_adv(cp);
            p += len;
            left--;
            (void)q;
        }
    }
}

/* big talking Pickle portrait / icon */
static void draw_critter_face(uint16_t *fb, int cx, int cy, int c, int sc, int expr, int blink, int bounce)
{
    uint16_t body, dark, white = COL_WHITE, blush = RGB8(255, 150, 170);
    if (c < 0 || c >= CONS_TOTAL) return;
    body = cons_color(c);
    dark = gfx_shade(body, 5, 12);
    gfx_jamo_big(fb, cx - 5 * sc, cy - 5 * sc + bounce, c, sc, body, dark);
    if (sc >= 3) {
        int ex[2] = { cx - 3 * sc, cx + 3 * sc };
        int i;
        for (i = 0; i < 2; i++) {
            int exx = ex[i], eyy = cy - 2 * sc + bounce;
            gfx_fill_rect(fb, exx - 4, eyy - 4, 9, 9, dark);
            gfx_fill_rect(fb, exx - 3, eyy - 3, 7, 7, white);
            if (blink || (expr == 4 && i == 1)) {
                gfx_fill_rect(fb, exx - 3, eyy, 7, 2, dark);
            } else if (expr == 1) {
                gfx_fill_rect(fb, exx - 3, eyy + 1, 2, 2, dark);
                gfx_fill_rect(fb, exx - 1, eyy - 1, 3, 2, dark);
                gfx_fill_rect(fb, exx + 2, eyy + 1, 2, 2, dark);
            } else if (expr == 2) {
                gfx_fill_rect(fb, exx - 1, eyy - 1, 3, 3, dark);
            } else if (expr == 3) {
                gfx_fill_rect(fb, exx - 1, eyy, 3, 4, dark);
                gfx_fill_rect(fb, exx - 3, eyy - 4, 3, 1, dark);
                gfx_fill_rect(fb, exx + 1, eyy - 3, 3, 1, dark);
            } else {
                gfx_fill_rect(fb, exx - 1, eyy - 1, 3, 4, dark);
            }
        }
        gfx_fill_rect(fb, cx - 5 * sc, cy + 2 * sc + bounce, 2 * sc, sc, blush);
        gfx_fill_rect(fb, cx + 4 * sc, cy + 2 * sc + bounce, 2 * sc, sc, blush);
        if (expr == 1) {
            gfx_fill_rect(fb, cx - 3, cy + 2 * sc + bounce, 7, 2, dark);
            gfx_pixel(fb, cx - 4, cy + 2 * sc - 1 + bounce, dark);
            gfx_pixel(fb, cx + 4, cy + 2 * sc - 1 + bounce, dark);
        } else if (expr == 2) {
            gfx_fill_circle(fb, cx, cy + 2 * sc + 1 + bounce, 2, dark);
        } else if (expr == 3) {
            gfx_fill_rect(fb, cx - 2, cy + 2 * sc + 1 + bounce, 5, 1, dark);
            gfx_pixel(fb, cx - 3, cy + 2 * sc + 2 + bounce, dark);
            gfx_pixel(fb, cx + 3, cy + 2 * sc + 2 + bounce, dark);
        } else {
            gfx_fill_rect(fb, cx - 2, cy + 2 * sc + bounce, 5, 1, dark);
        }
    } else if (sc == 2) {
        int ex[2] = { cx - 5, cx + 3 };
        int i;
        for (i = 0; i < 2; i++) {
            gfx_fill_rect(fb, ex[i], cy - 5 + bounce, 3, 3, dark);
            gfx_pixel(fb, ex[i] + 1, cy - 4 + bounce, white);
        }
    }
}

/* little heart row (drawn from glyphs) */
static void draw_hearts(uint16_t *fb, int x, int y, int have, int total)
{
    int i;
    for (i = 0; i < total; i++) {
        gfx_text(fb, x + i * 11, y, "\xE2\x99\xA5", i < have ? RGB8(255, 110, 160) : RGB8(90, 100, 130), 1);
    }
}

/* ====================================================================== */
/*  title bottom                                                           */
/* ====================================================================== */

static void render_title_bottom(const Game *g, uint16_t *fb)
{
    int i, gold = (g->flags & F_GOLD_GLOW) != 0;
    uint16_t border = gold ? COL_GOLD : COL_BORDER;
    char buf[96];
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(22, 28, 58), RGB8(12, 18, 36));
    gfx_text_center(fb, VIEW_W / 2, 12, "PICKLE FOREST DS", gold ? COL_GOLD : COL_BORDER, 1);
    gfx_hline(fb, 60, 196, 24, RGB8(70, 96, 140));

    for (i = 0; i < 3; i++) {
        int rx, ry, rw, rh, sel = (g->title_sel == i);
        title_btn_rect(i, &rx, &ry, &rw, &rh);
        panel(fb, rx, ry, rw, rh, sel ? COL_PANEL2 : COL_PANEL, sel ? COL_GOLD : border);
        if (sel) {
            gfx_fill_tri(fb, rx - 10, ry + rh / 2 - 5, rx - 10, ry + rh / 2 + 5, rx - 3, ry + rh / 2, COL_GOLD);
        }
        if (i == 0) {
            gfx_text_center(fb, rx + rw / 2, ry + 9, "새로 시작", sel ? COL_TEXT : COL_DIM, 2);
        } else if (i == 1) {
            if (g->save_loaded) {
                gfx_text_center(fb, rx + rw / 2, ry + 9, "이어하기", sel ? COL_TEXT : COL_DIM, 2);
            } else {
                gfx_text_center(fb, rx + rw / 2, ry + 11, "이어하기 (세이브 없음)", RGB8(120, 130, 160), 1);
            }
        } else {
            s_copy(buf, sizeof(buf), "소리: ");
            s_cat(buf, sizeof(buf), (g->flags & F_SOUND) ? "ON" : "OFF");
            gfx_text_center(fb, rx + rw / 2, ry + 8, buf, COL_TEXT, 1);
        }
    }
    gfx_text_center(fb, VIEW_W / 2, 148, "십자키 + A · 터치로 선택", COL_DIM, 1);
    gfx_text_center(fb, VIEW_W / 2, 162, "L+R+X+Y: 황금 420 별빛", gold ? COL_GOLD : COL_DIM, 1);
    if (g->pet.linked) {
        char badge[64];
        game_pet_badge_line(g, badge);
        gfx_text_center(fb, VIEW_W / 2, 178, badge, RGB8(255, 210, 235), 1);
    } else {
        gfx_text_center(fb, VIEW_W / 2, 178, "v1.1.1 · 비밀 섬 확장팩!", COL_DIM, 1);
    }
}

/* ====================================================================== */
/*  dialogue bottom                                                        */
/* ====================================================================== */

static void render_dialogue(const Game *g, uint16_t *fb)
{
    const Dialogue *d = &g->dlg;
    int i;
    char namebuf[40];
    int bounce = 0, blink = 0;

    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(24, 34, 62), RGB8(12, 18, 38));

    /* portrait frame */
    {
        uint16_t bc = d->speaker >= 0 ? cons_color(d->speaker) : COL_GOLD;
        uint16_t fill = d->speaker >= 0 ? gfx_mix(bc, RGB8(16, 24, 44), 11) : RGB8(24, 34, 70);
        gfx_fill_round_rect(fb, 6, 6, 60, 60, 8, bc);
        gfx_fill_round_rect(fb, 8, 8, 56, 56, 7, fill);
        if (d->speaker >= 0) {
            if (d->expr == 1) bounce = ((g->frames / 8) & 1) ? -1 : 0;
            else if (d->shown < d->text_len) bounce = ((g->frames / 5) & 1);
            blink = ((g->frames % 150) < 7);
            draw_critter_face(fb, 36, 35, d->speaker, 4, d->expr, blink, bounce);
        } else {
            /* narrator: a little lighthouse icon */
            gfx_fill_rect(fb, 30, 34, 12, 20, RGB8(240, 236, 224));
            gfx_fill_rect(fb, 30, 34, 12, 4, RGB8(226, 80, 74));
            gfx_fill_rect(fb, 30, 42, 12, 4, RGB8(226, 80, 74));
            gfx_fill_rect(fb, 27, 28, 18, 6, RGB8(255, 236, 150));
            gfx_fill_tri(fb, 27, 28, 45, 28, 36, 20, RGB8(226, 80, 74));
            gfx_fill_circle(fb, 36, 31, 2, COL_WHITE);
        }
    }
    /* name plate */
    pf_copy(namebuf, sizeof(namebuf), d->name);
    {
        int nw = gfx_text_width(namebuf, 1) + 16;
        uint16_t nc = d->speaker >= 0 ? cons_color(d->speaker) : COL_GOLD;
        panel(fb, 70, 10, nw, 16, COL_PANEL2, nc);
        gfx_text(fb, 78, 14, namebuf, COL_TEXT, 1);
        if (d->speaker >= 0) {
            /* friendship little hearts in the corner */
            draw_hearts(fb, VIEW_W - 66, 12, g->friendship[d->speaker], 5);
        }
    }

    /* text */
    draw_typed(fb, 10, 74, d->text, d->shown, COL_TEXT, 236, 14);

    if (d->shown >= d->text_len) {
        if (d->nchoice <= 0) {
            if ((g->frames / 18) & 1) gfx_fill_tri(fb, 238, 172, 238, 182, 246, 177, COL_GOLD);
            gfx_text_right(fb, 232, 176, "A / 터치", COL_DIM, 1);
        } else {
            for (i = 0; i < d->nchoice; i++) {
                int rx, ry, rw, rh, sel = (d->sel == i);
                dlg_btn_rect(d->nchoice, i, &rx, &ry, &rw, &rh);
                panel(fb, rx, ry, rw, rh, sel ? COL_PANEL2 : COL_PANEL, sel ? COL_GOLD : COL_BORDER);
                if (d->action == DLG_ARRIVE_COLOR && i < PC_COUNT) {
                    int cyy = ry + rh / 2;
                    gfx_fill_circle(fb, rx + 16, cyy, 5, RGB8(player_color_rgb[i][0], player_color_rgb[i][1], player_color_rgb[i][2]));
                    gfx_circle(fb, rx + 16, cyy, 6, COL_DARK);
                }
                gfx_text_center(fb, rx + rw / 2 + ((d->action == DLG_ARRIVE_COLOR && i < PC_COUNT) ? 8 : 0),
                                ry + (rh - 10) / 2 + (rh >= 24 ? 2 : 0), d->choice[i],
                                sel ? COL_GOLD : COL_TEXT, (rh >= 24) ? 1 : 1);
                if (sel && (d->nchoice > 1)) {
                    gfx_fill_tri(fb, rx - 7, ry + rh / 2 - 4, rx - 7, ry + rh / 2 + 4, rx - 2, ry + rh / 2, COL_GOLD);
                }
            }
        }
    }
}

/* ====================================================================== */
/*  picker bottom (custom name / town)                                     */
/* ====================================================================== */

static void render_picker(const Game *g, uint16_t *fb)
{
    int i;
    char buf[96];
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(24, 34, 62), RGB8(12, 18, 38));
    gfx_text_center(fb, VIEW_W / 2, 8, g->picker_for == 0 ? "이름을 지어 주세요" : "마을 이름을 지어 주세요", COL_GOLD, 1);
    /* preview box */
    panel(fb, 48, 18, 160, 20, COL_PANEL, COL_BORDER);
    if (g->picker_buf[0]) {
        gfx_text_center(fb, VIEW_W / 2, 23, g->picker_buf, COL_TEXT, 2);
    } else {
        gfx_text_center(fb, VIEW_W / 2, 23, "?", COL_DIM, 2);
    }
    for (i = 0; i < 20; i++) {
        int rx, ry, rw, rh, sel = (g->picker_sel == i);
        const char *lab = picker_tile_label(g->picker_for, i);
        picker_tile_rect(i, &rx, &ry, &rw, &rh);
        if (!lab) continue;
        panel(fb, rx, ry, rw, rh, sel ? COL_PANEL2 : COL_PANEL, sel ? COL_GOLD : COL_BORDER);
        gfx_text_center(fb, rx + rw / 2, ry + 7, lab, (strcmp(lab, "빈칸") == 0) ? COL_DIM : COL_TEXT, 1);
    }
    for (i = 0; i < 3; i++) {
        int rx, ry, rw, rh, sel = 0;
        int scol = i == 0 ? 20 : (i == 1 ? 22 : 24);
        const char *lab = picker_ctrl_label(i);
        picker_ctrl_rect(i, &rx, &ry, &rw, &rh);
        sel = (g->picker_sel == scol);
        panel(fb, rx, ry, rw, rh, i == 1 ? RGB8(40, 96, 80) : COL_PANEL, sel ? COL_GOLD : (i == 1 ? COL_GREEN : COL_BORDER));
        gfx_text_center(fb, rx + rw / 2, ry + 7, lab, i == 1 ? COL_GREEN : COL_TEXT, 1);
    }
    gfx_text_center(fb, VIEW_W / 2, 184, "터치로 글자를 고르고 완료! · B: 취소", COL_DIM, 1);
    s_copy(buf, sizeof(buf), "");
    (void)buf;
}

/* ====================================================================== */
/*  HUD bottom                                                             */
/* ====================================================================== */

static void quest_text(const Game *g, char *body, int cap, char *prog)
{
    body[0] = 0; prog[0] = 0;
    switch (g->chapter) {
        case 1:
            s_copy(body, cap, "광장의 ㅌ 트래버에게 말을 걸어요!");
            s_copy(prog, cap, "별빛 조각 0/3");
            break;
        case 2:
            s_copy(body, cap, "라임·소나·도토리를 도와 별빛 조각을 모아요!");
            {
                char one[48], two[48];
                s_copy(one, sizeof(one), "꽃 ");
                s_cat_int(one, sizeof(one), g->quest_flower);
                s_cat(one, sizeof(one), "/3 · 물고기 ");
                s_cat_int(one, sizeof(one), g->quest_fish);
                s_cat(one, sizeof(one), "/2");
                s_copy(two, sizeof(two), "모으기 ");
                s_cat_int(two, sizeof(two), g->quest_gather);
                s_cat(two, sizeof(two), "/3 · 별빛 ");
                s_cat_int(two, sizeof(two), g->shards);
                s_cat(two, sizeof(two), "/3");
                s_copy(prog, cap, one);
                s_cat(prog, cap, "\n");
                s_cat(prog, cap, two);
            }
            break;
        case 3:
            if (g->flags & F_PART_GIVEN) s_copy(body, cap, "420 등대 스위치를 올려요!");
            else if (g->flags & F_HAS_PART) s_copy(body, cap, "ㅋ 키보드에게 파워 코어를 전해요!");
            else s_copy(body, cap, "서버실의 ㅋ 키보드에게 물어봐요!");
            s_copy(prog, cap, "별빛 조각 3/3 · 등대 꺼짐");
            break;
        case 4: {
            int gc = greet_count(g);
            if (gc >= GREET_NEED && (g->flags & F_QUIZ_DONE)) s_copy(body, cap, "트래버에게 축제 시작을 알려요!");
            else if (gc >= GREET_NEED) s_copy(body, cap, "ㅇ 오목이의 수수께끼를 풀어요!");
            else if (g->flags & F_QUIZ_DONE) s_copy(body, cap, "친구들에게 인사해요!");
            else s_copy(body, cap, "친구들에게 인사하고 ㅇ 오목이 수수께끼도 풀어요!");
            s_copy(prog, cap, "인사 ");
            s_cat_int(prog, cap, gc);
            s_cat(prog, cap, "/6 · ");
            s_cat(prog, cap, (g->flags & F_QUIZ_DONE) ? "퀴즈 완료" : "퀴즈 미완료");
            break;
        }
        case 5: {
            int n = 0, i;
            for (i = 0; i < CONS_COUNT; i++) if (g->fest_mask & (1 << i)) n++;
            s_copy(body, cap, "14명의 피클에게 말을 걸어 자음 노래를 들어요!");
            s_copy(prog, cap, "자음 노래 ");
            s_cat_int(prog, cap, n);
            s_cat(prog, cap, "/14");
            break;
        }
        case 6:
            if (!(g->flags & F_CH6_MESSAGE)) {
                s_copy(body, cap, "420 등대의 황금 메시지를 해독해요!");
                s_copy(prog, cap, "ㅌ 트래버 · ㅋ 키보드");
            } else {
                s_copy(body, cap, "남쪽 부두의 ㅍ 피읖이와 배를 타요!");
                s_copy(prog, cap, "다음: 비밀 섬 항해");
            }
            break;
        case 7: {
            int n = ((g->rune_mask & 1) ? 1 : 0) + ((g->rune_mask & 2) ? 1 : 0) + ((g->rune_mask & 4) ? 1 : 0);
            int b = 0, r = 0, i;
            for (i = 0; i < BRAZIER_COUNT; i++) if (g->brazier_mask & (1 << i)) b++;
            r = ((g->riddle_mask & 1) ? 1 : 0) + ((g->riddle_mask & 2) ? 1 : 0);
            s_copy(body, cap, "고대 석상 룬 3개를 모아 잠든 피클을 깨워요!");
            s_copy(prog, cap, "룬 ");
            s_cat_int(prog, cap, n);
            s_cat(prog, cap, "/3 · 화로 ");
            s_cat_int(prog, cap, b);
            s_cat(prog, cap, "/3\n퀴즈 ");
            s_cat_int(prog, cap, r);
            s_cat(prog, cap, "/2 · 물고기 ");
            s_cat_int(prog, cap, (g->rune_mask & 2) ? 1 : 0);
            s_cat(prog, cap, "/1");
            break;
        }
        case 8:
            if (g->flags & F_SHRINE_DONE) {
                s_copy(body, cap, "진짜 조합의 성소가 활짝 열렸어요!");
                s_copy(prog, cap, "황금빛 별빛이 쏟아져요!");
            } else {
                s_copy(body, cap, "ㅌ, ㅃ과 조합의 제단을 깨워요!");
                s_copy(prog, cap, "제단에 손을 올려요!");
            }
            break;
        default:
            if (g->area == 1) {
                s_copy(body, cap, "비밀 섬 산책! ㅍ에게 말 걸면 배가 와요.");
                s_copy(prog, cap, "황금 420 등불: ");
                s_cat(prog, cap, (g->flags & F_ISLAND_LANTERN) ? "켜짐" : "꺼짐");
            } else {
                s_copy(body, cap, "피클의 숲 산책! ㅍ에게 말 걸면 비밀 섬으로!");
                s_copy(prog, cap, "자유 여행 · 낚시 · 도감");
            }
            break;
    }
}

static void draw_minimap(const Game *g, uint16_t *fb)
{
    int tx, ty, i;
    int isl = (g->area == 1);
    panel(fb, HUD_MM_X - 1, HUD_MM_Y - 1, HUD_MM_W + 2, HUD_MM_H + 2, RGB8(18, 28, 50), COL_BORDER);
    for (ty = 0; ty < WORLD_H; ty++) {
        for (tx = 0; tx < WORLD_W; tx++) {
            int px = HUD_MM_X + 2 + tx * 4;
            int py = HUD_MM_Y + 2 + ty * 4;
            uint16_t c;
            char ch = (char)map_char_cur(g, tx, ty);
            switch (ch) {
                case 'T': c = isl ? RGB8(22, 118, 96) : RGB8(34, 110, 62); break;
                case '~': c = isl ? RGB8(46, 188, 200) : RGB8(64, 138, 214); break;
                case '=': c = isl ? RGB8(204, 156, 104) : RGB8(178, 124, 72); break;
                case '#': c = isl ? RGB8(196, 188, 224) : RGB8(214, 202, 172); break;
                case ':': c = isl ? RGB8(216, 184, 130) : RGB8(186, 150, 104); break;
                case ',': c = isl ? RGB8(98, 200, 136) : RGB8(104, 186, 106); break;
                case 's': c = RGB8(238, 216, 164); break;
                case 'F': c = RGB8(120, 84, 56); break;
                default: c = isl ? RGB8(96, 198, 132) : RGB8(92, 172, 98); break;
            }
            gfx_fill_rect(fb, px, py, 4, 4, c);
        }
    }
    if (!isl) {
        /* village structures */
        for (i = 0; i < STR_COUNT_TOTAL; i++) {
            const StructureDef *d = &str_defs[i];
            uint16_t c = COL_PINK;
            int px = HUD_MM_X + 2 + (int)d->tx * 4;
            int py = HUD_MM_Y + 2 + (int)d->ty * 4;
            if (d->kind == STR_HOUSE) c = RGB8(226, 96, 86);
            else if (d->kind == STR_SHOP) c = RGB8(88, 176, 120);
            else if (d->kind == STR_SERVER) c = RGB8(120, 150, 210);
            else if (d->kind == STR_JOHAB) c = RGB8(60, 170, 90);
            else if (d->kind == STR_LIGHTHOUSE) c = (g->flags & F_LIGHT_LIT) ? COL_GOLD : RGB8(240, 236, 224);
            gfx_fill_rect(fb, px, py, (int)d->tw * 4, (int)d->th * 4, c);
            if (d->kind == STR_JOHAB) gfx_fill_rect(fb, px + 2, py + 2, 4, 4, COL_GOLD);
        }
    } else {
        /* island shrine, golden lantern, braziers, boat */
        for (i = 0; i < ISLAND_STR_COUNT; i++) {
            const StructureDef *d = &island_str_defs[i];
            int px = HUD_MM_X + 2 + (int)d->tx * 4;
            int py = HUD_MM_Y + 2 + (int)d->ty * 4;
            uint16_t c = (d->kind == STR_SHRINE) ? RGB8(204, 196, 236) : RGB8(255, 214, 90);
            gfx_fill_rect(fb, px, py, (int)d->tw * 4, (int)d->th * 4, c);
            if (d->kind == STR_SHRINE) gfx_fill_rect(fb, px + 4, py + 1, 4, 4, COL_GOLD);
        }
        for (i = 0; i < BRAZIER_COUNT; i++) {
            int px = HUD_MM_X + 2 + (int)brazier_tiles[i][0] * 4;
            int py = HUD_MM_Y + 2 + (int)brazier_tiles[i][1] * 4;
            gfx_fill_rect(fb, px + 1, py + 1, 3, 3, (g->brazier_mask & (1 << i)) ? RGB8(255, 170, 60) : RGB8(110, 104, 140));
        }
        {
            int bx, by;
            boat_pos(g, &bx, &by);
            gfx_fill_rect(fb, HUD_MM_X + 2 + (bx >> 4) * 4, HUD_MM_Y + 2 + (by >> 4) * 4, 3, 3, COL_WHITE);
        }
    }
    /* NPC dots (active only) */
    for (i = 0; i < CONS_TOTAL; i++) {
        int wx, wy, hop, px, py;
        if (!npc_active(g, i)) continue;
        npc_pos(g, i, &wx, &wy, &hop);
        px = HUD_MM_X + 2 + (wx >> 4) * 4;
        py = HUD_MM_Y + 2 + (wy >> 4) * 4;
        gfx_fill_rect(fb, px, py, 3, 3, cons_color(i));
    }
    /* player marker (blinking white) */
    {
        int px = HUD_MM_X + 2 + (g->px >> 4) * 4;
        int py = HUD_MM_Y + 2 + (g->py >> 4) * 4;
        if ((g->frames / 10) & 1) gfx_rect(fb, px - 1, py - 1, 5, 5, COL_WHITE);
        gfx_fill_rect(fb, px, py, 3, 3, COL_WHITE);
    }
}

static void draw_hud_icon(uint16_t *fb, int idx, int cx, int cy)
{
    if (idx == 0) { /* bag */
        gfx_fill_round_rect(fb, cx - 10, cy - 6, 20, 15, 4, RGB8(180, 126, 76));
        gfx_fill_round_rect(fb, cx - 10, cy - 9, 20, 7, 3, RGB8(206, 152, 96));
        gfx_fill_rect(fb, cx - 2, cy - 5, 4, 4, COL_GOLD);
    } else if (idx == 1) { /* dex book */
        gfx_fill_round_rect(fb, cx - 10, cy - 8, 20, 16, 2, RGB8(80, 150, 214));
        gfx_fill_rect(fb, cx - 8, cy - 6, 4, 12, RGB8(60, 110, 170));
        gfx_fill_rect(fb, cx - 2, cy - 4, 10, 2, COL_WHITE);
        gfx_fill_rect(fb, cx - 2, cy, 10, 2, COL_WHITE);
        gfx_fill_rect(fb, cx + 4, cy - 8, 3, 6, COL_GOLD);
    } else if (idx == 2) { /* action star */
        gfx_star4(fb, cx, cy, 9, COL_GOLD);
        gfx_star4(fb, cx, cy, 5, RGB8(255, 250, 220));
    } else { /* save floppy */
        gfx_fill_round_rect(fb, cx - 9, cy - 9, 18, 18, 2, RGB8(120, 160, 220));
        gfx_fill_rect(fb, cx - 5, cy - 7, 10, 6, COL_WHITE);
        gfx_fill_rect(fb, cx - 5, cy + 1, 10, 6, RGB8(60, 90, 140));
        gfx_fill_rect(fb, cx - 2, cy - 6, 4, 4, RGB8(120, 160, 220));
    }
}

static void action_hint(const Game *g, char *buf, int cap)
{
    buf[0] = 0;
    if (g->act_kind == ACT_NONE) return;
    s_copy(buf, cap, "A: ");
    switch (g->act_kind) {
        case ACT_TALK: s_cat(buf, cap, cons_name[g->act_arg]); s_cat(buf, cap, "에게 말 걸기"); break;
        case ACT_GATHER: s_cat(buf, cap, spot_tiles[g->act_arg][0] == 0 ? "나뭇가지 줍기" : "열매 따기"); break;
        case ACT_FLOWER: s_cat(buf, cap, "화단에 꽃씨 심기"); break;
        case ACT_FISH: s_cat(buf, cap, g->area == 1 ? "바다에서 낚시하기" : "연못에서 낚시하기"); break;
        case ACT_HOUSE_DOOR: s_cat(buf, cap, "우리 집 들어가기"); break;
        case ACT_SHOP_DOOR: s_cat(buf, cap, "ㄴ 니은이와 이야기"); break;
        case ACT_SERVER_DOOR: s_cat(buf, cap, "ㅋ 키보드와 이야기"); break;
        case ACT_LIGHTHOUSE: s_cat(buf, cap, "420 등대 살펴보기"); break;
        case ACT_JOHAB: s_cat(buf, cap, "조합의 나무 살펴보기"); break;
        case ACT_SHRINE: s_cat(buf, cap, "조합의 제단 살펴보기"); break;
        case ACT_LANTERN: s_cat(buf, cap, "황금 420 등불 만지기"); break;
        case ACT_BRAZIER: s_cat(buf, cap, "고대 화로에 불 붙이기"); break;
        case ACT_BOAT: s_cat(buf, cap, g->area == 1 ? "나룻배 타고 돌아가기" : "나룻배 타고 비밀 섬으로"); break;
        default: break;
    }
}

static void render_hud(const Game *g, uint16_t *fb)
{
    char body[128], prog[128], buf[160];
    int i, phase = (g->area == 0 && g->chapter == 5) ? TIME_NIGHT : day_phase(g->day_time);

    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(20, 30, 52), RGB8(14, 22, 40));

    draw_minimap(g, fb);

    /* chapter tracker panel (shortened title when the full name exceeds the panel) */
    panel(fb, HUD_CH_X, HUD_CH_Y, HUD_CH_W, HUD_CH_H, COL_PANEL, COL_GOLD);
    {
        const char *ct = chapter_titles[g->chapter];
        if (gfx_text_width(ct, 1) > HUD_CH_W - 12) {
            if (g->chapter == 6) ct = "제6장 · 등대 너머 항해";
            else if (g->chapter == 7) ct = "제7장 · 잠든 15번째";
            else if (g->chapter == 8) ct = "제8장 · 조합의 성소";
        }
        gfx_text(fb, HUD_CH_X + 6, HUD_CH_Y + 5, ct, COL_GOLD, 1);
    }
    gfx_hline(fb, HUD_CH_X + 5, HUD_CH_X + HUD_CH_W - 6, HUD_CH_Y + 16, RGB8(70, 96, 140));
    quest_text(g, body, sizeof(body), prog);
    draw_wrap(fb, HUD_CH_X + 6, HUD_CH_Y + 25, body, COL_TEXT, HUD_CH_W - 12, 2, 12);
    {
        /* progress (may contain \n) */
        char p1[64], p2[64];
        const char *nl = 0;
        int k;
        for (k = 0; prog[k]; k++) if (prog[k] == '\n') { nl = prog + k; break; }
        if (nl) {
            int l1 = (int)(nl - prog);
            if (l1 > 63) l1 = 63;
            memcpy(p1, prog, (size_t)l1); p1[l1] = 0;
            s_copy(p2, sizeof(p2), nl + 1);
            gfx_text(fb, HUD_CH_X + 6, HUD_CH_Y + 52, p1, COL_GREEN, 1);
            gfx_text(fb, HUD_CH_X + 6, HUD_CH_Y + 64, p2, COL_GREEN, 1);
        } else {
            gfx_text(fb, HUD_CH_X + 6, HUD_CH_Y + 58, prog, COL_GREEN, 1);
        }
    }

    /* bag summary strip */
    panel(fb, HUD_BAG_X, HUD_BAG_Y, HUD_BAG_W, HUD_BAG_H, COL_PANEL, COL_BORDER);
    s_copy(buf, sizeof(buf), "코인 ");
    s_cat_int(buf, sizeof(buf), (int)g->coins);
    s_cat(buf, sizeof(buf), "c  씨앗 ");
    s_cat_int(buf, sizeof(buf), g->seeds);
    s_cat(buf, sizeof(buf), "  나뭇가지 ");
    s_cat_int(buf, sizeof(buf), g->wood);
    s_cat(buf, sizeof(buf), "  열매 ");
    s_cat_int(buf, sizeof(buf), g->berry);
    label(fb, HUD_BAG_X + 8, HUD_BAG_Y + 6, buf, COL_TEXT);
    if (g->flags & F_ISLAND_REACHED) {
        s_copy(buf, sizeof(buf), "물고기 ");
        s_cat_int(buf, sizeof(buf), g->fish);
        s_cat(buf, sizeof(buf), " · -4어 ");
        s_cat_int(buf, sizeof(buf), g->fish_m4);
        s_cat(buf, sizeof(buf), " · 황금 420 상어 ");
        s_cat_int(buf, sizeof(buf), g->fish_shark);
    } else {
        s_copy(buf, sizeof(buf), "물고기 ");
        s_cat_int(buf, sizeof(buf), g->fish);
        s_cat(buf, sizeof(buf), " · -2어 ");
        s_cat_int(buf, sizeof(buf), g->fish_m2);
        s_cat(buf, sizeof(buf), " · 황금 420 붕어 ");
        s_cat_int(buf, sizeof(buf), g->fish_gold);
    }
    label(fb, HUD_BAG_X + 8, HUD_BAG_Y + 17, buf, COL_TEXT);

    /* status strip: time + cheer bar + starlight */
    panel(fb, HUD_ST_X, HUD_ST_Y, HUD_ST_W, HUD_ST_H, COL_PANEL, COL_BORDER);
    {
        int cy = HUD_ST_Y + 12;
        if (phase == TIME_DAY) {
            gfx_fill_circle(fb, 14, cy, 5, COL_GOLD);
            gfx_fill_circle(fb, 14, cy, 3, RGB8(255, 248, 200));
        } else if (phase == TIME_SUNSET) {
            gfx_fill_circle(fb, 14, cy, 5, RGB8(255, 150, 90));
            gfx_fill_rect(fb, 8, cy + 1, 13, 5, COL_PANEL);
            gfx_hline(fb, 8, 20, cy + 1, RGB8(255, 190, 120));
        } else {
            gfx_fill_circle(fb, 14, cy, 5, RGB8(240, 236, 200));
            gfx_fill_circle(fb, 16, cy - 1, 4, COL_PANEL);
        }
        gfx_text(fb, 23, HUD_ST_Y + 7, time_name(phase), COL_TEXT, 1);
    }
    gfx_text(fb, 56, HUD_ST_Y + 7, "기운", COL_DIM, 1);
    gfx_fill_round_rect(fb, 84, HUD_ST_Y + 6, 72, 11, 4, RGB8(40, 56, 90));
    gfx_fill_round_rect(fb, 85, HUD_ST_Y + 7, 70, 9, 3, RGB8(24, 34, 56));
    {
        int w = (70 * clampi_int(g->cheer, 0, CHEER_MAX)) / CHEER_MAX;
        if (w > 0) gfx_fill_round_rect(fb, 85, HUD_ST_Y + 7, w < 8 ? 8 : w, 9, 3, g->cheer >= 70 ? COL_GREEN : (g->cheer >= 35 ? COL_GOLD : COL_PINK));
    }
    s_copy(buf, sizeof(buf), "");
    s_cat_int(buf, sizeof(buf), g->cheer);
    gfx_text(fb, 160, HUD_ST_Y + 7, buf, COL_TEXT, 1);
    s_copy(buf, sizeof(buf), "별빛 ");
    s_cat_int(buf, sizeof(buf), g->shards);
    s_cat(buf, sizeof(buf), "/3");
    gfx_text(fb, 196, HUD_ST_Y + 7, buf, RGB8(255, 230, 150), 1);

    /* contextual action hint */
    if (g->act_kind != ACT_NONE) {
        action_hint(g, buf, sizeof(buf));
        gfx_text_center(fb, VIEW_W / 2, HUD_HINT_Y, buf, COL_GOLD, 1);
    } else {
        gfx_text_center(fb, VIEW_W / 2, HUD_HINT_Y, "십자키: 이동  X: 가방  Y: 도감", COL_DIM, 1);
    }

    /* 4 quick touch buttons */
    for (i = 0; i < 4; i++) {
        static const char *const names[4] = { "가방", "도감", "행동", "저장" };
        int rx, ry, rw, rh;
        hud_btn_rect(i, &rx, &ry, &rw, &rh);
        panel(fb, rx, ry, rw, rh, COL_PANEL2, i == 2 ? COL_GOLD : COL_BORDER);
        draw_hud_icon(fb, i, rx + rw / 2, ry + 13);
        gfx_text_center(fb, rx + rw / 2, ry + 26, names[i], COL_TEXT, 1);
    }
    (void)body;
}

/* ====================================================================== */
/*  fishing bottom                                                         */
/* ====================================================================== */

static void render_fish(const Game *g, uint16_t *fb)
{
    int i, cx = 128, bx = 128;
    int by;
    char buf[96];

    if (g->area == 1)
        gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(14, 108, 128), RGB8(22, 158, 164));
    else
        gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(20, 70, 120), RGB8(16, 110, 150));
    /* shimmering water lines */
    for (i = 0; i < 14; i++) {
        int wxx = (i * 53 + g->frames / 2) % (VIEW_W + 40) - 20;
        int wy = 14 + i * 13;
        uint16_t wc;
        if (g->area == 1) wc = (i & 1) ? RGB8(60, 180, 190) : RGB8(40, 150, 164);
        else wc = (i & 1) ? RGB8(40, 120, 168) : RGB8(30, 100, 150);
        gfx_hline(fb, wxx, wxx + 18, wy, wc);
    }
    /* cancel button */
    panel(fb, FISH_CANCEL_X, FISH_CANCEL_Y, FISH_CANCEL_W, FISH_CANCEL_H, COL_PANEL, COL_BORDER);
    gfx_text_center(fb, FISH_CANCEL_X + FISH_CANCEL_W / 2, FISH_CANCEL_Y + 4, "그만", COL_TEXT, 1);
    /* counts */
    if (g->area == 1) {
        s_copy(buf, sizeof(buf), "물고기 ");
        s_cat_int(buf, sizeof(buf), g->fish);
        s_cat(buf, sizeof(buf), " · -4어 ");
        s_cat_int(buf, sizeof(buf), g->fish_m4);
        s_cat(buf, sizeof(buf), " · 상어 ");
        s_cat_int(buf, sizeof(buf), g->fish_shark);
    } else {
        s_copy(buf, sizeof(buf), "물고기 ");
        s_cat_int(buf, sizeof(buf), g->fish);
        s_cat(buf, sizeof(buf), " · -2어 ");
        s_cat_int(buf, sizeof(buf), g->fish_m2);
    }
    gfx_text(fb, 8, 8, buf, RGB8(220, 240, 255), 1);

    if (g->fish_phase == 0) {
        int dots = (g->frames / 14) % 4;
        by = 118 + ((g->frames / 14) & 1);
        /* rod */
        gfx_line(fb, 244, 6, bx, by - 6, RGB8(180, 140, 90));
        gfx_line(fb, 246, 6, bx + 2, by - 6, RGB8(120, 86, 56));
        /* bobber */
        gfx_fill_circle(fb, bx, by, 7, COL_WHITE);
        gfx_fill_rect(fb, bx - 7, by - 1, 15, 4, COL_RED);
        gfx_circle(fb, bx, by, 7, RGB8(80, 60, 60));
        gfx_fill_circle(fb, bx, by, 2, COL_WHITE);
        gfx_ellipse_ring(fb, bx, by + 5, 12 + (g->frames / 6) % 10, 4 + (g->frames / 10) % 4, 1, RGB8(150, 210, 250));
        s_copy(buf, sizeof(buf), "물고기를 기다리는 중");
        for (i = 0; i < dots; i++) s_cat(buf, sizeof(buf), ".");
        gfx_text_center(fb, cx, 40, buf, COL_WHITE, 1);
        gfx_text_center(fb, cx, 164, "! 가 뜨면 A / 터치!", COL_GOLD, 1);
        gfx_text_center(fb, cx, 180, "B: 그만두기", COL_DIM, 1);
    } else if (g->fish_phase == 1) {
        int flash = (g->frames / 4) & 1;
        by = 122 + ((g->fish_timer % 10) < 5 ? 5 : 0);
        gfx_line(fb, 244, 6, bx, by - 6, RGB8(180, 140, 90));
        gfx_fill_circle(fb, bx, by, 7, COL_WHITE);
        gfx_fill_rect(fb, bx - 7, by - 1, 15, 4, COL_RED);
        gfx_ellipse_ring(fb, bx, by + 5, 14 + (g->fish_timer % 12) * 2, 5 + (g->fish_timer % 12), 1, RGB8(190, 235, 255));
        gfx_ellipse_ring(fb, bx, by + 5, 24 + (g->fish_timer % 12) * 2, 8 + (g->fish_timer % 12), 1, RGB8(140, 200, 240));
        /* big "!" */
        {
            uint16_t ec = flash ? COL_GOLD : COL_WHITE;
            gfx_fill_round_rect(fb, bx - 5, by - 58, 10, 22, 4, COL_DARK);
            gfx_fill_round_rect(fb, bx - 3, by - 56, 6, 18, 3, ec);
            gfx_fill_circle(fb, bx, by - 30, 5, COL_DARK);
            gfx_fill_circle(fb, bx, by - 30, 3, ec);
        }
        /* timing bar */
        gfx_fill_round_rect(fb, 26, 148, 204, 16, 5, COL_BORDER);
        gfx_fill_round_rect(fb, 28, 150, 200, 12, 4, RGB8(20, 34, 60));
        {
            int zx0 = 28 + ((g->fish_zone - g->fish_zone_w) * 200) / 100;
            int zw = (2 * g->fish_zone_w * 200) / 100;
            gfx_fill_round_rect(fb, zx0, 150, zw, 12, 3, COL_GOLD);
            gfx_fill_rect(fb, zx0 + 2, 153, zw - 4, 2, RGB8(255, 248, 210));
            {
                int mx = 28 + (g->fish_bar * 200) / 100;
                gfx_fill_rect(fb, mx - 2, 146, 5, 20, COL_WHITE);
                gfx_fill_rect(fb, mx - 1, 147, 3, 18, COL_PINK);
            }
        }
        gfx_text_center(fb, cx, 40, "지금! A / 터치!", flash ? COL_GOLD : COL_WHITE, 1);
        gfx_text_center(fb, cx, 172, "금색 칸에서 멈춰요!", COL_DIM, 1);
    } else {
        /* result overlay */
        panel(fb, 22, 34, 212, 124, RGB8(16, 26, 48), COL_GOLD);
        if (g->fish_kind >= 0) {
            uint16_t fc;
            int fx = 128 + ((g->frames / 6) & 1 ? 2 : 0);
            if (g->fish_kind == 5) fc = RGB8(255, 208, 76);
            else if (g->fish_kind == 4) fc = RGB8(130, 226, 255);
            else if (g->fish_kind == 3) fc = RGB8(255, 156, 110);
            else fc = g->fish_kind == 2 ? RGB8(255, 214, 90) : (g->fish_kind == 1 ? RGB8(120, 220, 255) : RGB8(250, 180, 110));
            if (g->fish_kind == 5) {
                /* 황금 420 상어: big golden shark with dorsal fin & star sparkles */
                gfx_fill_ellipse(fb, fx, 82, 42, 19, RGB8(150, 104, 30));
                gfx_fill_ellipse(fb, fx, 81, 40, 17, fc);
                gfx_fill_tri(fb, fx - 34, 82, fx - 58, 64, fx - 58, 100, fc);
                gfx_fill_tri(fb, fx - 4, 68, fx + 10, 50, fx + 16, 70, RGB8(255, 236, 150));
                gfx_fill_ellipse(fb, fx + 8, 88, 22, 8, RGB8(255, 244, 200));
                gfx_fill_circle(fb, fx + 24, 77, 4, COL_WHITE);
                gfx_fill_circle(fb, fx + 25, 77, 2, COL_DARK);
                gfx_fill_rect(fb, fx + 8, 86, 3, 8, RGB8(196, 142, 52));
                gfx_fill_rect(fb, fx + 18, 86, 3, 8, RGB8(196, 142, 52));
                gfx_star4(fb, fx - 22, 68, 5, COL_WHITE);
                gfx_star4(fb, fx + 4, 62, 4, COL_GOLD);
                gfx_star4(fb, fx + 30, 94, 4, COL_WHITE);
                gfx_star4(fb, fx - 44, 90, 3, COL_GOLD);
            } else {
                /* fish body */
                gfx_fill_ellipse(fb, fx, 82, 34, 17, fc);
                gfx_fill_tri(fb, fx - 30, 82, fx - 50, 68, fx - 50, 96, fc);
                gfx_fill_ellipse(fb, fx + 6, 78, 16, 7, gfx_mix(fc, COL_WHITE, 6));
                gfx_fill_circle(fb, fx + 18, 78, 4, COL_WHITE);
                gfx_fill_circle(fb, fx + 19, 78, 2, COL_DARK);
                gfx_fill_circle(fb, fx - 4, 76, 2, COL_DARK);
                gfx_fill_circle(fb, fx - 10, 86, 2, COL_DARK);
                if (g->fish_kind == 2 || g->fish_kind == 4) {
                    gfx_star4(fb, fx - 18, 72, 4, COL_WHITE);
                    gfx_star4(fb, fx + 2, 90, 3, COL_WHITE);
                }
            }
            gfx_text_center(fb, cx, 108, fish_name[g->fish_kind], COL_WHITE, 2);
            s_copy(buf, sizeof(buf), "잡았다! 보상 +");
            s_cat_int(buf, sizeof(buf), fish_reward[g->fish_kind]);
            s_cat(buf, sizeof(buf), "c");
            gfx_text_center(fb, cx, 126, buf, COL_GOLD, 1);
        } else {
            gfx_fill_ellipse(fb, 128, 84, 30, 14, RGB8(70, 96, 130));
            gfx_fill_tri(fb, 100, 84, 82, 72, 82, 96, RGB8(70, 96, 130));
            gfx_fill_circle(fb, 142, 80, 3, RGB8(190, 210, 230));
            gfx_text_center(fb, cx, 106, "도망갔어요...", COL_TEXT, 2);
            gfx_text_center(fb, cx, 126, "다음엔 꼭 잡아요!", COL_DIM, 1);
        }
        if ((g->frames / 16) & 1) gfx_text_center(fb, cx, 178, "A / 터치로 계속", COL_GOLD, 1);
    }
}

/* ====================================================================== */
/*  dex bottom                                                             */
/* ====================================================================== */

static void render_dex(const Game *g, uint16_t *fb)
{
    int i;
    int ssang = (g->flags & F_SSANG_AWAKENED) != 0;
    int met = 0;
    for (i = 0; i < CONS_COUNT; i++) if (g->met_mask & (1u << i)) met++;
    if (ssang) met++;
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(22, 32, 58), RGB8(12, 18, 38));
    gfx_text(fb, 8, 5, "피클 도감", COL_GOLD, 1);
    {
        char buf[64];
        s_copy(buf, sizeof(buf), "만난 친구 ");
        s_cat_int(buf, sizeof(buf), met);
        s_cat(buf, sizeof(buf), ssang ? "/15" : "/14");
        gfx_text_right(fb, DEX_CLOSE_X - 6, 5, buf, COL_DIM, 1);
    }
    panel(fb, DEX_CLOSE_X, DEX_CLOSE_Y, DEX_CLOSE_W, DEX_CLOSE_H, COL_PANEL, COL_BORDER);
    gfx_text_center(fb, DEX_CLOSE_X + DEX_CLOSE_W / 2, DEX_CLOSE_Y + 3, "닫기", COL_TEXT, 1);

    /* legendary 15th ㅃ chip in the header */
    {
        int rx, ry, rw, rh, sel = (g->dex_sel == CONS_SSANG);
        dex_legend_rect(&rx, &ry, &rw, &rh);
        panel(fb, rx, ry, rw, rh, sel ? RGB8(96, 74, 40) : (ssang ? RGB8(66, 52, 40) : COL_PANEL),
              sel ? COL_GOLD : (ssang ? RGB8(210, 160, 80) : COL_BORDER));
        if (ssang)
            gfx_text_center(fb, rx + rw / 2, ry + 3, "ㅃ 빠밤이", sel ? COL_GOLD : RGB8(255, 224, 150), 1);
        else
            gfx_text_center(fb, rx + rw / 2, ry + 3, "??? 15번", RGB8(120, 120, 150), 1);
    }

    {
        /* compact one-line dex roles (full role text stays in the footer) */
        static const char *const role_short[CONS_COUNT] = {
            "우체부", "상점", "숲지기", "정원사", "요리사", "목수", "낚시꾼",
            "수수께끼", "화가", "음악가", "기술자", "길잡이", "뱃사공", "대장"
        };
        for (i = 0; i < CONS_COUNT; i++) {
            int rx, ry, rw, rh, sel = (g->dex_sel == i);
            int known = (g->met_mask & (1u << i)) != 0;
            dex_cell_rect(i, &rx, &ry, &rw, &rh);
            panel(fb, rx, ry, rw, rh, sel ? COL_PANEL2 : COL_PANEL, sel ? COL_GOLD : COL_BORDER);
            /* round icon */
            {
                int cx = rx + 11, cy = ry + rh / 2;
                gfx_fill_circle(fb, cx, cy, 8, gfx_shade(cons_color(i), 10, 16));
                gfx_jamo_big(fb, cx - 5, cy - 5, i, 1, COL_WHITE, 0);
            }
            /* one clean, vertically centred line: name + compact role */
            gfx_text(fb, rx + 22, ry + 9, known ? cons_name[i] : "???", known ? COL_TEXT : COL_DIM, 1);
            gfx_text(fb, rx + 22 + gfx_text_width(known ? cons_name[i] : "???", 1) + 5, ry + 9,
                     known ? role_short[i] : "비밀 친구",
                     known ? RGB8(176, 200, 232) : RGB8(116, 128, 156), 1);
        }
    }
    /* footer detail */
    panel(fb, 2, 166, 252, 24, COL_PANEL, COL_BORDER);
    {
        int s = g->dex_sel;
        if (s == CONS_SSANG) {
            if (ssang) {
                char left[64];
                s_copy(left, sizeof(left), cons_name[CONS_SSANG]);
                s_cat(left, sizeof(left), " · ");
                s_cat(left, sizeof(left), cons_role[CONS_SSANG]);
                gfx_text(fb, 6, 170, left, COL_GOLD, 1);
                draw_hearts(fb, 196, 170, g->friendship[CONS_SSANG], 5);
                gfx_text_center(fb, VIEW_W / 2, 182, cons_fav[CONS_SSANG], RGB8(255, 224, 170), 1);
            } else {
                gfx_text_center(fb, VIEW_W / 2, 170, "15번째 전설의 피클", RGB8(210, 170, 90), 1);
                gfx_text_center(fb, VIEW_W / 2, 182, "비밀 섬의 제단에서 잠들어 있어요!", COL_DIM, 1);
            }
        } else {
            if (s < 0 || s >= CONS_COUNT) s = 0;
            if (g->met_mask & (1u << s)) {
                char left[64];
                s_copy(left, sizeof(left), cons_name[s]);
                s_cat(left, sizeof(left), " · ");
                s_cat(left, sizeof(left), cons_role[s]);
                gfx_text(fb, 6, 170, left, COL_TEXT, 1);
                draw_hearts(fb, 196, 170, g->friendship[s], 5);
                gfx_text_center(fb, VIEW_W / 2, 182, cons_fav[s], RGB8(255, 224, 170), 1);
            } else {
                gfx_text_center(fb, VIEW_W / 2, 175, "피클의 숲에서 친구를 만나 보세요!", COL_DIM, 1);
            }
        }
    }
}

/* ====================================================================== */
/*  bag bottom                                                             */
/* ====================================================================== */

static void render_bag(const Game *g, uint16_t *fb)
{
    char buf[160];
    int y;
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(22, 32, 58), RGB8(12, 18, 38));
    gfx_text(fb, 8, 6, "가방", COL_GOLD, 1);
    gfx_text_center(fb, VIEW_W / 2, 6, g->area == 1 ? "비밀 섬" : g->town_name, COL_DIM, 1);
    panel(fb, HOUSE_CLOSE_X, HOUSE_CLOSE_Y, HOUSE_CLOSE_W, HOUSE_CLOSE_H, COL_PANEL, COL_BORDER);
    gfx_text_center(fb, HOUSE_CLOSE_X + HOUSE_CLOSE_W / 2, HOUSE_CLOSE_Y + 4, "닫기", COL_TEXT, 1);

    y = 26;
    /* coin */
    gfx_fill_circle(fb, 16, y + 4, 6, COL_GOLD);
    gfx_fill_circle(fb, 16, y + 4, 3, RGB8(255, 248, 200));
    s_copy(buf, sizeof(buf), "코인 ");
    s_cat_int(buf, sizeof(buf), (int)g->coins);
    s_cat(buf, sizeof(buf), "c");
    label(fb, 28, y, buf, COL_TEXT);
    y += 20;
    /* seeds / wood / berry */
    gfx_fill_circle(fb, 16, y + 4, 5, RGB8(120, 200, 110));
    s_copy(buf, sizeof(buf), "씨앗 ");
    s_cat_int(buf, sizeof(buf), g->seeds);
    s_cat(buf, sizeof(buf), "   나뭇가지 ");
    s_cat_int(buf, sizeof(buf), g->wood);
    s_cat(buf, sizeof(buf), "   열매 ");
    s_cat_int(buf, sizeof(buf), g->berry);
    label(fb, 28, y, buf, COL_TEXT);
    y += 20;
    /* fish */
    gfx_fill_ellipse(fb, 16, y + 4, 8, 4, RGB8(120, 190, 240));
    gfx_fill_tri(fb, 8, y + 4, 3, y, 3, y + 8, RGB8(120, 190, 240));
    s_copy(buf, sizeof(buf), "물고기 ");
    s_cat_int(buf, sizeof(buf), g->fish);
    s_cat(buf, sizeof(buf), "   -2어 ");
    s_cat_int(buf, sizeof(buf), g->fish_m2);
    s_cat(buf, sizeof(buf), "   황금 420 붕어 ");
    s_cat_int(buf, sizeof(buf), g->fish_gold);
    label(fb, 28, y, buf, COL_TEXT);
    y += 20;
    if (g->flags & F_ISLAND_REACHED) {
        /* island fish: -4어 & 황금 420 상어 */
        gfx_fill_ellipse(fb, 16, y + 4, 8, 4, RGB8(255, 208, 76));
        gfx_fill_tri(fb, 8, y + 4, 3, y, 3, y + 8, RGB8(255, 208, 76));
        s_copy(buf, sizeof(buf), "섬 물고기  -4어 ");
        s_cat_int(buf, sizeof(buf), g->fish_m4);
        s_cat(buf, sizeof(buf), "   황금 420 상어 ");
        s_cat_int(buf, sizeof(buf), g->fish_shark);
        label(fb, 28, y, buf, COL_GOLD);
        y += 20;
    }
    /* shards + power core */
    gfx_star4(fb, 16, y + 4, 6, COL_GOLD);
    s_copy(buf, sizeof(buf), "별빛 조각 ");
    s_cat_int(buf, sizeof(buf), g->shards);
    s_cat(buf, sizeof(buf), "/3   파워 코어 ");
    s_cat(buf, sizeof(buf), (g->flags & F_HAS_PART) ? "있음" : ((g->flags & F_PART_GIVEN) ? "전달함" : "없음"));
    if (g->flags & F_ISLAND_REACHED) {
        s_cat(buf, sizeof(buf), "   룬 ");
        s_cat_int(buf, sizeof(buf), ((g->rune_mask & 1) ? 1 : 0) + ((g->rune_mask & 2) ? 1 : 0) + ((g->rune_mask & 4) ? 1 : 0));
        s_cat(buf, sizeof(buf), "/3");
    }
    label(fb, 28, y, buf, COL_TEXT);
    y += 20;
    /* tools */
    gfx_fill_rect(fb, 12, y + 1, 2, 8, RGB8(180, 140, 90));
    gfx_fill_rect(fb, 9, y, 8, 3, RGB8(190, 200, 214));
    s_copy(buf, sizeof(buf), "도구: 도끼 ");
    s_cat(buf, sizeof(buf), (g->flags & F_HAS_AXE) ? "있음" : "없음");
    s_cat(buf, sizeof(buf), "   낚싯대 ");
    s_cat(buf, sizeof(buf), (g->flags & F_HAS_ROD) ? "있음" : "없음");
    label(fb, 28, y, buf, COL_TEXT);
    y += 20;
    /* furniture + cheer */
    gfx_fill_round_rect(fb, 10, y, 12, 9, 2, RGB8(180, 126, 76));
    {
        int own = 0, i;
        for (i = 0; i < FURN_COUNT; i++) if (g->furn_owned & (1 << i)) own++;
        s_copy(buf, sizeof(buf), "우리 집 가구 ");
        s_cat_int(buf, sizeof(buf), own);
        s_cat(buf, sizeof(buf), "/4   마을 기운 ");
        s_cat_int(buf, sizeof(buf), g->cheer);
        s_cat(buf, sizeof(buf), "/100");
    }
    label(fb, 28, y, buf, COL_TEXT);
    y += 20;
    /* friendship total */
    {
        int tot = 0, i;
        for (i = 0; i < CONS_TOTAL; i++) tot += g->friendship[i];
        s_copy(buf, sizeof(buf), "친구들 우정 하트 ");
        s_cat_int(buf, sizeof(buf), tot);
        s_cat(buf, sizeof(buf), "/75");
        label(fb, 28, y, buf, COL_TEXT);
        (void)tot;
    }
    gfx_text_center(fb, VIEW_W / 2, 184, "저장 버튼을 누르면 pickle_forest.sav에 기록돼요", COL_DIM, 1);
}

/* ====================================================================== */
/*  house interior bottom                                                  */
/* ====================================================================== */

static void draw_furniture(uint16_t *fb, int idx, int rx, int ry, int rw, int rh, int t)
{
    int cx = rx + rw / 2, cy = ry + rh / 2 + 2;
    if (idx == FURN_DESK) {
        gfx_fill_round_rect(fb, cx - 36, cy - 12, 72, 9, 2, RGB8(178, 124, 76));
        gfx_fill_rect(fb, cx - 32, cy - 4, 6, 20, RGB8(140, 96, 58));
        gfx_fill_rect(fb, cx + 26, cy - 4, 6, 20, RGB8(140, 96, 58));
        gfx_fill_rect(fb, cx - 14, cy - 18, 16, 6, RGB8(240, 240, 250));
        gfx_fill_rect(fb, cx - 12, cy - 18, 3, 6, RGB8(160, 120, 210));
        gfx_fill_rect(fb, cx + 14, cy - 16, 3, 4, RGB8(250, 100, 100));
        gfx_fill_rect(fb, cx + 10, cy - 14, 12, 2, RGB8(250, 100, 100));
    } else if (idx == FURN_BED) {
        gfx_fill_round_rect(fb, cx - 40, cy - 16, 80, 30, 4, RGB8(150, 100, 62));
        gfx_fill_round_rect(fb, cx - 38, cy - 14, 76, 26, 3, RGB8(250, 244, 236));
        gfx_fill_round_rect(fb, cx - 36, cy - 12, 24, 16, 3, COL_WHITE);
        gfx_fill_round_rect(fb, cx - 12, cy - 13, 50, 24, 3, RGB8(255, 150, 190));
        gfx_fill_rect(fb, cx - 10, cy - 6, 46, 2, RGB8(255, 190, 214));
    } else if (idx == FURN_TANK) {
        gfx_fill_round_rect(fb, cx - 32, cy - 26, 64, 46, 4, RGB8(70, 90, 120));
        gfx_fill_round_rect(fb, cx - 30, cy - 24, 60, 42, 3, RGB8(120, 190, 235));
        gfx_fill_rect(fb, cx - 30, cy - 24, 60, 10, RGB8(160, 220, 250));
        gfx_fill_rect(fb, cx - 30, cy + 14, 60, 4, RGB8(180, 150, 110));
        {
            int fx = cx - 14 + ((t / 3) % 28);
            gfx_fill_ellipse(fb, fx, cy - 2, 8, 4, RGB8(30, 90, 160));
            gfx_fill_tri(fb, fx - 7, cy - 2, fx - 14, cy - 7, fx - 14, cy + 3, RGB8(30, 90, 160));
            gfx_pixel(fb, fx + 4, cy - 3, COL_WHITE);
        }
        /* bubbles */
        gfx_circle(fb, cx + 16, cy - 16 + ((t / 4) % 14), 2, COL_WHITE);
        gfx_circle(fb, cx + 22, cy - 10 + ((t / 5) % 12), 1, RGB8(220, 245, 255));
        gfx_fill_rect(fb, cx - 32, cy - 30, 64, 5, RGB8(60, 70, 96));
    } else {
        /* mini server */
        gfx_fill_round_rect(fb, cx - 26, cy - 24, 52, 44, 4, RGB8(80, 104, 150));
        gfx_fill_round_rect(fb, cx - 24, cy - 22, 48, 40, 3, RGB8(44, 60, 98));
        gfx_fill_rect(fb, cx - 18, cy - 16, 36, 3, RGB8(110, 140, 190));
        gfx_fill_rect(fb, cx - 18, cy - 8, 36, 3, RGB8(110, 140, 190));
        gfx_fill_rect(fb, cx - 18, cy, 36, 3, RGB8(110, 140, 190));
        {
            int bl = (t / 6) & 1;
            gfx_fill_circle(fb, cx - 14, cy - 14, 2, bl ? RGB8(120, 240, 150) : RGB8(40, 90, 60));
            gfx_fill_circle(fb, cx - 6, cy - 6, 2, bl ? RGB8(60, 120, 70) : RGB8(255, 210, 90));
            gfx_fill_circle(fb, cx + 2, cy + 2, 2, bl ? RGB8(255, 120, 120) : RGB8(120, 40, 40));
            gfx_fill_circle(fb, cx + 10, cy - 6, 2, bl ? RGB8(120, 240, 150) : RGB8(40, 90, 60));
        }
        gfx_line(fb, cx + 14, cy - 24, cx + 22, cy - 36, RGB8(200, 210, 224));
        gfx_fill_circle(fb, cx + 22, cy - 36, 2, COL_RED);
    }
}

static void render_house(const Game *g, uint16_t *fb)
{
    int i;
    char buf[96];
    /* room background */
    gfx_fill_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(44, 34, 30));
    gfx_fill_rect(fb, HOUSE_ROOM_X, HOUSE_ROOM_Y, HOUSE_ROOM_W, 44, RGB8(246, 228, 200));
    gfx_fill_rect(fb, HOUSE_ROOM_X, HOUSE_ROOM_Y + 44, HOUSE_ROOM_W, HOUSE_ROOM_H - 44, RGB8(196, 146, 94));
    for (i = 0; i < 8; i++) gfx_hline(fb, HOUSE_ROOM_X, HOUSE_ROOM_X + HOUSE_ROOM_W - 1, HOUSE_ROOM_Y + 44 + 11 * i, RGB8(178, 128, 80));
    gfx_rect(fb, HOUSE_ROOM_X, HOUSE_ROOM_Y, HOUSE_ROOM_W, HOUSE_ROOM_H, RGB8(110, 78, 52));
    /* window with curtains */
    gfx_fill_round_rect(fb, 100, 32, 56, 26, 3, RGB8(120, 90, 66));
    gfx_fill_round_rect(fb, 103, 35, 50, 20, 2, RGB8(150, 214, 244));
    gfx_fill_tri(fb, 96, 30, 112, 30, 100, 58, RGB8(255, 160, 190));
    gfx_fill_tri(fb, 160, 30, 144, 30, 156, 58, RGB8(255, 160, 190));
    gfx_fill_rect(fb, 126, 30, 4, 30, RGB8(120, 90, 66));
    /* rug */
    gfx_fill_ellipse(fb, 128, 110, 60, 22, RGB8(210, 120, 120));
    gfx_fill_ellipse(fb, 128, 110, 48, 16, RGB8(238, 160, 150));

    /* header */
    panel(fb, 2, 1, 118, 16, COL_PANEL, COL_GOLD);
    s_copy(buf, sizeof(buf), "우리 집 · ");
    s_cat_int(buf, sizeof(buf), (int)g->coins);
    s_cat(buf, sizeof(buf), "c");
    gfx_text(fb, 8, 5, buf, COL_TEXT, 1);
    panel(fb, 122, 1, 70, 16, COL_PANEL, COL_BORDER);
    {
        int own = 0;
        for (i = 0; i < FURN_COUNT; i++) if (g->furn_owned & (1 << i)) own++;
        s_copy(buf, sizeof(buf), "아늑함 ");
        s_cat_int(buf, sizeof(buf), own);
        s_cat(buf, sizeof(buf), "/4");
        gfx_text_center(fb, 157, 5, buf, COL_GREEN, 1);
    }
    panel(fb, HOUSE_CLOSE_X, HOUSE_CLOSE_Y, HOUSE_CLOSE_W, HOUSE_CLOSE_H, COL_PANEL, COL_BORDER);
    gfx_text_center(fb, HOUSE_CLOSE_X + HOUSE_CLOSE_W / 2, HOUSE_CLOSE_Y + 5, "나가기", COL_TEXT, 1);

    for (i = 0; i < FURN_COUNT; i++) {
        int rx, ry, rw, rh, sel = (g->house_sel == i);
        int owned = (g->furn_owned & (1 << i)) != 0;
        int placed = (g->furn_placed & (1 << i)) != 0;
        furn_slot_rect(i, &rx, &ry, &rw, &rh);
        panel(fb, rx, ry, rw, rh, sel ? RGB8(60, 84, 120) : RGB8(48, 68, 98), sel ? COL_GOLD : COL_BORDER);
        if (placed) {
            draw_furniture(fb, i, rx, ry, rw, rh, g->frames);
            gfx_text_center(fb, rx + rw / 2, ry + rh - 13, furn_name[i], COL_TEXT, 1);
        } else if (owned) {
            gfx_text_center(fb, rx + rw / 2, ry + 12, furn_name[i], COL_TEXT, 1);
            gfx_text_center(fb, rx + rw / 2, ry + 26, "가방에 있음", COL_GOLD, 1);
            if ((g->frames / 20) & 1) gfx_text_center(fb, rx + rw / 2, ry + 40, "A: 배치", COL_DIM, 1);
        } else {
            int can = g->coins >= (uint32_t)furn_cost[i];
            gfx_fill_circle(fb, rx + 16, ry + 18, 6, can ? COL_GOLD : RGB8(110, 110, 130));
            gfx_text(fb, rx + 28, ry + 12, furn_name[i], COL_TEXT, 1);
            s_copy(buf, sizeof(buf), "");
            s_cat_int(buf, sizeof(buf), furn_cost[i]);
            s_cat(buf, sizeof(buf), "c");
            gfx_text_center(fb, rx + rw / 2, ry + 28, buf, can ? COL_GREEN : COL_RED, 1);
            gfx_text_center(fb, rx + rw / 2, ry + 41, furn_desc[i], COL_DIM, 1);
        }
    }
    gfx_text_center(fb, VIEW_W / 2, 180, "A/터치: 구매 · 배치 · 치우기    B: 나가기", COL_DIM, 1);
}

/* ====================================================================== */
/*  credits bottom                                                         */
/* ====================================================================== */

static const char *const kCreditBase[] = {
    "PICKLE FOREST DS",
    "v1.1.1 · 모여봐요 피클의 숲 DS",
    "",
    "우리는 다 만들지 않는다.",
    "우리는 조합한다.",
    "",
    "기획 · 코딩 · 픽셀아트",
    "트래버 x 권은우",
    "",
    "14자음 피클 친구들",
    "ㄱ ㄴ ㄷ ㄹ ㅁ ㅂ ㅅ",
    "ㅇ ㅈ ㅊ ㅋ ㅌ ㅍ ㅎ",
    "",
    "조합 4KB에 담은 별빛",
    "-2어와 황금 420 붕어",
    "",
    "별빛을 모아 줘서 고마워요!",
    "",
    "- 끝 -"
};

static const char *const kCreditTrue[] = {
    "PICKLE FOREST DS",
    "v1.1.1 · 모여봐요 피클의 숲 DS",
    "",
    "우리는 다 만들지 않는다.",
    "우리는 조합한다.",
    "",
    "기획 · 코딩 · 픽셀아트",
    "트래버 x 권은우",
    "",
    "14자음 피클 친구들",
    "ㄱ ㄴ ㄷ ㄹ ㅁ ㅂ ㅅ",
    "ㅇ ㅈ ㅊ ㅋ ㅌ ㅍ ㅎ",
    "",
    "조합 4KB에 담은 별빛",
    "-2어와 황금 420 붕어",
    "",
    "제6~8장 · 420 등대 너머의 비밀 섬",
    "빠밤이 · 쌍비읍의 수호자",
    "-4어와 황금 420 상어",
    "",
    "우리가 함께 만든 모든 순간이 하나의 코드다",
    "",
    "TRUE ENDING",
    "",
    "- 끝 -"
};

static void render_credits(const Game *g, uint16_t *fb)
{
    int i, n;
    const char *const *lines;
    int true_cred = (g->flags & F_SHRINE_DONE) != 0;
    if (true_cred) {
        lines = kCreditTrue;
        n = (int)(sizeof(kCreditTrue) / sizeof(kCreditTrue[0]));
    } else {
        lines = kCreditBase;
        n = (int)(sizeof(kCreditBase) / sizeof(kCreditBase[0]));
    }
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(14, 16, 42), RGB8(28, 22, 56));
    /* twinkling background stars */
    for (i = 0; i < 40; i++) {
        uint32_t h = (uint32_t)(i * 977 + 37);
        int sx = (int)((h * 2654435761u >> 16) % VIEW_W);
        int sy = (int)((h * 40503u >> 8) % VIEW_H);
        if (((g->frames / 8 + i) & 7) == 0) gfx_pixel(fb, sx, sy, RGB8(240, 240, 255));
    }
    for (i = 0; i < n; i++) {
        int y = 30 + i * 26 - (g->credits_timer * 3) / 4;
        const char *t = lines[i];
        /* never draw a line half-clipped at the top or bottom (or under the prompt) */
        if (y < 6 || y > VIEW_H - 26) continue;
        if (!t[0]) continue;
        if (strcmp(t, "PICKLE FOREST DS") == 0 || strcmp(t, "TRUE ENDING") == 0 ||
            strcmp(t, "우리는 다 만들지 않는다.") == 0 || strcmp(t, "우리는 조합한다.") == 0) {
            gfx_text_center(fb, VIEW_W / 2, y, t, COL_GOLD, 2);
        } else if (strcmp(t, "우리가 함께 만든 모든 순간이 하나의 코드다") == 0) {
            gfx_text_center(fb, VIEW_W / 2, y, t, RGB8(255, 232, 150), 1);
        } else if (i == 1) {
            gfx_text_center(fb, VIEW_W / 2, y, t, COL_TEXT, 1);
        } else {
            gfx_text_center(fb, VIEW_W / 2, y, t, COL_TEXT, 1);
        }
    }
    if (g->credits_timer > 120 && ((g->frames / 18) & 1))
        gfx_text_center(fb, VIEW_W / 2, 176, "A / 터치: 자유 놀이로", COL_GOLD, 1);
}

/* ====================================================================== */
/*  v1.1.0 boat voyage cutscene bottom screen                              */
/* ====================================================================== */

static void render_boat_bottom(const Game *g, uint16_t *fb)
{
    int i;
    char lines[4][72];
    int nl;
    const char *msg1 = g->boat_dir ? "출렁출렁... 고향 같은 피클의 숲으로 돌아가는 길!" : "출렁출렁... 달빛 물결을 가르며 나룻배가 미끄러진다!";
    const char *msg2 = g->boat_dir ? "저 앞에 따뜻한 불빛이 반짝반짝!" : "420 등대가 뒤로 멀어지고, 저 앞에 비밀 섬이 보인다!";
    int prog = (g->boat_frames * 100) / BOAT_CUTSCENE_FRAMES;
    if (prog > 100) prog = 100;
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(12, 40, 84), RGB8(8, 22, 56));
    /* shimmering moonlit wave arcs */
    for (i = 0; i < 9; i++) {
        int wy = 112 + i * 9;
        int off = (g->boat_frames / 2 + i * 31) % 60;
        gfx_hline(fb, off, off + 40, wy, (i & 1) ? RGB8(34, 96, 138) : RGB8(24, 74, 116));
        gfx_hline(fb, off + 110, off + 150, wy, (i & 1) ? RGB8(24, 74, 116) : RGB8(34, 96, 138));
    }
    /* ㅍ 피읖이 portrait */
    panel(fb, 6, 6, 56, 56, RGB8(22, 54, 70), cons_color(CONS_PIEUP));
    {
        int bounce = ((g->frames / 8) & 1) ? -1 : 0;
        int blink = ((g->frames % 150) < 7);
        draw_critter_face(fb, 34, 34, CONS_PIEUP, 3, 1, blink, bounce);
    }
    panel(fb, 68, 10, 124, 16, COL_PANEL2, cons_color(CONS_PIEUP));
    gfx_text(fb, 76, 14, "ㅍ 피읖이 · 뱃사공", COL_TEXT, 1);
    gfx_text(fb, 68, 34, g->boat_dir ? "달빛 귀항 중" : "달빛 항해 중", COL_GOLD, 1);
    gfx_text(fb, 68, 46, "비밀 섬 · 420 아일랜드", COL_DIM, 1);

    nl = game_text_wrap(msg1, 232, lines, 4);
    for (i = 0; i < nl && i < 2; i++) gfx_text(fb, 12, 76 + i * 14, lines[i], COL_TEXT, 1);
    nl = game_text_wrap(msg2, 232, lines, 4);
    for (i = 0; i < nl && i < 2; i++) gfx_text(fb, 12, 108 + i * 14, lines[i], RGB8(255, 232, 150), 1);

    /* voyage progress bar */
    gfx_fill_round_rect(fb, 24, 148, 208, 14, 5, COL_BORDER);
    gfx_fill_round_rect(fb, 26, 150, 204, 10, 4, RGB8(16, 30, 58));
    {
        int w = (204 * prog) / 100;
        if (w > 2) gfx_fill_round_rect(fb, 26, 150, w, 10, 4, RGB8(255, 210, 90));
        gfx_fill_circle(fb, 26 + w, 155, 5, COL_WHITE);
        gfx_fill_circle(fb, 26 + w, 155, 3, RGB8(255, 190, 60));
    }
    gfx_text_center(fb, VIEW_W / 2, 168, g->boat_dir ? "피클의 숲이 기다려요!" : "수평선 너머 비밀 섬으로!", RGB8(220, 240, 255), 1);
    if ((g->frames / 16) & 1) gfx_text_center(fb, VIEW_W / 2, 182, "A / 터치: 건너뛰기", COL_GOLD, 1);
}

/* ====================================================================== */
/*  v1.1.0 true ending bottom screen                                       */
/* ====================================================================== */

static void render_true_ending_bottom(const Game *g, uint16_t *fb)
{
    int i;
    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, RGB8(18, 12, 46), RGB8(46, 24, 58));
    for (i = 0; i < 36; i++) {
        uint32_t h = (uint32_t)(i * 733 + 19);
        int sx = (int)((h * 2654435761u >> 16) % VIEW_W);
        int sy = (int)((h * 40503u >> 8) % VIEW_H);
        if (((g->frames / 8 + i) & 7) == 0) gfx_pixel(fb, sx, sy, RGB8(255, 236, 160));
    }
    gfx_round_rect_line(fb, 8, 8, 240, 176, 8, RGB8(210, 170, 80));
    gfx_text_center(fb, VIEW_W / 2, 20, "TRUE ENDING", COL_GOLD, 2);
    gfx_text_center(fb, VIEW_W / 2, 48, "우리가 함께 만든", COL_GOLD, 2);
    gfx_text_center(fb, VIEW_W / 2, 74, "모든 순간이", COL_GOLD, 2);
    gfx_text_center(fb, VIEW_W / 2, 100, "하나의 코드다", RGB8(255, 248, 214), 2);
    gfx_text_center(fb, VIEW_W / 2, 128, "진짜 조합의 성소 · v1.1.1", RGB8(224, 204, 160), 1);
    for (i = 0; i < CONS_TOTAL; i++) {
        int cx = 30 + i * 14;
        gfx_jamo_big(fb, cx - 5, 143, i, 1, cons_color(i), 0);
    }
    if (g->true_end_frames > 30 && ((g->frames / 18) & 1))
        gfx_text_center(fb, VIEW_W / 2, 170, "A / 터치로 크레딧으로", COL_GOLD, 1);
}

/* ====================================================================== */
/*  bottom screen dispatcher                                               */
/* ====================================================================== */

void game_render_bottom(const Game *g, uint16_t *fb)
{
    if (g->state == ST_TITLE) { render_title_bottom(g, fb); return; }
    if (g->state == ST_ARRIVAL) {
        if (g->arrival_fade > 0) {
            if (g->arrival_fade >= 18) gfx_clear(fb, COL_WHITE);
            else gfx_fill_rect(fb, 0, 0, VIEW_W, VIEW_H, COL_WHITE);
            return;
        }
        if (g->bot_mode == BOT_PICKER) { render_picker(g, fb); return; }
        render_dialogue(g, fb);
        return;
    }
    switch (g->bot_mode) {
        case BOT_DIALOGUE: render_dialogue(g, fb); break;
        case BOT_FISH: render_fish(g, fb); break;
        case BOT_DEX: render_dex(g, fb); break;
        case BOT_BAG: render_bag(g, fb); break;
        case BOT_HOUSE: render_house(g, fb); break;
        case BOT_CREDITS: render_credits(g, fb); break;
        case BOT_PICKER: render_picker(g, fb); break;
        case BOT_BOAT: render_boat_bottom(g, fb); break;
        case BOT_TRUE_ENDING: render_true_ending_bottom(g, fb); break;
        default: render_hud(g, fb); break;
    }
}

/* ====================================================================== */
/*  title top scene                                                        */
/* ====================================================================== */

void ui_render_title_top(const Game *g, uint16_t *fb)
{
    int i, x, y;
    int gold = (g->flags & F_GOLD_GLOW) != 0;
    uint16_t topc = gold ? RGB8(30, 20, 54) : RGB8(8, 12, 40);
    uint16_t midc = gold ? RGB8(70, 42, 76) : RGB8(20, 30, 78);
    uint16_t botc = gold ? RGB8(180, 120, 60) : RGB8(44, 58, 118);

    gfx_gradient_rect(fb, 0, 0, VIEW_W, VIEW_H, topc, midc);
    gfx_gradient_rect(fb, 0, 96, VIEW_W, 96, midc, botc);

    /* stars */
    for (i = 0; i < 80; i++) {
        uint32_t h = (i * 977 + 13);
        int sx = (int)((h * 2654435761u >> 16) % VIEW_W);
        int sy = (int)((h * 40503u >> 8) % 120);
        int tw = (g->frames / 6 + i * 5) % 16;
        uint16_t c = tw < 8 ? (gold ? RGB8(255, 240, 180) : RGB8(240, 244, 255)) : RGB8(140, 160, 220);
        if (i % 7 == 0) gfx_star4(fb, sx, sy, 2, c);
        else gfx_pixel(fb, sx, sy, c);
    }
    /* moon */
    gfx_fill_circle(fb, 231, 26, 12, gold ? RGB8(255, 236, 170) : RGB8(248, 244, 214));
    gfx_fill_circle(fb, 228, 23, 3, gold ? RGB8(230, 190, 110) : RGB8(220, 214, 186));
    gfx_fill_circle(fb, 234, 30, 2, gold ? RGB8(230, 190, 110) : RGB8(220, 214, 186));

    /* rolling hills silhouette */
    gfx_fill_ellipse(fb, 60, 190, 120, 62, RGB8(22, 60, 60));
    gfx_fill_ellipse(fb, 210, 192, 130, 60, RGB8(18, 52, 56));
    gfx_fill_rect(fb, 0, 160, VIEW_W, 32, RGB8(16, 46, 50));

    /* big Johab tree center */
    {
        int tx = 128, ty = 148;
        gfx_fill_rect(fb, tx - 7, ty - 60, 14, 62, RGB8(92, 62, 42));
        gfx_fill_rect(fb, tx - 4, ty - 58, 3, 56, RGB8(126, 90, 60));
        gfx_fill_rect(fb, tx - 22, ty - 4, 18, 5, RGB8(92, 62, 42));
        gfx_fill_rect(fb, tx + 5, ty - 4, 18, 5, RGB8(92, 62, 42));
        if (gold) {
            gfx_fill_circle(fb, tx, ty - 70, 30, RGB8(150, 110, 30));
            gfx_fill_circle(fb, tx - 22, ty - 56, 18, RGB8(170, 124, 34));
            gfx_fill_circle(fb, tx + 22, ty - 56, 18, RGB8(170, 124, 34));
            gfx_fill_circle(fb, tx, ty - 76, 20, RGB8(232, 180, 50));
            gfx_fill_circle(fb, tx - 14, ty - 68, 10, RGB8(255, 214, 90));
            gfx_fill_circle(fb, tx + 14, ty - 70, 10, RGB8(255, 214, 90));
        } else {
            gfx_fill_circle(fb, tx, ty - 70, 30, RGB8(26, 92, 60));
            gfx_fill_circle(fb, tx - 22, ty - 56, 18, RGB8(30, 104, 66));
            gfx_fill_circle(fb, tx + 22, ty - 56, 18, RGB8(30, 104, 66));
            gfx_fill_circle(fb, tx, ty - 76, 20, RGB8(44, 132, 80));
            gfx_fill_circle(fb, tx - 14, ty - 68, 10, RGB8(66, 162, 96));
            gfx_fill_circle(fb, tx + 14, ty - 70, 10, RGB8(66, 162, 96));
        }
        /* golden starlight dots */
        for (i = 0; i < 12; i++) {
            int sx = tx - 30 + (i * 37) % 60;
            int sy = ty - 88 + (i * 23) % 44;
            if (((g->frames / 8 + i * 3) & 7) < 6) gfx_star4(fb, sx, sy, 1 + (i & 1), COL_GOLD);
        }
    }

    /* the 14 consonant Pickles peeking along the bottom */
    for (i = 0; i < CONS_COUNT; i++) {
        int cx = 22 + i * 17;
        int cy = 162 + ((g->frames / 12 + i * 3) & 1) * 2;
        int blink = ((g->frames + i * 19) % 130) < 6;
        gfx_fill_circle(fb, cx, cy + 8, 8, RGB8(14, 34, 42));
        gfx_fill_circle(fb, cx, cy + 6, 7, cons_color(i));
        gfx_jamo_big(fb, cx - 5, cy + 1, i, 1, COL_WHITE, 0);
        if (!blink) { gfx_pixel(fb, cx - 2, cy + 1, COL_DARK); gfx_pixel(fb, cx + 2, cy + 1, COL_DARK); }
    }

    /* logo */
    gfx_text_center(fb, VIEW_W / 2, 18, "모여봐요", gold ? COL_GOLD : RGB8(255, 224, 150), 1);
    gfx_text_center_shadow(fb, VIEW_W / 2, 32, "피클의 숲", COL_WHITE, RGB8(30, 50, 90), 3);
    gfx_text_center(fb, VIEW_W / 2, 70, "PICKLE FOREST DS", gold ? COL_GOLD : RGB8(200, 226, 255), 1);
    gfx_text_center(fb, VIEW_W / 2, 84, "v1.1.1 · 420 등대 너머의 비밀 섬", gold ? COL_GOLD : RGB8(255, 224, 150), 1);

    /* drifting starlight motes */
    for (i = 0; i < 14; i++) {
        int mx = (i * 41 + g->frames / 3) % (VIEW_W + 20) - 10;
        int my = 110 - ((i * 29 + g->frames / 5) % 90);
        if ((i & 1) == 0) gfx_pixel(fb, mx, my, gold ? RGB8(255, 240, 170) : RGB8(200, 230, 255));
    }
    (void)x; (void)y;
}

/* ====================================================================== */
/*  arrival cutscene top scene (the sunset forest bus)                     */
/* ====================================================================== */

void ui_render_arrival_top(const Game *g, uint16_t *fb)
{
    int i, t = g->arrival_frames;
    if (g->arrival_fade >= 18) { gfx_clear(fb, COL_WHITE); return; }

    /* dusk sky */
    gfx_gradient_rect(fb, 0, 0, VIEW_W, 90, RGB8(36, 32, 92), RGB8(150, 92, 130));
    gfx_gradient_rect(fb, 0, 90, VIEW_W, 60, RGB8(150, 92, 130), RGB8(255, 186, 116));
    gfx_gradient_rect(fb, 0, 150, VIEW_W, 42, RGB8(60, 52, 92), RGB8(28, 30, 56));

    /* stars up top */
    for (i = 0; i < 46; i++) {
        uint32_t h = (uint32_t)(i * 883 + 7);
        int sx = (int)((h * 2654435761u >> 16) % VIEW_W);
        int sy = (int)((h * 40503u >> 8) % 80);
        int tw = (t / 6 + i * 5) % 16;
        if (tw < 9) gfx_pixel(fb, sx, sy, tw < 4 ? COL_WHITE : RGB8(190, 190, 240));
    }
    /* moon */
    gfx_fill_circle(fb, 206, 34, 13, RGB8(255, 240, 206));
    gfx_fill_circle(fb, 202, 31, 3, RGB8(232, 210, 170));
    gfx_fill_circle(fb, 210, 38, 2, RGB8(232, 210, 170));

    /* 3 parallax forest silhouette layers */
    for (i = 0; i < 12; i++) {
        int x0 = ((i * 34 - t / 7) % 340 + 340) % 340 - 42;
        gfx_fill_circle(fb, x0, 126, 18, RGB8(96, 66, 116));
        gfx_fill_rect(fb, x0 - 3, 126, 6, 26, RGB8(96, 66, 116));
    }
    for (i = 0; i < 12; i++) {
        int x0 = ((i * 38 - t / 5 + 17) % 344 + 344) % 344 - 46;
        gfx_fill_circle(fb, x0, 136, 22, RGB8(54, 48, 96));
        gfx_fill_rect(fb, x0 - 3, 136, 6, 26, RGB8(54, 48, 96));
    }
    for (i = 0; i < 9; i++) {
        int x0 = ((i * 52 - t / 3 + 30) % 360 + 360) % 360 - 56;
        gfx_fill_circle(fb, x0, 146, 26, RGB8(28, 34, 62));
        gfx_fill_rect(fb, x0 - 4, 146, 8, 24, RGB8(28, 34, 62));
    }

    /* road */
    gfx_fill_rect(fb, 0, 166, VIEW_W, 26, RGB8(44, 44, 74));
    gfx_hline(fb, 0, VIEW_W - 1, 166, RGB8(120, 108, 140));
    for (i = 0; i < 10; i++) {
        int x0 = ((i * 34 - t / 2) % 340 + 340) % 340 - 20;
        gfx_fill_rect(fb, x0, 178, 16, 3, RGB8(232, 220, 170));
    }

    /* the little forest bus (wagon) with ㅌ 트래버 peeking */
    {
        int bx = 128, by = 122 + ((t / 10) & 1);
        /* headlight beam to the right */
        gfx_fill_tri(fb, bx + 46, by - 6, bx + 110, by - 26, bx + 110, by + 14, RGB8(255, 236, 170));
        gfx_fill_tri(fb, bx + 46, by - 2, bx + 96, by - 12, bx + 96, by + 8, RGB8(255, 246, 210));
        /* roof rack */
        gfx_fill_rect(fb, bx - 40, by - 40, 56, 4, RGB8(120, 84, 56));
        gfx_fill_round_rect(fb, bx - 34, by - 50, 16, 10, 2, RGB8(200, 140, 90));
        gfx_fill_round_rect(fb, bx - 14, by - 52, 22, 12, 2, RGB8(160, 110, 80));
        /* body */
        gfx_fill_round_rect(fb, bx - 46, by - 38, 96, 46, 8, RGB8(60, 40, 40));
        gfx_fill_round_rect(fb, bx - 44, by - 36, 92, 42, 7, RGB8(250, 196, 96));
        gfx_fill_round_rect(fb, bx - 44, by - 12, 92, 18, 5, RGB8(210, 120, 70));
        /* windows */
        gfx_fill_round_rect(fb, bx - 38, by - 30, 24, 20, 4, RGB8(40, 60, 90));
        gfx_fill_round_rect(fb, bx - 36, by - 28, 20, 16, 3, RGB8(120, 190, 235));
        gfx_fill_round_rect(fb, bx - 8, by - 30, 26, 20, 4, RGB8(40, 60, 90));
        gfx_fill_round_rect(fb, bx - 6, by - 28, 22, 16, 3, RGB8(120, 190, 235));
        /* ㅌ 트래버 peeking from the big window */
        draw_critter_face(fb, bx + 5, by - 20 + ((t / 12) & 1), CONS_TIEUT, 2, 1, ((t + 40) % 120) < 7, 0);
        /* driver window */
        gfx_fill_round_rect(fb, bx + 24, by - 30, 18, 18, 4, RGB8(40, 60, 90));
        gfx_fill_round_rect(fb, bx + 26, by - 28, 14, 14, 3, RGB8(255, 236, 150));
        /* lantern at the back */
        gfx_fill_circle(fb, bx - 48, by - 22, 5, RGB8(255, 230, 150));
        gfx_fill_circle(fb, bx - 48, by - 22, 2, COL_WHITE);
        /* wheel rotation */
        {
            int wheels[2] = { bx - 24, bx + 22 };
            int w_i;
            for (w_i = 0; w_i < 2; w_i++) {
                int wx0 = wheels[w_i], wy0 = by + 6;
                int a = (t * 3 + w_i * 40) & 255;
                gfx_fill_circle(fb, wx0, wy0, 11, RGB8(40, 34, 40));
                gfx_fill_circle(fb, wx0, wy0, 7, RGB8(190, 186, 200));
                gfx_fill_circle(fb, wx0, wy0, 2, RGB8(70, 60, 70));
                {
                    int k;
                    for (k = 0; k < 4; k++) {
                        int aa = (a + k * 64) & 255;
                        int dx = (aa < 64) ? 6 : (aa < 128 ? 0 : (aa < 192 ? -6 : 0));
                        int dy = (aa < 64) ? 0 : (aa < 128 ? 6 : (aa < 192 ? 0 : -6));
                        gfx_line(fb, wx0, wy0, wx0 + dx, wy0 + dy, RGB8(70, 60, 70));
                    }
                }
            }
        }
    }

    /* fireflies drifting */
    for (i = 0; i < 12; i++) {
        int fx = (i * 53 + (t / 2) - ((i % 2) ? (t / 3) : 0)) % (VIEW_W + 20) - 10;
        if (fx < 0) fx += VIEW_W;
        if (fx < 0 || fx >= VIEW_W) continue;
        {
            int fy = 96 + (i * 17 + ((t / 4 + i * 3) % 20)) % 66;
            if (((t / 7 + i * 3) & 7) < 5) gfx_pixel(fb, fx, fy, (i & 1) ? RGB8(255, 246, 170) : RGB8(210, 255, 170));
        }
    }
    if (g->arrival_fade > 0) {
        /* fade to white */
        int w = (g->arrival_fade * VIEW_W) / 18;
        if (w > VIEW_W) w = VIEW_W;
        gfx_fill_rect(fb, 0, 0, w, VIEW_H, COL_WHITE);
    }
}
static uint32_t h32_ui(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}


/* ====================================================================== */
/*  v1.1.0 true ending top scene: grand golden starlight fireworks         */
/* ====================================================================== */

void ui_render_true_ending_top(const Game *g, uint16_t *fb)
{
    static const int8_t cx12[12] = { 100, 87, 50, 0, -50, -87, -100, -87, -50, 0, 50, 87 };
    static const int8_t cy12[12] = { 0, 50, 87, 100, 87, 50, 0, -50, -87, -100, -87, -50 };
    int i, t = g->frames;
    int x, y;

    /* royal night sky fading to a golden horizon */
    gfx_gradient_rect(fb, 0, 0, VIEW_W, 96, RGB8(8, 10, 36), RGB8(32, 20, 64));
    gfx_gradient_rect(fb, 0, 96, VIEW_W, 58, RGB8(32, 20, 64), RGB8(128, 78, 86));
    gfx_gradient_rect(fb, 0, 154, VIEW_W, 38, RGB8(18, 52, 76), RGB8(10, 26, 46));

    /* twinkling stars */
    for (i = 0; i < 90; i++) {
        uint32_t h = h32_ui((uint32_t)(i * 977 + 53));
        int sx = (int)(h % VIEW_W);
        int sy = (int)((h >> 9) % 120);
        int tw = (t / 6 + i * 5) % 16;
        uint16_t c = tw < 8 ? RGB8(250, 244, 220) : RGB8(160, 160, 220);
        if (i % 6 == 0) gfx_star4(fb, sx, sy, 2, COL_GOLD);
        else gfx_pixel(fb, sx, sy, c);
    }
    /* moon */
    gfx_fill_circle(fb, 228, 26, 13, RGB8(120, 110, 130));
    gfx_fill_circle(fb, 228, 26, 11, RGB8(255, 250, 220));
    gfx_fill_circle(fb, 224, 23, 3, RGB8(232, 222, 186));
    gfx_fill_circle(fb, 232, 30, 2, RGB8(232, 222, 186));

    /* grand golden starlight fireworks: 7 rotating bursts */
    for (i = 0; i < 7; i++) {
        int cyc = 96 + i * 13;
        int age = (t + i * 37) % cyc;
        int bx = 36 + (i * 53 + 17) % 188;
        int by = 28 + (i * 29 + 11) % 62;
        int rad, k;
        uint16_t col;
        if (age > 76) continue;
        rad = 4 + (age * 42) / 76;
        {
            static const uint8_t fw_cols[4][3] = { { 255, 218, 96 }, { 255, 158, 224 }, { 132, 230, 255 }, { 255, 248, 210 } };
            int ci = i & 3;
            col = RGB8(fw_cols[ci][0], fw_cols[ci][1], fw_cols[ci][2]);
        }
        for (k = 0; k < 12; k++) {
            int r0 = rad * 2 / 5;
            int x0 = bx + (cx12[k] * r0) / 100;
            int y0 = by + (cy12[k] * r0) / 70;
            int x1 = bx + (cx12[k] * rad) / 100;
            int y1 = by + (cy12[k] * rad) / 70;
            gfx_line(fb, x0, y0, x1, y1, col);
            if ((age + k) % 3 == 0) gfx_star4(fb, x1, y1, (age < 40) ? 2 : 1, (k & 1) ? COL_WHITE : COL_GOLD);
            else gfx_star4(fb, x1, y1, 1, col);
        }
        gfx_star4(fb, bx, by, age < 20 ? 4 : 2, COL_WHITE);
        if (age < 32) gfx_fill_circle(fb, bx, by, 2, RGB8(255, 250, 220));
    }

    /* big golden ㅃ constellation in the sky */
    {
        int jx = 128 - 14, jy = 40;
        gfx_circle(fb, 128, 52, 27 + ((t >> 4) & 1), RGB8(140, 106, 44));
        gfx_jamo_big(fb, jx, jy, CONS_SSANG, 2, COL_GOLD, RGB8(96, 60, 24));
        for (i = 0; i < 8; i++) {
            int a = i * 32 + (t / 2);
            int ang = a & 255;
            int idx = ang >> 5;
            int sx = 128 + (int)(cx12[idx]) * 34 / 100;
            int sy = 52 + (int)(cy12[idx]) * 26 / 100;
            gfx_star4(fb, sx, sy, 2 + (i & 1), (i & 1) ? COL_GOLD : COL_WHITE);
        }
    }

    /* sea horizon waves + island shrine silhouette + all 15 Pickles */
    for (y = 154; y < VIEW_H; y++) {
        for (x = 0; x < VIEW_W; x++) {
            uint16_t c = RGB8(14, 48, 72);
            if (((x + y * 2 + t / 3) % 32) < 8 && (y & 1)) c = RGB8(26, 86, 108);
            if (((x * 3 + y + t / 2) % 48) == 0) c = RGB8(255, 226, 140);
            fb[y * VIEW_W + x] = c;
        }
    }
    /* island mound */
    gfx_fill_ellipse(fb, 128, 196, 116, 42, RGB8(20, 74, 66));
    gfx_fill_ellipse(fb, 128, 194, 100, 30, RGB8(28, 96, 78));
    /* shrine silhouette at the centre */
    gfx_fill_rect(fb, 108, 146, 40, 16, RGB8(170, 162, 206));
    gfx_fill_rect(fb, 116, 132, 24, 16, RGB8(186, 178, 220));
    gfx_fill_circle(fb, 128, 138, 8, COL_GOLD);
    gfx_fill_circle(fb, 128, 138, 4, RGB8(255, 250, 220));
    gfx_star4(fb, 128, 138, 12 + ((t >> 3) & 1), RGB8(255, 232, 150));
    /* palm silhouettes */
    for (i = 0; i < 4; i++) {
        int px = 48 + i * 54 + (i & 1) * 12;
        int ph = 24 + (i & 1) * 8;
        gfx_line(fb, px, 168, px + (i < 2 ? -3 : 3), 168 - ph, RGB8(16, 56, 52));
        gfx_fill_ellipse(fb, px - 4, 168 - ph, 8, 3, RGB8(18, 64, 56));
        gfx_fill_ellipse(fb, px + 4, 168 - ph, 8, 3, RGB8(18, 64, 56));
    }
    /* 15 Pickles arranged along the shore (14 + ㅃ) */
    for (i = 0; i < CONS_TOTAL; i++) {
        int cx = 25 + i * 14 + ((i >= 14) ? 2 : 0);
        int dxm = cx - 128;
        int cy = 158 + (dxm * dxm) / 620 + ((t / 10 + i * 3) & 1) * 1;
        gfx_fill_circle(fb, cx, cy + 5, 6, RGB8(12, 34, 42));
        gfx_fill_circle(fb, cx, cy + 4, 5, cons_color(i));
        gfx_jamo_big(fb, cx - 5, cy - 1, i, 1, COL_WHITE, 0);
    }

    /* falling golden stardust */
    for (i = 0; i < 44; i++) {
        int sx = (int)((i * 67 + t / 2) % VIEW_W);
        int sy = (int)((i * 97 + t / 3 + i * i * 13) % VIEW_H);
        if (((i + t / 4) % 3) != 0) gfx_pixel(fb, sx, sy, (i & 1) ? COL_GOLD : RGB8(255, 248, 210));
    }

    /* top pill */
    {
        const char *txt = "진짜 조합의 성소 · TRUE ENDING";
        int w = gfx_text_width(txt, 1) + 20;
        int px = (VIEW_W - w) / 2;
        gfx_fill_round_rect(fb, px, 6, w, 16, 6, COL_GOLD);
        gfx_fill_round_rect(fb, px + 1, 7, w - 2, 14, 5, RGB8(22, 26, 58));
        gfx_text(fb, px + 10, 10, txt, COL_GOLD, 1);
    }
}
