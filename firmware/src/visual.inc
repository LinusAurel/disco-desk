/* Disco Desk interface, "Nachtinstrument": ink ground, hairlines, one warm accent for action,
   jade for confirmed, blue for work in progress, coral for what needs a fix.
   Shared by firmware and the Mac preview; reads only the Deck state D. */

/* ---- tokens (mirrored in mac/Design.swift) ----------------------------- */
#define C_INK 0x0A0E1Au
#define C_PANEL 0x121829u
#define C_RAISE 0x182036u
#define C_RAISE2 0x1F2942u
#define C_PRESS 0x3A3540u
#define C_LINE 0x263150u
#define C_LINE2 0x323F63u
#define C_TEXT 0xECEFF4u
#define C_SOFT 0xB8C0D0u
#define C_DIM 0x8E99B0u
#define C_FAINT 0x4A5570u
#define C_AMBER 0xFFB842u
#define C_AMBER_D 0x5A4522u
#define C_AMBER_INK 0x241A08u
#define C_JADE 0x5ED6B0u
#define C_JADE_D 0x1E4A3Eu
#define C_BLUE 0x7AA2FFu
#define C_CORAL 0xFF7A66u
#define C_CORAL_D 0x5A2A24u

#define R_TILE 12
#define R_PILL 10
#define M 12   /* outer margin */
#define GAP 8  /* gutter */
#define HEAD 36
#define NAV_Y 224
#define TILE_W 224
#define TILE_H 84
#define TILE_Y0 42
#define FOCUS_SPLIT 300 /* pause | finish while a block runs */

static const unsigned hues[DECK_HUES] = {0x6FB7FFu, 0x5ED6B0u, 0xC9A0FFu, 0xFF9E7Au,
                                         0xE8D36Au, 0x7FDCEBu, 0xF28DB2u, 0xA8C97Au};

static int ui_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
static unsigned ui_state_col(const char *s) {
    if (ui_eq(s, "WAIT"))
        return C_AMBER;
    if (ui_eq(s, "WORK"))
        return C_BLUE;
    if (ui_eq(s, "DONE") || ui_eq(s, "APP"))
        return C_JADE;
    if (ui_eq(s, "ENDED"))
        return C_CORAL;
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
static void ui_center(int x, int w, int y, const char *s, int size, unsigned c) {
    int t = tw(s, size);
    if (t > w - 8) {
        fit(x + 4, y, s, size, c, w - 8);
        return;
    }
    txt(x + (w - t) / 2, y, s, size, c);
}
static int ui_motion(void) { return !D.reduce_motion; }

/* ---- icons, 14 px grid ------------------------------------------------- */
static void icon_check(int x, int y, unsigned c) {
    for (int k = 0; k < 2; k++) {
        ln(x + 1, y + 7 + k, x + 5, y + 11 + k, c);
        ln(x + 5, y + 11 + k, x + 13, y + 2 + k, c);
    }
}
static void icon_pause(int x, int y, int h, unsigned c) {
    box(x, y, 4, h, c);
    box(x + 8, y, 4, h, c);
}
static void icon_play(int x, int y, int h, unsigned c) {
    for (int j = 0; j < h; j++) {
        int w = (j < h / 2 ? j : h - 1 - j) * 2 * 11 / h + 1;
        box(x, y + j, w, 1, c);
    }
}
static void icon_kind(int x, int y, int kind, unsigned c) {
    switch (kind) {
    case ICON_TERMINAL: /* prompt chevron and cursor */
        ln(x + 1, y + 3, x + 5, y + 7, c);
        ln(x + 5, y + 7, x + 1, y + 11, c);
        box(x + 7, y + 10, 6, 2, c);
        break;
    case ICON_DESKTOP: /* window */
        ln(x, y + 2, x + 13, y + 2, c);
        ln(x, y + 12, x + 13, y + 12, c);
        ln(x, y + 2, x, y + 12, c);
        ln(x + 13, y + 2, x + 13, y + 12, c);
        box(x, y + 2, 14, 3, c);
        break;
    case ICON_CODEX: /* hexagon */
        ln(x + 3, y + 1, x + 10, y + 1, c);
        ln(x + 10, y + 1, x + 13, y + 7, c);
        ln(x + 13, y + 7, x + 10, y + 13, c);
        ln(x + 10, y + 13, x + 3, y + 13, c);
        ln(x + 3, y + 13, x, y + 7, c);
        ln(x, y + 7, x + 3, y + 1, c);
        break;
    case ICON_SHORTCUT: /* bolt */
        ln(x + 8, y, x + 3, y + 7, c);
        ln(x + 3, y + 7, x + 10, y + 7, c);
        ln(x + 10, y + 7, x + 5, y + 14, c);
        break;
    case ICON_LINK:
        rounded(x, y + 4, 8, 6, 3, c);
        rounded(x + 6, y + 4, 8, 6, 3, c);
        break;
    case ICON_EMPTY:
        box(x + 6, y + 1, 2, 12, c);
        box(x + 1, y + 6, 12, 2, c);
        break;
    default: /* app: rounded square */
        rounded(x + 1, y + 1, 12, 12, 4, c);
        rounded(x + 3, y + 3, 8, 8, 2, C_RAISE);
        break;
    }
}

/* ---- chrome ------------------------------------------------------------ */
static int ui_toast_live(void) { return D.toast[0] && (int32_t)(D.toast_until - D.ms) > 0; }
static int ui_focus_active(void) { return D.f_state == F_RUNNING || D.f_state == F_PAUSED; }
static void ui_mmss(char *out, int n, int seconds) {
    if (seconds < 0)
        seconds = 0;
    snprintf(out, (size_t)n, "%02d:%02d", seconds / 60, seconds % 60);
}

static void ui_header(const char *left, unsigned left_col) {
    box(0, 0, W, HEAD, C_INK);
    /* a remedy replaces the summary for a few seconds, where the eye already looks for status */
    if (ui_toast_live()) {
        left = D.toast;
        left_col = C_CORAL;
    }
    int room = D.online ? 380 : 300;
    fit(M + 2, 9, left, 18, left_col, room);
    int x = W - M - 2 - tab_width(D.clock, 18);
    txt_tab(x, 9, D.clock, 18, D.online ? C_TEXT : C_DIM);
    /* link indicator: jade dot online, hollow coral ring offline */
    if (D.online) {
        rounded(x - 14, 16, 7, 7, 3, C_JADE);
        x -= 14;
    } else {
        int w = tw("offline", 18);
        txt(x - 10 - w, 9, "offline", 18, C_CORAL);
        rounded(x - 24 - w, 15, 8, 8, 4, C_CORAL);
        rounded(x - 22 - w, 17, 4, 4, 2, C_INK);
        x -= 24 + w;
    }
    ln(M, HEAD - 1, W - M - 1, HEAD - 1, C_LINE);
}

static void ui_nav(void) {
    static const char *names[4] = {"Start", "Sitzungen", "Fokus", "Ruhe"};
    box(0, NAV_Y, W, H - NAV_Y, C_INK);
    ln(M, NAV_Y, W - M - 1, NAV_Y, C_LINE);
    int active = D.page == PAGE_AMBIENT ? PAGE_REST : D.page;
    for (int i = 0; i < 4; i++) {
        int x = i * 120;
        int on = active == i, down = D.pressed == 10 + i;
        if (on || down)
            panel(x + 6, NAV_Y + 4, 108, 42, R_PILL, down ? C_PRESS : C_RAISE, on ? C_LINE2 : C_LINE);
        if (on)
            box(x + 44, NAV_Y + 41, 32, 2, C_AMBER);
        unsigned c = on ? C_TEXT : C_DIM;
        if (i == PAGE_FOCUS && ui_focus_active()) {
            char t[8];
            ui_mmss(t, sizeof t, D.f_left);
            unsigned fc = D.f_state == F_RUNNING ? C_AMBER : C_SOFT;
            int w = tab_width(t, 18) + 18;
            int tx = x + (120 - w) / 2;
            if (D.f_state == F_PAUSED)
                icon_pause(tx, NAV_Y + 17, 12, fc);
            else
                rounded(tx + 1, NAV_Y + 19, 8, 8, 4, fc);
            txt_tab(tx + 18, NAV_Y + 13, t, 18, fc);
        } else if (i == PAGE_FOCUS && D.f_state == F_DONE) {
            ui_center(x, 120, NAV_Y + 13, "Geschafft", 18, C_JADE);
        } else {
            ui_center(x, 120, NAV_Y + 13, names[i], 18, c);
        }
    }
}


/* ---- tiles ------------------------------------------------------------- */
/* A title gets one line at 24 px when it fits, otherwise two at 20 px, broken after a space
   or hyphen so the distinguishing end of similar titles stays visible. Returns the lines used. */
static int ui_title(int x, int y, const char *s, unsigned c, int width) {
    if (tw(s, 24) <= width) {
        txt(x, y, s, 24, c);
        return 1;
    }
    const Face *f = face(20);
    int hy = tw("-", 20);
    const char *p = s, *brk = 0, *hard = s;
    int w = 0;
    while (*p) {
        const char *start = p;
        unsigned g = next_glyph(&p);
        w += f->adv[g];
        if (w > width)
            break;
        if (w + hy <= width)
            hard = p; /* a mid-word break leaves room for its hyphen */
        if (*start == ' ' || *start == '-')
            brk = p;
    }
    int soft = brk && brk - s > 3;
    const char *cut = soft ? brk : hard;
    char first[64];
    int n = (int)(cut - s) < 62 ? (int)(cut - s) : 62;
    memcpy(first, s, (size_t)n);
    while (n > 0 && first[n - 1] == ' ')
        n--;
    if (!soft)
        first[n++] = '-';
    first[n] = 0;
    txt(x, y, first, 20, c);
    fit(x, y + 24, cut, 20, c, width);
    return 2;
}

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
    unsigned stroke = down ? C_AMBER : ui_eq(t->state, "WAIT") ? C_AMBER_D : C_LINE;
    unsigned fill = down ? C_PRESS : C_RAISE; /* a warm lift that reads at arm's length */
    int phase = f->phase;
    uint32_t age = D.ms - f->since;
    if (phase == FB_OK && age > 2200)
        phase = FB_NONE;
    if ((phase == FB_ERR || phase == FB_OFFLINE) && age > 6000)
        phase = FB_NONE;

    if (empty && phase == FB_NONE) {
        /* dashed outline marks a free place */
        for (int k = x + 10; k < x + TILE_W - 10; k += 8) {
            box(k, y, 4, 1, C_LINE);
            box(k, y + TILE_H - 1, 4, 1, C_LINE);
        }
        for (int k = y + 10; k < y + TILE_H - 10; k += 8) {
            box(x, k, 1, 4, C_LINE);
            box(x + TILE_W - 1, k, 1, 4, C_LINE);
        }
        icon_kind(x + 14, y + 16, ICON_EMPTY, C_FAINT);
        txt(x + 36, y + 14, "Frei", 16, C_DIM);
        txt(x + 14, y + 52, "Am Mac belegen", 16, C_FAINT);
        return;
    }
    if (phase == FB_PENDING)
        ring(x, y, TILE_W, TILE_H, R_TILE, C_SOFT, fill);
    else if (phase == FB_OK)
        ring(x, y, TILE_W, TILE_H, R_TILE, C_JADE, fill);
    else if (phase == FB_ERR || phase == FB_OFFLINE)
        ring(x, y, TILE_W, TILE_H, R_TILE, C_CORAL, fill);
    else
        panel(x, y, TILE_W, TILE_H, R_TILE, fill, stroke);

    /* title: the one thing readable from the chair */
    int lines = ui_title(x + 14, y + (phase == FB_NONE ? 8 : 6), t->title, D.online ? C_TEXT : C_SOFT, TILE_W - 28);

    /* second line: identity on the left, state or feedback on the right */
    int ly = lines == 1 ? y + 48 : y + 58;
    if (phase == FB_PENDING) {
        txt(x + 14, ly, age > 4000 ? "startet noch …" : "öffne …", 18, C_SOFT);
        if (ui_motion()) {
            int span = TILE_W - 40, p = (int)((D.ms - f->since) / 5 % (unsigned)(span + 60)) - 60;
            for (int k = 0; k < 60; k++)
                if (p + k >= 0 && p + k < span) {
                    unsigned a = (unsigned)(k < 30 ? k * 8 : (60 - k) * 8);
                    blend(x + 20 + p + k, y + TILE_H - 5, C_TEXT, a);
                    blend(x + 20 + p + k, y + TILE_H - 4, C_TEXT, a);
                }
        }
        return;
    }
    if (phase == FB_OK) {
        icon_check(x + 13, ly + 2, C_JADE);
        fit(x + 34, ly, f->title, 18, C_JADE, TILE_W - 48);
        return;
    }
    if (phase == FB_ERR || phase == FB_OFFLINE) {
        fit(x + 14, ly, f->title, 18, C_CORAL, TILE_W - 28);
        return;
    }
    const char *word = D.online ? ui_state_word(t->state) : "";
    unsigned sc = ui_state_col(t->state);
    int ww = word[0] ? tw(word, 18) : 0;
    int mx = x + 14;
    if (t->hue < DECK_HUES) {
        rounded(mx, ly + 5, 10, 10, 3, hues[t->hue]);
        mx += 18;
    }
    fit(mx, ly, t->meta, 18, C_DIM, x + TILE_W - 14 - mx - (ww ? ww + 10 : 0));
    if (ww)
        txt(x + TILE_W - 14 - ww, ly, word, 18, sc);
    if (ui_eq(t->state, "WORK") && D.online) {
        int span = TILE_W - 28 - 30;
        int p = ui_motion() ? (int)(D.ms / 40 % (unsigned)span) : span / 2;
        box(x + 14 + p, y + TILE_H - 4, 30, 2, C_BLUE);
    }
}

static void ui_tiles_summary(char *out, int n) {
    int wait = 0, work = 0;
    for (int i = 0; i < 4; i++) {
        wait += ui_eq(D.tiles[i].state, "WAIT");
        work += ui_eq(D.tiles[i].state, "WORK");
    }
    if (!D.online)
        snprintf(out, (size_t)n, "Mac nicht verbunden");
    else if (wait && work)
        snprintf(out, (size_t)n, "%d %s · %d arbeitet", wait, wait == 1 ? "wartet" : "warten", work);
    else if (wait)
        snprintf(out, (size_t)n, "%d %s auf dich", wait, wait == 1 ? "wartet" : "warten");
    else if (work)
        snprintf(out, (size_t)n, "%d %s", work, work == 1 ? "arbeitet" : "arbeiten");
    else
        snprintf(out, (size_t)n, "%s", D.date[0] ? D.date : "Alles ruhig");
}

static void ui_page_tiles(void) {
    char head[48];
    if (D.page == PAGE_SESSIONS && D.session_pages > 1) {
        char s[40];
        ui_tiles_summary(s, sizeof s);
        snprintf(head, sizeof head, "Seite %d/%d · %s", D.bank, D.session_pages, s);
    } else {
        ui_tiles_summary(head, sizeof head);
    }
    ui_header(head, D.online ? C_SOFT : C_CORAL);
    for (int i = 0; i < 4; i++)
        ui_tile(i);
}

/* ---- focus ------------------------------------------------------------- */
static void ui_button(int x, int y, int w, int h, int primary, int down, const char *label, int icon) {
    unsigned fill = primary ? (down ? 0xFFC768u : C_AMBER) : (down ? C_RAISE2 : C_RAISE);
    unsigned fg = primary ? C_AMBER_INK : C_TEXT;
    panel(x, y, w, h, R_TILE, fill, primary ? fill : C_LINE);
    int lw = tw(label, 24) + (icon ? 22 : 0);
    int lx = x + (w - lw) / 2;
    if (icon == 1)
        icon_play(lx, y + (h - 14) / 2, 14, fg);
    if (icon == 2)
        icon_pause(lx, y + (h - 14) / 2, 14, fg);
    if (icon == 3)
        icon_check(lx - 2, y + (h - 14) / 2, fg);
    txt(lx + (icon ? 22 : 0), y + (h - 24) / 2, label, 24, fg);
}

static void ui_page_focus(void) {
    char t[8], line[48];
    int total = D.f_total > 0 ? D.f_total : 1;
    int left = D.f_left;
    int running = D.f_state == F_RUNNING, paused = D.f_state == F_PAUSED, done = D.f_state == F_DONE;
    if (D.f_state == F_READY)
        left = D.f_minutes * 60;
    ui_header(D.f_break ? "Kurze Pause" : "Fokusblock", C_SOFT);

    snprintf(line, sizeof line, "%s · %d min", D.f_break ? "Erholung" : "Fokus",
             D.f_state == F_READY ? D.f_minutes : total / 60);
    txt(M + 2, 42, line, 18, C_DIM);

    ui_mmss(t, sizeof t, done ? 0 : left);
    unsigned tc = done ? C_JADE : paused ? C_DIM : C_TEXT;
    txt_tab(M - 2, 60, t, 88, tc);

    /* state, unmistakable by colour, glyph and word */
    int sx = 300;
    if (running) {
        rounded(sx, 78, 12, 12, 6, C_AMBER);
        txt(sx + 22, 70, "läuft", 24, C_AMBER);
    } else if (paused) {
        icon_pause(sx, 75, 18, C_SOFT);
        txt(sx + 22, 70, "pausiert", 24, C_SOFT);
    } else if (done) {
        icon_check(sx, 76, C_JADE);
        txt(sx + 22, 70, "geschafft", 24, C_JADE);
    } else {
        txt(sx, 70, "bereit", 24, C_DIM);
    }
    if (running && D.f_end_known) {
        snprintf(line, sizeof line, "endet %s", D.f_end);
        txt(sx, 104, line, 18, C_DIM);
    } else if (paused) {
        txt(sx, 104, "Zeit steht", 18, C_DIM);
    } else if (done) {
        snprintf(line, sizeof line, "%d %s heute", D.f_blocks, D.f_blocks == 1 ? "Block" : "Blöcke");
        txt(sx, 104, line, 18, C_DIM);
    } else if (!D.online) {
        txt(sx, 104, "läuft auch ohne Mac", 18, C_DIM);
    }

    /* progress: a lit line, the head glows while running */
    int py = 160, pw = W - 2 * M;
    int doneW = D.f_state == F_READY ? 0 : done ? pw : (int)((long)(total - left) * pw / total);
    rounded(M, py, pw, 4, 2, C_LINE);
    if (doneW > 0)
        rounded(M, py, doneW < 4 ? 4 : doneW, 4, 2, done ? C_JADE : paused ? C_DIM : C_AMBER);
    if (running) {
        int hx = M + doneW;
        for (int k = -10; k <= 10; k++) {
            int a = (10 - (k < 0 ? -k : k)) * 14;
            blend(hx + k, py - 1, C_AMBER, (unsigned)a / 2);
            blend(hx + k, py + 4, C_AMBER, (unsigned)a / 2);
        }
        rounded(hx - 3, py - 2, 8, 8, 4, 0xFFE2A8u);
    }

    int by = 172, bh = 46, down0 = D.pressed == 20, down1 = D.pressed == 21;
    int bx1 = M + TILE_W + GAP;
    if (running || paused) {
        /* pause/resume is the wide, easy target; finishing sits apart, outlined, and needs a hold */
        int pw = FOCUS_SPLIT - M - GAP / 2, fx = FOCUS_SPLIT + GAP / 2, fw = W - M - fx;
        if (running)
            ui_button(M, by, pw, bh, 0, down0, "Pause", 2);
        else
            ui_button(M, by, pw, bh, 1, down0, "Weiter", 1);
        panel(fx, by, fw, bh, R_TILE, down1 ? C_RAISE : C_INK, down1 ? C_JADE : C_LINE2);
        if (D.f_hold > 0)
            rounded(fx + 1, by + 1, (fw - 2) * D.f_hold / 1000, bh - 2, R_TILE - 1, C_JADE_D);
        if (down1) {
            ui_center(fx, fw, by + 13, "weiter halten", 20, C_TEXT);
        } else {
            ui_center(fx, fw, by + 3, "Fertig", 20, C_TEXT);
            ui_center(fx, fw, by + 25, "1 s halten", 16, C_DIM);
        }
        return;
    }
    else if (done)
        ui_button(M, by, TILE_W, bh, 1, down0, D.f_break ? "Fokus" : "Neuer Block", 1);
    else
        ui_button(M, by, TILE_W, bh, 1, down0, "Start", 1);

    if (done && !D.f_break) {
        ui_button(bx1, by, TILE_W, bh, 0, down1, "Kurze Pause", 0);
    } else if (done) {
        ui_button(bx1, by, TILE_W, bh, 0, down1, "Fertig", 0);
    } else {
        char a[16];
        snprintf(a, sizeof a, "Dauer %d min", D.f_minutes);
        ui_button(bx1, by, TILE_W, bh, 0, down1, a, 0);
    }
}

/* ---- rest: status and the way into ambient ----------------------------- */
static void ui_stat(int x, int y, int w, const char *k, const char *v, unsigned vc) {
    panel(x, y, w, 58, R_TILE, C_RAISE, C_LINE);
    txt(x + 14, y + 6, k, 16, C_DIM);
    fit(x + 14, y + 28, v, tw(v, 24) <= w - 28 ? 24 : 18, vc, w - 28);
}
#include "ambient.inc"
static void ui_page_rest(void) {
    char v[24];
    ui_header("Ruhe & Zustand", C_SOFT);
    /* the middle card carries a title, so it gets the room */
    int w0 = 112, w2 = 128, w1 = W - 2 * M - 2 * GAP - w0 - w2;
    ui_stat(M, 44, w0, "Mac", D.online ? "online" : "offline", D.online ? C_JADE : C_CORAL);
    char last[48];
    if (D.last_at[0])
        snprintf(last, sizeof last, "%s  %s", D.last_at, D.last_title);
    else
        snprintf(last, sizeof last, "noch keiner");
    ui_stat(M + w0 + GAP, 44, w1, "Letzter Wechsel", last, D.last_at[0] ? C_TEXT : C_DIM);
    snprintf(v, sizeof v, "%d %s", D.f_blocks, D.f_blocks == 1 ? "Block" : "Blöcke");
    ui_stat(M + w0 + w1 + 2 * GAP, 44, w2, "Fokus heute", v, C_TEXT);

    int y = 112, h = 106, down = D.pressed == 30;
    panel(M, y, W - 2 * M, h, R_TILE, down ? C_RAISE2 : C_PANEL, down ? C_AMBER : C_LINE);
    /* live miniature of the light line */
    ambient_line_mini(M + 1, y + 1, 200, h - 2, D.ms);
    static const char *scenes[4] = {"Orbit", "Relief", "Aurora", "Lichtlinie"};
    txt(M + 222, y + 18, "Ruhebild starten", 24, C_TEXT);
    snprintf(v, sizeof v, "Szene: %s", scenes[D.scene & 3]);
    txt(M + 222, y + 50, v, 18, C_SOFT);
    fit(M + 222, y + 74, "Antippen weckt es nur auf", 16, C_DIM, W - 2 * M - 234);
}

/* Ambient: the scene fills the dark; only a quiet clock remains, or the focus time while a block runs. */
static void ambient_paint(void) {
    box(0, 0, W, H, 0x05070Du);
    if (D.scene == 3 || D.scene < 0 || D.scene > 3)
        ambient_line(D.ms);
    else
        ambient_scene(D.scene, D.ms / 100);
    if (ui_focus_active()) {
        char t[8];
        ui_mmss(t, sizeof t, D.f_left);
        unsigned c = D.f_state == F_RUNNING ? 0xC99236u : 0x6B7389u;
        int w = tab_width(t, 40);
        txt_tab(W - 24 - w, H - 64, t, 40, c);
        txt(W - 24 - tw(D.f_state == F_RUNNING ? "Fokus" : "pausiert", 16), H - 84,
            D.f_state == F_RUNNING ? "Fokus" : "pausiert", 16, 0x59627Au);
    } else {
        int w = tab_width(D.clock, 24);
        txt_tab(W - 22 - w, H - 44, D.clock, 24, D.online ? 0x6B7389u : 0x4A5066u);
    }
    if (!D.online)
        rounded(22, H - 34, 6, 6, 3, 0x7A3A32u);
}

/* ---- entry ------------------------------------------------------------- */
static void paint_page(int page) {
    if (page == PAGE_AMBIENT) {
        ambient_paint();
        return;
    }
    box(0, 0, W, H, C_INK);
    if (page == PAGE_FOCUS)
        ui_page_focus();
    else if (page == PAGE_REST)
        ui_page_rest();
    else
        ui_page_tiles();
    ui_nav();
}

/* Transitions dissolve through ink: 360 ms out, 360 ms in; wake is a quick 220 ms rise. */
static void paint(void) {
    uint32_t t = D.ms - D.trans_start;
    if (D.trans == 1 && ui_motion() && t < 720) {
        if (t < 360) {
            paint_page(D.trans_from);
            fade_frame(C_INK, t * 256 / 360);
        } else {
            paint_page(PAGE_AMBIENT);
            fade_frame(0x05070Du, (720 - t) * 256 / 360);
        }
        return;
    }
    if (D.trans == 2 && ui_motion() && t < 220) {
        paint_page(D.page);
        fade_frame(0x05070Du, (220 - t) * 256 / 220);
        return;
    }
    D.trans = 0;
    paint_page(D.page);
}
