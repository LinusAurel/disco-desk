/* Disco Desk interface. Two looks share the state and touch ids below: "Braun" (braun.inc) and
   "Nachtglas", defined here: a night ground with soft coloured haze, glass tiles,
   coral for what waits, amber for focus, cyan for work in progress, mint for confirmed.
   Shared by firmware and the Mac preview; reads only the Deck state D. */

#include "icons.inc"

/* ---- tokens (mirrored in mac/Design.swift) ----------------------------- */
#define C_BG 0x09081Au
#define C_TEXT 0xF4F1FFu
#define C_DIM 0xA6A2C6u
#define C_FAINT 0x5F5B82u
#define C_WARM 0xFF9A76u
#define C_AMBER 0xFFC46Bu
#define C_AMBER2 0xFF8A5Cu
#define C_AMBER_INK 0x2A1208u
#define C_COOL 0x7FE0FFu
#define C_MINT 0x8CF0C4u
#define C_ERR 0xFF9C9Cu
#define C_WHITE 0xFFFFFFu

#define M 12     /* outer margin */
#define GAP 10   /* gutter */
#define TILE_W 223
#define TILE_H 98
#define TILE_Y0 40
#define R_TILE 18
#define DOTS_Y 250 /* the strip below the grid holds the page dots */

/* touch ids */
#define ID_DOT 10      /* 10..14 */
#define ID_PAUSE 20    /* pause or resume */
#define ID_FINISH 21   /* hold to finish */
#define ID_NEXT 22     /* next block from the break */
#define ID_ENDBREAK 23
#define ID_LENGTH 40   /* 40..43 */
#define ID_WAITING 50  /* 50..51, a waiting session shown in the break */
#define ID_MEDIA 60    /* 60 previous, 61 play or pause, 62 next, 63 open Spotify and play */

static const unsigned hues[DECK_HUES] = {0x7FB8FFu, 0x5ED6B0u, 0xC9A0FFu, 0xFF9E7Au,
                                         0xE8D36Au, 0x7FDCEBu, 0xF28DB2u, 0xA8C97Au};
static const int lengths[4] = {15, 25, 50, 90};
static const char *length_names[4] = {"Kurz", "Sprint", "Tief", "Flow"};

static int ui_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
static unsigned ui_state_col(const char *s) {
    if (ui_eq(s, "WAIT"))
        return C_WARM;
    if (ui_eq(s, "WORK"))
        return C_COOL;
    if (ui_eq(s, "DONE") || ui_eq(s, "APP"))
        return C_MINT;
    if (ui_eq(s, "ENDED"))
        return C_FAINT;
    return C_DIM;
}
static const char *ui_state_word(const char *s) {
    if (ui_eq(s, "WAIT"))
        return "wartet";
    if (ui_eq(s, "WORK"))
        return "arbeitet";
    if (ui_eq(s, "DONE"))
        return "fertig";
    if (ui_eq(s, "ENDED"))
        return "beendet";
    if (ui_eq(s, "APP"))
        return "läuft";
    if (ui_eq(s, "OFF"))
        return "aus";
    if (ui_eq(s, "IDLE"))
        return "bereit";
    return "";
}
static int ui_motion(void) { return !D.reduce_motion; }
static int ui_focus_active(void) { return D.f_state == F_RUNNING || D.f_state == F_PAUSED; }
static int ui_toast_live(void) { return D.toast[0] && (int32_t)(D.toast_until - D.ms) > 0; }
static void ui_mmss(char *out, int n, int seconds) {
    if (seconds < 0)
        seconds = 0;
    if (seconds >= 6000)
        snprintf(out, (size_t)n, "%d h %02d", seconds / 3600, seconds / 60 % 60);
    else
        snprintf(out, (size_t)n, "%d:%02d", seconds / 60, seconds % 60);
}
static unsigned ui_lerp(unsigned a, unsigned b, int t, int n) { return mix(a, b, (unsigned)(n ? t * 256 / n : 0)); }

/* ---- the ground: a few soft washes of colour over night, cached per mood ---- */
#ifndef UI_BACKDROP
static uint32_t ui_backdrop_mem[W * H];
#define UI_BACKDROP ui_backdrop_mem
#endif
enum { MOOD_START, MOOD_START_WAIT, MOOD_SESSIONS, MOOD_FOCUS, MOOD_RUN, MOOD_BREAK, MOOD_OFF };
typedef struct {
    unsigned c;
    int a, cx, cy, rx, ry;
} Wash;
static void ui_build_backdrop(int mood) {
    static const Wash washes[][2] = {
        {{0x6E3CAAu, 110, 0, 0, 360, 250}, {0x1E3C8Cu, 90, 480, 272, 340, 230}},
        {{0x6E3CAAu, 110, 0, 0, 360, 250}, {0xFF7850u, 62, 480, 272, 340, 230}},
        {{0x3C5AC8u, 100, 480, 0, 400, 260}, {0x6E3CAAu, 50, 0, 272, 300, 200}},
        {{0xFFAA5Au, 84, 240, 320, 330, 300}, {0x6E3CAAu, 84, 0, 0, 300, 210}},
        {{0xFF9646u, 80, 128, 140, 260, 300}, {0x3C2A78u, 60, 480, 0, 300, 220}},
        {{0x28968Cu, 115, 480, 0, 440, 300}, {0x3C50C8u, 64, 0, 272, 300, 200}},
        {{0x4A4460u, 70, 0, 0, 380, 260}, {0, 0, 0, 0, 1, 1}},
    };
    static const unsigned char bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    unsigned base = mood == MOOD_OFF ? 0x0B0B12u : C_BG;
    uint32_t *out = UI_BACKDROP;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            /* channels in 8.8 fixed point so the dither can break up banding */
            int r = (int)((base >> 16) & 255) << 8, g = (int)((base >> 8) & 255) << 8, b = (int)(base & 255) << 8;
            for (int k = 0; k < 2; k++) {
                const Wash *w = &washes[mood][k];
                if (!w->a)
                    continue;
                int dx = (x - w->cx) * 256 / w->rx, dy = (y - w->cy) * 256 / w->ry;
                int d2 = dx * dx + dy * dy; /* 65536 at the rim */
                if (d2 >= 65536)
                    continue;
                int t = (65536 - d2) >> 8;
                int a = w->a * t * t >> 16; /* soft (1-d^2)^2 falloff */
                r += (((int)((w->c >> 16) & 255) << 8) - r) * a >> 8;
                g += (((int)((w->c >> 8) & 255) << 8) - g) * a >> 8;
                b += (((int)(w->c & 255) << 8) - b) * a >> 8;
            }
            int d = bayer[(y & 3) * 4 + (x & 3)] * 16;
            r = (r + d) >> 8;
            g = (g + d) >> 8;
            b = (b + d) >> 8;
            out[(H - 1 - y) * W + W - 1 - x] =
                0xff000000u | (unsigned)(r > 255 ? 255 : r) << 16 | (unsigned)(g > 255 ? 255 : g) << 8 |
                (unsigned)(b > 255 ? 255 : b);
        }
}
static void ui_backdrop(int mood) {
    static int built = -1;
    if (built != mood) {
        ui_build_backdrop(mood);
        built = mood;
    }
    memcpy(surface, UI_BACKDROP, sizeof(uint32_t) * W * H);
}

/* ---- glass ------------------------------------------------------------- */
/* Subsamples (0..16) of pixel (i, j) inside a w x h rounded rectangle of radius r. */
static int ui_cover(int i, int j, int w, int h, int r) {
    if (i < 0 || j < 0 || i >= w || j >= h)
        return 0;
    int ci = i < r ? i : i >= w - r ? w - 1 - i : -1;
    int cj = j < r ? j : j >= h - r ? h - 1 - j : -1;
    if (ci < 0 || cj < 0)
        return 16;
    int n = 0, c = 8 * r, r2 = 64 * r * r;
    for (int a = 0; a < 4; a++)
        for (int b = 0; b < 4; b++) {
            int sx = 8 * ci + 2 * a + 1 - c, sy = 8 * cj + 2 * b + 1 - c;
            n += sx * sx + sy * sy <= r2;
        }
    return n;
}
typedef struct {
    unsigned top, bottom; /* fill, as a vertical gradient */
    int a_top, a_bottom;
    unsigned glow;        /* optional wash inside the glass, centred at (gx, gy) relative to the box */
    int glow_a, gx, gy, grx, gry;
    unsigned edge;        /* hairline; brighter along the top as a highlight */
    int edge_a, high_a;
} Glass;
static void ui_glass(int x, int y, int w, int h, int r, const Glass *g, int op) {
    for (int j = 0; j < h; j++) {
        int py = y + j;
        if (py < 0 || py >= H)
            continue;
        unsigned fc = ui_lerp(g->top, g->bottom, j, h - 1);
        int fa = (g->a_top + (g->a_bottom - g->a_top) * j / (h > 1 ? h - 1 : 1)) * op >> 8;
        int third = h / 3 > 0 ? h / 3 : 1;
        int ea = (j < third ? g->edge_a + (g->high_a - g->edge_a) * (third - j) / third : g->edge_a) * op >> 8;
        int gdy = g->glow_a ? (j - g->gy) * 256 / g->gry : 0;
        for (int i = 0; i < w; i++) {
            int px = x + i;
            if (px < 0 || px >= W)
                continue;
            int outer = ui_cover(i, j, w, h, r);
            if (!outer)
                continue;
            int inner = ui_cover(i - 1, j - 1, w - 2, h - 2, r - 1);
            uint32_t *p = surface + (H - 1 - py) * W + W - 1 - px;
            unsigned c = *p;
            if (inner) {
                c = mix(c, fc, (unsigned)(fa * inner >> 4));
                if (g->glow_a) {
                    int gdx = (i - g->gx) * 256 / g->grx, d2 = gdx * gdx + gdy * gdy;
                    if (d2 < 65536) {
                        int t = (65536 - d2) >> 8;
                        c = mix(c, g->glow, (unsigned)(((g->glow_a * t * t >> 16) * op >> 8) * inner >> 4));
                    }
                }
            }
            if (outer > inner)
                c = mix(c, g->edge, (unsigned)(ea * (outer - inner) >> 4));
            *p = 0xff000000u | c;
        }
    }
}
static const Glass G_TILE = {C_WHITE, C_WHITE, 20, 8, 0, 0, 0, 0, 1, 1, C_WHITE, 16, 40};
static const Glass G_PRESS = {C_WHITE, C_WHITE, 52, 26, 0, 0, 0, 0, 1, 1, C_WHITE, 90, 110};
static const Glass G_AMBER = {0xFFD58Au, 0xFF8A5Cu, 255, 255, 0, 0, 0, 0, 1, 1, 0xFFE8C0u, 0, 150};

/* A soft round light: a solid core of radius r and a glow fading out to radius r + glow. */
static void ui_light(int cx, int cy, int r, int glow, unsigned c, int a) {
    int R = r + glow;
    for (int y = -R - 1; y <= R + 1; y++)
        for (int x = -R - 1; x <= R + 1; x++) {
            int d2 = 4 * (x * x + y * y), rr = 4 * r * r;
            int al = 0;
            if (r && d2 <= rr - 4 * r)
                al = 256;
            else if (r && d2 <= rr + 4 * r)
                al = (rr + 4 * r - d2) * 128 / (4 * r + 1);
            if (glow && d2 < 4 * R * R) {
                int t = (4 * R * R - d2) * 256 / (4 * R * R - rr + 1);
                int ga = t > 256 ? 85 : t * t / 256 / 3;
                if (ga > al)
                    al = ga;
            }
            if (al > 0)
                blend(cx + x, cy + y, c, (unsigned)((al > 256 ? 256 : al) * a >> 8));
        }
}

/* ---- text -------------------------------------------------------------- */
static void ui_center(int x, int w, int y, const char *s, int size, unsigned c) {
    int t = is_num(size) ? tab_width(s, size) : tw(s, size);
    if (is_num(size))
        txt_tab(x + (w - t) / 2, y, s, size, c);
    else if (t > w - 8)
        fit(x + 4, y, s, size, c, w - 8);
    else
        txt(x + (w - t) / 2, y, s, size, c);
}
/* Up to two lines; breaks after a space, a hyphen or at a soft hyphen (which then shows as '-').
   A word too long for the line is cut with a hyphen. Returns the lines used. */
static int ui_wrap(int x, int y, const char *s, int size, unsigned c, int width, int lh) {
    if (tw(s, size) <= width) {
        txt(x, y, s, size, c);
        return 1;
    }
    const Face *f = face(size);
    int hy = tw("-", size), w = 0;
    const char *p = s, *brk = 0, *hard = s;
    int brk_shy = 0;
    while (*p) {
        const char *start = p;
        unsigned g = next_glyph(&p);
        if (g == SHY) {
            if (w + hy <= width)
                brk = p, brk_shy = 1;
            continue;
        }
        w += f->adv[g];
        if (w > width)
            break;
        if (w + hy <= width)
            hard = p;
        if (*start == ' ' || *start == '-')
            brk = p, brk_shy = 0;
    }
    int soft = brk && brk - s > 3;
    const char *cut = soft ? brk : hard;
    char first[72];
    int n = (int)(cut - s) < 68 ? (int)(cut - s) : 68;
    memcpy(first, s, (size_t)n);
    while (n > 0 && first[n - 1] == ' ')
        n--;
    if (n >= 2 && (unsigned char)first[n - 2] == 0xc2 && (unsigned char)first[n - 1] == 0xad)
        n -= 2;
    if (!soft || brk_shy)
        first[n++] = '-';
    first[n] = 0;
    txt(x, y, first, size, c);
    fit(x, y + lh, cut, size, c, width);
    return 2;
}

/* ---- icons ------------------------------------------------------------- */
static void icon_check(int x, int y, unsigned c) {
    for (int k = 0; k < 2; k++) {
        ln(x + 1, y + 6 + k, x + 4, y + 9 + k, c);
        ln(x + 4, y + 9 + k, x + 11, y + 2 + k, c);
    }
}
static void icon_pause(int x, int y, int h, unsigned c) {
    rounded(x, y, 4, h, 2, c);
    rounded(x + 7, y, 4, h, 2, c);
}
static void icon_play(int x, int y, int h, unsigned c) {
    for (int j = 0; j < h; j++) {
        int w = (j < h / 2 ? j : h - 1 - j) * 2 * 10 / h + 1;
        box(x, y + j, w, 1, c);
    }
}

/* ---- chrome ------------------------------------------------------------ */
static void ui_clock(unsigned c) {
    int w = tab_width(D.clock, 17);
    txt_tab(W - 18 - w, 11, D.clock, 17, c);
}
static void ui_dots(int active, int n, int cy) {
    int total = (n - 1) * 11 + 16, x = (W - total) / 2;
    for (int i = 0; i < n; i++) {
        if (i == active) {
            rounded(x, cy - 2, 16, 5, 2, C_TEXT);
            x += 22;
        } else {
            ui_light(x + 2, cy, 2, 0, C_WHITE, 64);
            x += 11;
        }
    }
}
static int ui_waiting(void) {
    int n = 0;
    for (int i = 0; i < 4; i++)
        n += ui_eq(D.tiles[i].state, "WAIT");
    return n;
}
/* Left of the clock: a toast, offline, or what the page wants to say. */
static void ui_header(const char *left, unsigned col, int beacon) {
    int x = 18;
    if (ui_toast_live()) {
        fit(x, 11, D.toast, 16, C_ERR, 340);
    } else if (!D.online) {
        ui_light(x + 4, 20, 4, 0, C_DIM, 256);
        ui_light(x + 4, 20, 2, 0, 0x0B0B12u, 256);
        txt(x + 16, 11, "getrennt", 16, C_DIM);
    } else {
        if (beacon) {
            ui_light(x + 4, 20, 4, 7, C_WARM, 256);
            x += 16;
        }
        fit(x, 11, left, 16, col, 330);
    }
    ui_clock(D.online ? C_DIM : C_FAINT);
}

/* ---- tiles ------------------------------------------------------------- */
static void tile_rect(int i, int *x, int *y) {
    *x = M + (i % 2) * (TILE_W + GAP);
    *y = TILE_Y0 + (i / 2) * (TILE_H + GAP);
}
static void ui_tile(int i) {
    int x, y;
    tile_rect(i, &x, &y);
    const Tile *t = &D.tiles[i];
    const Feedback *f = &D.fb[i];
    int empty = ui_eq(t->state, "EMPTY") || !t->title[0];
    int down = D.pressed == i;
    int phase = f->phase;
    uint32_t age = D.ms - f->since;
    if (phase == FB_OK && age > 2200)
        phase = FB_NONE;
    if ((phase == FB_ERR || phase == FB_OFFLINE) && age > 6000)
        phase = FB_NONE;
    int op = !D.online ? 96 : ui_eq(t->state, "OFF") || ui_eq(t->state, "ENDED") ? 180 : 256;

    if (empty && phase == FB_NONE) {
        for (int k = x + 18; k < x + TILE_W - 18; k += 9) {
            box(k, y, 5, 1, 0x2E2C48u);
            box(k, y + TILE_H - 1, 5, 1, 0x2E2C48u);
        }
        for (int k = y + 18; k < y + TILE_H - 18; k += 9) {
            box(x, k, 1, 5, 0x2E2C48u);
            box(x + TILE_W - 1, k, 1, 5, 0x2E2C48u);
        }
        txt(x + 15, y + 14, "Frei", 18, C_FAINT);
        txt(x + 15, y + TILE_H - 28, "Am Mac belegen", 15, C_FAINT);
        return;
    }
    Glass g = down ? G_PRESS : G_TILE;
    int waiting = ui_eq(t->state, "WAIT") && D.online;
    if (phase == FB_OK) {
        g.glow = C_MINT, g.glow_a = 110, g.gx = 0, g.gy = TILE_H + 10, g.grx = 260, g.gry = 120;
        g.edge = C_MINT, g.edge_a = 70, g.high_a = 110;
    } else if (phase == FB_ERR || phase == FB_OFFLINE) {
        g.glow = 0xFF6E6Eu, g.glow_a = 96, g.gx = 0, g.gy = TILE_H + 10, g.grx = 260, g.gry = 120;
        g.edge = 0xFF7878u, g.edge_a = 80, g.high_a = 90;
    } else if (waiting && !down && phase == FB_NONE) {
        g.glow = 0xFF825Fu, g.glow_a = 150, g.gx = TILE_W, g.gy = TILE_H + 12, g.grx = 280, g.gry = 140;
        g.edge = 0xFF9670u, g.edge_a = 70, g.high_a = 120;
    }
    ui_glass(x, y, TILE_W, TILE_H, R_TILE, &g, op);
    if (phase == FB_PENDING && ui_motion()) {
        /* a slanted sheen sweeps across while the Mac switches */
        int span = TILE_W + 120, p = (int)((D.ms - f->since) / 4 % (unsigned)span) - 60;
        for (int j = 1; j < TILE_H - 1; j++)
            for (int k = -40; k <= 40; k++) {
                int px = p + k + (TILE_H - j) / 3;
                if (px > 2 && px < TILE_W - 3 && ui_cover(px, j, TILE_W, TILE_H, R_TILE) == 16)
                    blend(x + px, y + j, C_WHITE, (unsigned)(40 - (k < 0 ? -k : k)));
            }
    }

    unsigned tc = !D.online || op < 256 ? C_DIM : C_TEXT;
    ui_wrap(x + 15, y + 12, t->title, 18, tc, TILE_W - 30, 21);
    int ly = y + TILE_H - 29;
    if (phase == FB_PENDING) {
        txt(x + 15, ly, age > 4000 ? "startet noch …" : "öffne …", 15, C_TEXT);
        return;
    }
    if (phase == FB_OK) {
        icon_check(x + 15, ly + 3, C_MINT);
        fit(x + 33, ly - 1, f->title, 16, C_MINT, TILE_W - 48);
        return;
    }
    if (phase == FB_ERR || phase == FB_OFFLINE) {
        fit(x + 15, ly - 1, f->title, 16, C_ERR, TILE_W - 30);
        return;
    }
    const char *word = D.online ? ui_state_word(t->state) : "";
    int ww = word[0] ? tw(word, 16) : 0;
    int mx = x + 15;
    if (t->hue < DECK_HUES) {
        rounded(mx, ly + 5, 8, 8, 2, D.online ? hues[t->hue] : C_FAINT);
        mx += 15;
    }
    fit(mx, ly, t->meta, 15, op < 256 ? C_FAINT : C_DIM, x + TILE_W - 15 - mx - (ww ? ww + 10 : 0));
    if (ww)
        txt(x + TILE_W - 15 - ww, ly - 1, word, 16, ui_state_col(t->state));
    if (ui_eq(t->state, "WORK") && D.online) {
        /* a cool light runs along the bottom edge while the session works */
        int span = TILE_W - 2 * R_TILE, p = ui_motion() ? (int)(D.ms / 18 % (unsigned)(span + 80)) - 40 : span / 2;
        for (int k = -40; k <= 40; k++) {
            int px = R_TILE + p + k;
            if (px >= R_TILE && px < TILE_W - R_TILE) {
                unsigned a = (unsigned)(40 - (k < 0 ? -k : k)) * 6;
                blend(x + px, y + TILE_H - 2, C_COOL, a);
                blend(x + px, y + TILE_H - 3, C_COOL, a / 3);
            }
        }
    }
}

static void ui_page_tiles(void) {
    int wait = ui_waiting(), work = 0;
    for (int i = 0; i < 4; i++)
        work += ui_eq(D.tiles[i].state, "WORK");
    char head[48];
    if (D.page == PAGE_SESSIONS) {
        ui_backdrop(D.online ? MOOD_SESSIONS : MOOD_OFF);
        if (wait)
            snprintf(head, sizeof head, "Sitzungen · %d %s", wait, wait == 1 ? "wartet" : "warten");
        else
            snprintf(head, sizeof head, "Sitzungen");
        ui_header(head, C_DIM, 0);
        if (D.session_pages > 1 && D.online && !ui_toast_live()) {
            char pg[8];
            snprintf(pg, sizeof pg, "%d/%d", D.bank, D.session_pages);
            txt(W - 18 - tab_width(D.clock, 17) - 14 - tw(pg, 15), 12, pg, 15, C_FAINT);
        }
    } else {
        ui_backdrop(!D.online ? MOOD_OFF : wait ? MOOD_START_WAIT : MOOD_START);
        if (wait)
            snprintf(head, sizeof head, "%d %s auf dich", wait, wait == 1 ? "wartet" : "warten");
        else if (work)
            snprintf(head, sizeof head, "%d %s", work, work == 1 ? "arbeitet" : "arbeiten");
        else
            snprintf(head, sizeof head, "%s", D.date[0] ? D.date : "Alles ruhig");
        ui_header(head, wait ? C_TEXT : C_DIM, wait > 0);
    }
    for (int i = 0; i < 4; i++)
        ui_tile(i);
}

/* ---- focus ------------------------------------------------------------- */
static int ui_isqrt(unsigned v) {
    unsigned r = 0, b = 1u << 30;
    while (b > v)
        b >>= 2;
    while (b) {
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else
            r >>= 1;
        b >>= 2;
    }
    return (int)r;
}
/* Angle clockwise from 12 o'clock, 0..4095. */
static int ui_angle(int dx, int dy) {
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (!ax && !ay)
        return 0;
    int lo = ax < ay ? ax : ay, hi = ax < ay ? ay : ax;
    int q = lo * 1024 / hi;                                         /* tan, 0..1024 */
    int a = q / 2 + (q * (1024 - q) / 1024) * 112 / 1024;           /* atan in 1/4096 turns, 0..512 */
    if (ax > ay)
        a = 1024 - a; /* now the angle away from the vertical axis */
    if (dx >= 0 && dy < 0)
        return a;
    if (dx >= 0)
        return 2048 - a;
    if (dy >= 0)
        return 2048 + a;
    return (4096 - a) & 4095;
}
/* The focus ring: a dim track, the elapsed arc in an amber gradient with a glow, a bright head. */
static void ui_ring(int cx, int cy, int r, int progress /* 0..4096 */, int lit) {
    int thick = 5, glow = lit ? 11 : 0, R = r + thick + glow;
    unsigned c0 = lit ? 0xFFE6B0u : 0x9A96B8u, c1 = lit ? 0xFF7A55u : 0x5A5678u;
    int inner = r - thick / 2 - glow - 1, outer = r + thick / 2 + glow + 1;
    for (int y = -R; y <= R; y++) {
        int py = cy + y;
        if (py < 0 || py >= H)
            continue;
        for (int x = -R; x <= R; x++) {
            int d2 = x * x + y * y;
            if (d2 < inner * inner || d2 > outer * outer)
                continue;
            int d = ui_isqrt((unsigned)d2 << 8); /* distance in 1/16 px */
            int off = d - r * 16;
            off = off < 0 ? -off : off;
            int core = thick * 8 - off;
            int ang = ui_angle(x, y);
            int on = ang <= progress;
            unsigned c = on ? ui_lerp(c1, c0, ang, progress) : C_WHITE; /* brightest at the head */
            int a = core <= -16 ? 0 : core >= 16 ? 256 : (core + 16) * 8;
            if (!on)
                a = a * 20 / 256;
            else if (glow && off > thick * 8) {
                int g = glow * 16 - (off - thick * 8);
                if (g > 0) {
                    int ga = g * g / (glow * glow) * 80 / 256;
                    if (ga > a)
                        a = ga;
                }
            }
            if (a > 0)
                blend(cx + x, py, c, (unsigned)(a > 256 ? 256 : a));
        }
    }
    if (progress > 0) {
        int s = sin8((unsigned)(progress / 16)), co = sin8((unsigned)(progress / 16 + 64));
        int hx = cx + s * r / 255, hy = cy - co * r / 255;
        ui_light(cx, cy - r, thick / 2, 0, c1, 256);
        ui_light(hx, hy, 5, lit ? 9 : 0, lit ? 0xFFF3D6u : 0xB8B4D0u, 256);
    }
}
static void ui_pill(int x, int y, int w, int h, int kind /* 0 glass, 1 amber, 2 outline */, int down) {
    Glass g = G_TILE;
    if (kind == 1)
        g = G_AMBER;
    if (kind == 2)
        g.a_top = g.a_bottom = 0, g.edge_a = 50, g.high_a = 70;
    if (down) {
        g.a_top += 40;
        g.a_bottom += 40;
        g.edge_a += 60;
        if (kind == 1)
            g.top = 0xFFE4A8u;
    }
    ui_glass(x, y, w, h, h / 2, &g, 256);
}
/* "1 h 12" in numerals, or "47 min" with the unit in text; returns the width. */
static int ui_duration(int x, int y, int seconds, unsigned c, int draw) {
    char v[16];
    int m = seconds / 60;
    if (m >= 60) {
        snprintf(v, sizeof v, "%d h %02d", m / 60, m % 60);
        if (draw)
            txt(x, y, v, 17, c);
        return tw(v, 17);
    }
    snprintf(v, sizeof v, "%d", m);
    int w = tw(v, 17);
    if (draw) {
        txt(x, y, v, 17, c);
        txt(x + w + 4, y + 1, "min", 15, C_DIM);
    }
    return w + 4 + tw("min", 15);
}
static int ui_today(void) {
    int s = D.f_today;
    if (ui_focus_active() && !D.f_break)
        s += D.f_total - D.f_left;
    return s;
}

static void ui_focus_choose(void) {
    ui_backdrop(D.online ? MOOD_FOCUS : MOOD_OFF);
    if (ui_toast_live()) {
        ui_header("", C_DIM, 0);
    } else {
        txt(18, 11, "Heute", 16, C_DIM);
        ui_duration(18 + tw("Heute", 16) + 8, 11, ui_today(), C_TEXT, 1);
        ui_clock(D.online ? C_DIM : C_FAINT);
    }
    int w = (W - 2 * M - 3 * GAP) / 4, y = 42, h = DOTS_Y - 6 - y;
    for (int k = 0; k < 4; k++) {
        int x = M + k * (w + GAP), sel = lengths[k] == D.f_minutes, down = D.pressed == ID_LENGTH + k;
        char v[4];
        snprintf(v, sizeof v, "%d", lengths[k]);
        if (sel) {
            /* the length used last carries the warm light and a halo */
            static const Glass halo = {0xFF9A5Au, 0xFF9A5Au, 6, 6, 0, 0, 0, 0, 1, 1, 0, 0, 0};
            for (int gl = 16; gl > 0; gl -= 4)
                ui_glass(x - gl / 2, y - gl / 2, w + gl, h + gl, R_TILE + gl / 2, &halo, 256);
            Glass g = G_AMBER;
            if (down)
                g.top = 0xFFE4A8u;
            ui_glass(x, y, w, h, R_TILE, &g, 256);
        } else {
            ui_glass(x, y, w, h, R_TILE, down ? &G_PRESS : &G_TILE, 256);
        }
        ui_center(x, w, y + h / 2 - 34, v, 46, sel ? C_AMBER_INK : C_TEXT);
        ui_center(x, w, y + h / 2 + 22, length_names[k], sel ? 16 : 15, sel ? 0x5A2A10u : C_DIM);
    }
}

static void ui_focus_run(void) {
    int running = D.f_state == F_RUNNING;
    ui_backdrop(running && D.online ? MOOD_RUN : MOOD_OFF);
    ui_clock(C_FAINT);
    if (ui_toast_live())
        fit(270, 11, D.toast, 16, C_ERR, 120);
    int total = D.f_total > 0 ? D.f_total : 1;
    int cx = 128, cy = 136, r = 104;
    ui_ring(cx, cy, r, (int)((long)(total - D.f_left) * 4096 / total), running);
    char t[12];
    ui_mmss(t, sizeof t, D.f_left);
    ui_center(cx - 110, 220, cy - 36, t, 62, running ? C_TEXT : C_DIM);
    if (running && D.f_end_known) {
        int w = tw("bis", 15) + 6 + tab_width(D.f_end, 17);
        int x = cx - w / 2;
        txt(x, cy + 34, "bis", 15, C_DIM);
        txt_tab(x + tw("bis", 15) + 6, cy + 33, D.f_end, 17, C_DIM);
    } else if (!running) {
        ui_center(cx - 80, 160, cy + 34, "angehalten", 15, C_DIM);
    }

    int x = 270, wait = ui_waiting();
    txt(x, 50, "Wartet", 15, C_DIM);
    char v[32];
    if (wait)
        snprintf(v, sizeof v, "%d %s", wait, wait == 1 ? "Sitzung" : "Sitzungen");
    else
        snprintf(v, sizeof v, "nichts");
    fit(x, 70, v, 16, wait ? C_TEXT : C_DIM, W - 18 - x);
    txt(x, 108, "Heute", 15, C_DIM);
    int dw = ui_duration(0, 0, ui_today(), 0, 0);
    ui_duration(W - 18 - dw, 107, ui_today(), C_TEXT, 1);
    int bx = x, n = D.f_blocks > 5 ? 5 : D.f_blocks;
    for (int k = 0; k < n; k++, bx += 30)
        rounded(bx, 134, 26, 6, 3, 0x6E5A4Au);
    if (running) {
        ui_light(bx + 13, 137, 0, 12, 0xFF965Au, 200);
        rounded(bx, 134, 26, 6, 3, 0xFFA060u);
    } else {
        rounded(bx, 134, 26, 6, 3, 0x4A4766u);
    }

    int by = 190, bh = 50, pw = 108, fx = x + pw + 8, fw = W - 14 - fx;
    if (running) {
        ui_pill(x, by, pw, bh, 0, D.pressed == ID_PAUSE);
        icon_pause(x + 22, by + 18, 14, C_TEXT);
        txt(x + 40, by + 16, "Anhalten", 16, C_TEXT);
    } else {
        ui_pill(x, by, pw, bh, 1, D.pressed == ID_PAUSE);
        icon_play(x + 20, by + 18, 14, C_AMBER_INK);
        txt(x + 40, by + 15, "Weiter", 18, C_AMBER_INK);
    }
    int down = D.pressed == ID_FINISH;
    ui_pill(fx, by, fw, bh, 2, down);
    if (D.f_hold > 0) {
        static const Glass fill = {C_MINT, C_MINT, 70, 70, 0, 0, 0, 0, 1, 1, C_MINT, 120, 120};
        int hw = fw * D.f_hold / 1000;
        if (hw > bh)
            ui_glass(fx, by, hw, bh, bh / 2, &fill, 256);
    }
    if (down) {
        ui_center(fx, fw, by + 16, "halten …", 15, C_TEXT);
    } else {
        ui_center(fx, fw, by + 8, "Fertig", 16, C_TEXT);
        ui_center(fx, fw, by + 28, "halten", 13, C_DIM);
    }
}

static const char *ui_break_line(void) {
    static const char *lines[] = {
        "Steh auf und schau aus dem Fenster.", "Trink ein Glas Wasser.",
        "Schultern locker, dreimal tief atmen.", "Geh ein paar Schritte.",
        "Augen zu. Eine Minute nur hören.",   "Streck dich einmal richtig durch.",
        "Mach kurz das Fenster auf.",
    };
    return lines[(unsigned)D.f_blocks % (sizeof lines / sizeof lines[0])];
}
static int break_wait[2], break_waits;
static void ui_focus_break(void) {
    ui_backdrop(D.online ? MOOD_BREAK : MOOD_OFF);
    char v[48];
    if (ui_toast_live()) {
        ui_header("", C_DIM, 0);
    } else {
        snprintf(v, sizeof v, "%d min geschafft", D.f_last > 0 ? D.f_last : D.f_minutes);
        txt(18, 11, v, 16, C_MINT);
        ui_clock(C_DIM);
    }
    ui_wrap(18, 46, ui_break_line(), 28, C_TEXT, W - 36, 34);

    char t[12];
    ui_mmss(t, sizeof t, D.f_left);
    int x = 18;
    txt(x, 124, "Pause", 15, C_DIM);
    x += tw("Pause", 15) + 6;
    txt_tab(x, 123, t, 17, C_TEXT);
    x += tab_width(t, 17);
    break_waits = 0;
    for (int i = 0; i < 4 && break_waits < 2; i++)
        if (ui_eq(D.tiles[i].state, "WAIT") && D.online)
            break_wait[break_waits++] = i;
    if (break_waits)
        txt(x + 4, 124, " · hat gewartet", 15, C_DIM);

    int y = 150, h = DOTS_Y - 4 - y, w = (W - 2 * M - GAP) / 2;
    if (break_waits) {
        for (int k = 0; k < break_waits; k++) {
            int tx = M + k * (w + GAP), ti = break_wait[k];
            Glass g = D.pressed == ID_WAITING + k || D.fb[ti].phase == FB_PENDING ? G_PRESS : G_TILE;
            if (g.a_top == G_TILE.a_top) {
                g.glow = 0xFF825Fu, g.glow_a = 150, g.gx = w, g.gy = h + 12, g.grx = 280, g.gry = 120;
                g.edge = 0xFF9670u, g.edge_a = 70, g.high_a = 120;
            }
            ui_glass(tx, y, w, h, R_TILE, &g, 256);
            int lines = tw(D.tiles[ti].title, 16) <= w - 30 ? 1 : 2;
            ui_wrap(tx + 15, y + (h - (lines == 1 ? 16 : 36)) / 2, D.tiles[ti].title, 16, C_TEXT, w - 30, 20);
        }
    } else {
        ui_pill(M, y + 18, w, 56, 1, D.pressed == ID_NEXT);
        snprintf(v, sizeof v, "Nächster Block · %d min", D.f_minutes);
        ui_center(M, w, y + 36, v, 18, C_AMBER_INK);
        ui_pill(M + w + GAP, y + 18, w, 56, 0, D.pressed == ID_ENDBREAK);
        ui_center(M + w + GAP, w, y + 36, "Pause beenden", 18, C_TEXT);
    }
}

static void ui_page_focus(void) {
    if (D.f_break && D.f_state == F_RUNNING)
        ui_focus_break();
    else if (ui_focus_active())
        ui_focus_run();
    else
        ui_focus_choose();
}

/* ---- clock and scenes -------------------------------------------------- */
#include "ambient.inc"
static void ambient_paint(void) {
    ambient_scene(D.scene, D.ms);
    unsigned a = D.online ? 0xE8E5F6u : 0x8C88A8u;
    txt_tab(22, 16, D.clock, 76, a);
    int named = D.scene_at && D.ms - D.scene_at < 3500;
    if (named) {
        txt(26, 104, amb_name(D.scene), 15, 0xC8C4E0u);
        int x = 26;
        for (int i = 0; i < AMB_SCENES; i++) {
            if (i == D.scene % AMB_SCENES) {
                rounded(x, 128, 12, 4, 2, C_TEXT);
                x += 17;
            } else {
                ui_light(x + 2, 130, 2, 0, C_WHITE, 70);
                x += 9;
            }
        }
    } else if (ui_focus_active() && !D.f_break) {
        char t[12];
        ui_mmss(t, sizeof t, D.f_left);
        unsigned c = D.f_state == F_RUNNING ? 0xFFC890u : 0x8C88A8u;
        const char *w = D.f_state == F_RUNNING ? "Fokus" : "angehalten";
        txt(26, 104, w, 15, c);
        txt_tab(26 + tw(w, 15) + 8, 103, t, 17, c);
    }
    if (!D.online) {
        ui_light(30, H - 24, 4, 0, 0x8C88A8u, 200);
        ui_light(30, H - 24, 2, 0, 0x0B0B12u, 256);
        txt(42, H - 32, "getrennt", 13, 0x8C88A8u);
    }
}

/* ---- touch targets: the layout above is the only place they are defined ---- */
/* Nachtglas shows the music page in Braun's night palette (braun.inc, below) */
static int braun_hit(int x, int y);
static void braun_paint_page(int page);
static int glass_hit(int x, int y) {
    if (D.page == PAGE_AMBIENT)
        return -1;
    if (D.page == PAGE_MUSIC)
        return braun_hit(x, y);
    int break_shown = D.page == PAGE_FOCUS && D.f_break && D.f_state == F_RUNNING;
    int run_shown = D.page == PAGE_FOCUS && ui_focus_active() && !break_shown;
    if (y >= DOTS_Y && !run_shown)
        return ID_DOT + (x * PAGE_COUNT / W);
    if (D.page == PAGE_START || D.page == PAGE_SESSIONS) {
        if (y < TILE_Y0 - GAP / 2)
            return -1;
        for (int i = 0; i < 4; i++) {
            int tx, ty;
            tile_rect(i, &tx, &ty);
            if (x >= tx - GAP / 2 && x < tx + TILE_W + GAP / 2 && y >= ty - GAP / 2 && y < ty + TILE_H + GAP / 2)
                return i;
        }
        return -1;
    }
    if (D.page != PAGE_FOCUS)
        return -1;
    if (break_shown) {
        if (y < 140)
            return -1;
        int half = x < W / 2 ? 0 : 1;
        if (break_waits)
            return half < break_waits ? ID_WAITING + half : -1;
        return half ? ID_ENDBREAK : ID_NEXT;
    }
    if (run_shown) {
        if (y >= 180)
            return x < 380 ? ID_PAUSE : ID_FINISH;
        return x < 250 ? ID_PAUSE : -1;
    }
    if (y >= 36) {
        int w = (W - 2 * M - 3 * GAP) / 4, k = (x - M + GAP / 2) / (w + GAP);
        return ID_LENGTH + (k < 0 ? 0 : k > 3 ? 3 : k);
    }
    return -1;
}

/* ---- entry ------------------------------------------------------------- */
static void glass_paint_page(int page) {
    if (page == PAGE_AMBIENT) {
        ambient_paint();
        return;
    }
    if (page == PAGE_MUSIC) {
        int night = D.night;
        D.night = 1;
        braun_paint_page(page);
        D.night = night;
        return;
    }
    if (page == PAGE_FOCUS)
        ui_page_focus();
    else
        ui_page_tiles();
    if (!(page == PAGE_FOCUS && ui_focus_active() && !(D.f_break && D.f_state == F_RUNNING)))
        ui_dots(page, PAGE_COUNT, DOTS_Y + 8);
}

/* ---- themes: Nachtglas above, Braun in braun.inc; D.theme picks one ------ */
#include "braun.inc"
static int ui_hit(int x, int y) { return D.theme == THEME_BRAUN ? braun_hit(x, y) : glass_hit(x, y); }
static void paint_page(int page) {
    if (D.theme == THEME_BRAUN)
        braun_paint_page(page);
    else
        glass_paint_page(page);
}
static unsigned ui_ground(void) { return D.theme == THEME_BRAUN ? b_pals[D.night ? 1 : 0].bg : C_BG; }

/* Transitions dissolve through the ground: 360 ms out, 360 ms in; wake is a quick 220 ms rise. */
static void paint(void) {
    uint32_t t = D.ms - D.trans_start;
    unsigned ground = ui_ground();
    if (D.trans == 1 && ui_motion() && t < 720) {
        if (t < 360) {
            paint_page(D.trans_from);
            fade_frame(ground, t * 256 / 360);
        } else {
            paint_page(PAGE_AMBIENT);
            fade_frame(ground, (720 - t) * 256 / 360);
        }
        return;
    }
    if (D.trans == 2 && ui_motion() && t < 220) {
        paint_page(D.page);
        fade_frame(ground, (220 - t) * 256 / 220);
        return;
    }
    D.trans = 0;
    paint_page(D.page);
}
