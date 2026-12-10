/* ---- palette ---------------------------------------------------------- */
#define C_BG 0x0E1423u
#define C_PANEL 0x141C30u
#define C_PANEL2 0x1A243Cu
#define C_LINE 0x2E3A55u
#define C_LINE2 0x2A3550u
#define C_TEXT 0xECEFF4u
#define C_SOFT 0xB4BCCDu
#define C_DIM 0x99A6BDu
#define C_FAINT 0x3E4860u
#define C_AMBER 0xFFB842u
#define C_AMBERDK 0x15110Au
#define C_GREEN 0x66D18Fu
#define C_BLUE 0x5E8FEEu
#define C_RED 0xE8604Fu

static int ui_streq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void ui_frame(int x, int y, int w, int h, unsigned c) {
    ln(x, y, x + w - 1, y, c);
    ln(x, y + h - 1, x + w - 1, y + h - 1, c);
    ln(x, y, x, y + h - 1, c);
    ln(x + w - 1, y, x + w - 1, y + h - 1, c);
}

/* triangle wave 0..1000, integer only */
static int ui_tri(unsigned t, unsigned period) {
    unsigned p, h;
    if (period < 2)
        return 0;
    p = t % period;
    h = period / 2;
    return p < h ? (int)(p * 1000u / h) : (int)((period - p) * 1000u / h);
}

static void ui_center(int x, int w, int y, const char *s, int size, unsigned c) {
    int t = tw(s, size);
    if (t > w - 8) {
        fit(x + 4, y, s, size, c, w - 8);
        return;
    }
    txt(x + (w - t) / 2, y, s, size, c);
}

static unsigned ui_state_col(const char *s) {
    if (ui_streq(s, "WAIT"))
        return C_AMBER;
    if (ui_streq(s, "WORK"))
        return C_BLUE;
    if (ui_streq(s, "DONE"))
        return C_GREEN;
    if (ui_streq(s, "ACTION"))
        return 0x7BC6C9u;
    return C_DIM;
}

static const char *ui_state_name(const char *s) {
    if (ui_streq(s, "WAIT"))
        return "WARTET";
    if (ui_streq(s, "WORK"))
        return "ARBEITET";
    if (ui_streq(s, "DONE"))
        return "FERTIG";
    if (ui_streq(s, "ACTION"))
        return "AKTION";
    if (ui_streq(s, "OFF"))
        return "OFFLINE";
    if (ui_streq(s, "EMPTY"))
        return "LEER";
    return "BEREIT";
}

static int ui_total(void) {
    int t = (int)timer_minutes * 60;
    return t > 0 ? t : 1500;
}

static int ui_left(void) {
    int l = (int)timer_left, t = ui_total();
    if (l < 0)
        l = 0;
    if (l > t)
        l = t;
    return l;
}

/* ---- chrome ----------------------------------------------------------- */
static void ui_header(const char *title, const char *kicker) {
    int cw, cx, sx, tx;
    const char *net = online ? "online" : "offline";
    unsigned nc = online ? C_GREEN : C_RED;

    txt(10, 12, title, 16, C_TEXT);
    tx = 10 + tw(title, 16) + 10;

    cw = tw(clock_text, 24);
    cx = 469 - cw;
    txt(cx, 7, clock_text, 24, C_TEXT);

    sx = cx - 14 - tw(net, 12);
    txt(sx, 16, net, 12, online ? C_DIM : C_RED);
    box(sx - 10, 20, 6, 6, nc);

    if (kicker && sx - 24 - tx > 20)
        fit(tx, 16, kicker, 12, C_DIM, sx - 24 - tx);

    ln(10, 40, 469, 40, C_LINE);
}

static void ui_tabs(void) {
    static const char *names[3] = {"ATELIER", "FOKUS", "SYSTEM"};
    int i;
    box(0, 221, 480, 51, 0x070A11u);
    ln(0, 221, 479, 221, C_LINE);
    for (i = 0; i < 3; i++) {
        int x = i * 160;
        int act = ((int)page == i);
        if (act) {
            panel(x + 5, 226, 150, 40, 9, 0x302A23u, C_AMBER);
        }
        if (i > 0)
            ln(x, 233, x, 259, C_LINE);
        ui_center(x, 160, 238, names[i], 16, act ? C_TEXT : C_DIM);
    }
}

static void ui_button(int x, int y, int w, int h, int primary, const char *title, const char *sub) {
    unsigned bg = primary ? C_AMBER : C_PANEL2;
    unsigned fg = primary ? C_AMBERDK : C_TEXT;
    unsigned sc = primary ? 0x5A4318u : C_DIM;
    panel(x, y, w, h, 10, bg, primary ? C_AMBER : C_LINE);
    ui_center(x, w, y + 13, title, 24, fg);
    ui_center(x, w, y + 44, sub, 12, sc);
}

/* ---- page 0: workstation ---------------------------------------------- */
static void ui_tile(int i) {
    int col = i % 2, row = i / 2;
    int x = 10 + 235 * col, y = 47 + 87 * row, w = 225, h = 81;
    const char *st = online ? cards[i].state : "OFF";
    const char *nm = ui_state_name(st);
    unsigned sc = ui_state_col(st);
    int sel = ((int)selected == i);
    int act = ui_streq(st, "ACTION");
    int cw = tw(nm, 12);
    int lx = x + 16;

    panel(x, y, w, h, 10, sel ? 0x302A23u : C_PANEL2, sel ? C_AMBER : C_LINE);

    rounded(x + 6, y + 14, 3, h - 28, 2, sc);

    /* state marker top right */
    if (ui_streq(st, "WAIT"))
        ui_frame(x + w - cw - 28, y + 11, 12, 12, sc);
    else if (act) {
        ln(x + w - cw - 25, y + 12, x + w - cw - 19, y + 17, sc);
        ln(x + w - cw - 19, y + 17, x + w - cw - 25, y + 22, sc);
    } else
        box(x + w - cw - 24, y + 15, 6, 6, sc);
    txt(x + w - cw - 12, y + 11, nm, 12, sc);

    /* label */
    if (cards[i].label[0])
        fit(lx, y + 9, cards[i].label, 16, C_TEXT, w - 16 - cw - 40);
    else
        txt(lx, y + 9, "unbelegt", 16, C_FAINT);

    /* activity hairline */
    ln(lx, y + 45, x + w - 14, y + 45, C_LINE2);
    if (ui_streq(st, "WORK")) {
        int span = w - 30 - 36;
        int p = (int)(anim % 40u) * span / 40;
        box(lx + p, y + 44, 36, 2, C_BLUE);
    } else if (ui_streq(st, "DONE")) {
        ln(lx, y + 45, x + w - 14, y + 45, 0x24503Cu);
    } else if (ui_streq(st, "WAIT")) {
        int k;
        for (k = 0; k < 3; k++)
            box(lx + k * 8, y + 43, 4, 4, ((int)(anim / 4u) % 3 == k) ? C_AMBER : 0x4A3A1Cu);
    } else if (act) {
        ln(lx, y + 45, x + w - 14, y + 45, 0x34585Au);
    }

    /* detail */
    if (!online)
        txt(lx, y + 56, "Mac verbinden", 12, C_DIM);
    else if (cards[i].detail[0])
        fit(lx, y + 56, cards[i].detail, 12, C_SOFT, w - 30);
    else
        txt(lx, y + 56, "-", 12, C_FAINT);
}

static void ui_page_workstation(void) {
    char k[40];
    int i, need = 0, busy = 0;
    for (i = 0; i < 4; i++) {
        if (ui_streq(cards[i].state, "WAIT"))
            need++;
        if (ui_streq(cards[i].state, "WORK"))
            busy++;
    }
    if (need == 1)
        snprintf(k, sizeof k, "1 braucht dich");
    else if (need > 1)
        snprintf(k, sizeof k, "%d brauchen dich", need);
    else if (busy > 0)
        snprintf(k, sizeof k, "%d in Arbeit", busy);
    else
        snprintf(k, sizeof k, "alles ruhig");
    const char *titles[] = {"Atelier", "Codex", "Claude", "Aktionen"};
    if (!online)
        snprintf(k, sizeof k, "Mac verbinden");
    char header[64];
    snprintf(header, sizeof header, "%d/4  |  %s", bank + 1, k);
    ui_header(titles[bank], header);
    txt(258, 16, "Wechsel >", 12, C_SOFT);
    for (int j = 0; j < 4; j++)
        box(10 + 16 * j, 39, 12, 2, j == bank ? C_AMBER : C_LINE2);
    for (i = 0; i < 4; i++)
        ui_tile(i);
}

/* ---- page 1: focus ---------------------------------------------------- */
static void ui_page_focus(void) {
    char t[24], m[24];
    int total = ui_total(), left = ui_left();
    int partial = (left < total && left > 0);
    const char *status;
    unsigned stc;
    int done, fillw, n, k, sw;

    ui_header(break_mode ? "Pause" : "Fokus", "lokaler Timer");

    if (focus_done) {
        status = "geschafft";
        stc = C_GREEN;
    } else if (timer_running) {
        status = "läuft";
        stc = C_AMBER;
    } else if (partial) {
        status = "pausiert";
        stc = C_SOFT;
    } else {
        status = "bereit";
        stc = C_DIM;
    }

    snprintf(m, sizeof m, "SITZUNG %d MIN", (int)timer_minutes);
    txt(10, 50, m, 12, C_DIM);

    snprintf(t, sizeof t, "%02d:%02d", left / 60, left % 60);
    txt(10, 66, t, 40, focus_done ? C_GREEN : C_TEXT);

    sw = tw(status, 16);
    if (timer_running && ((anim / 5u) & 1u))
        box(469 - sw - 14, 84, 6, 6, stc);
    else if (timer_running)
        box(469 - sw - 14, 84, 6, 6, 0x5A4318u);
    txt(469 - sw, 79, status, 16, stc);

    /* progress track with 5-minute ticks */
    done = focus_done ? total : total - left;
    fillw = done * 460 / total;
    box(10, 120, 460, 4, C_LINE);
    if (fillw > 0)
        box(10, 120, fillw, 4, focus_done ? C_GREEN : C_AMBER);
    n = (int)timer_minutes / 5;
    for (k = 1; k < n; k++) {
        int x = 10 + k * 460 / n;
        ln(x, 128, x, 131, C_FAINT);
    }

    if (timer_running)
        ui_button(10, 145, 223, 67, 0, "PAUSE", "Timer anhalten");
    else if (partial && !focus_done)
        ui_button(10, 145, 223, 67, 1, "WEITER", "Sitzung fortsetzen");
    else
        ui_button(10, 145, 223, 67, 1, "START", "Fokus beginnen");

    if (focus_done && !break_mode) {
        ui_button(245, 145, 225, 67, 0, "5 MIN PAUSE", "Erholung starten");
    } else if (timer_running || partial || focus_done) {
        char s[28];
        snprintf(s, sizeof s, "zurück auf %d:00", (int)timer_minutes);
        ui_button(245, 145, 225, 67, 0, "RESET", timer_running ? "Zum Reset halten" : s);
    } else {
        char a[12], s[28];
        snprintf(a, sizeof a, "%d MIN", (int)timer_minutes);
        snprintf(s, sizeof s, "tippen: %d Minuten",
                 timer_minutes == preferred_minutes ? (preferred_minutes == 50 ? 25 : 50)
                                                    : preferred_minutes);
        ui_button(245, 145, 225, 67, 0, a, s);
    }
}

/* ---- page 2: system --------------------------------------------------- */
static void ui_stat(int x, int y, const char *k, const char *v, unsigned vc) {
    panel(x, y, 225, 44, 8, C_PANEL2, C_LINE);
    txt(x + 12, y + 5, k, 12, C_DIM);
    fit(x + 12, y + 18, v, 24, vc, 200);
}

static void ui_page_system(void) {
    char v[24];
    int left = ui_left();

    ui_header("System", "Zustand dieses Pults");

    ui_stat(10, 48, "VERBINDUNG", online ? "online" : "offline", online ? C_GREEN : C_RED);
    ui_stat(245, 48, "UHRZEIT", clock_text, C_TEXT);

    if (cpu_pct < 0) {
        ui_stat(10, 96, "MAC CPU", "unbekannt", C_DIM);
    } else {
        int p = (int)cpu_pct, bw;
        if (p > 100)
            p = 100;
        snprintf(v, sizeof v, "%d%%", p);
        ui_stat(10, 96, "MAC CPU", v, C_TEXT);
        box(100, 118, 122, 4, C_LINE);
        bw = p * 122 / 100;
        if (bw > 0)
            box(100, 118, bw, 4, p > 85 ? C_RED : C_BLUE);
    }

    if (focus_done)
        snprintf(v, sizeof v, "geschafft");
    else if (timer_running)
        snprintf(v, sizeof v, "%02d:%02d läuft", left / 60, left % 60);
    else if (left < ui_total() && left > 0)
        snprintf(v, sizeof v, "%02d:%02d pausiert", left / 60, left % 60);
    else
        snprintf(v, sizeof v, "bereit");
    ui_stat(245, 96, "FOKUS-TIMER", v, timer_running ? C_AMBER : (focus_done ? C_GREEN : C_SOFT));

    /* saver button */
    panel(10, 152, 460, 60, 10, C_PANEL2, C_LINE);
    txt(26, 162, "Bildschirmschoner starten", 16, C_TEXT);
    txt(26, 186, "Berühren weckt das Pult wieder", 12, C_DIM);
    {
        int k;
        for (k = 0; k < 5; k++) {
            int h = 6 + ui_tri(anim * 3u + (unsigned)k * 70u, 120) * 18 / 1000;
            box(420 + k * 8, 196 - h, 3, h, k == 2 ? C_AMBER : C_FAINT);
        }
    }
}

/* ---- page 3: screensaver ---------------------------------------------- */
#include "ambient.inc"
static void ui_page_saver(void) {
    ambient_scene(scene_id, anim);
    int x = 14 + (int)((anim / 320) % 3) * 3;
    int width = tw(clock_text, 24) + 22;
    panel(x, 14, width, 36, 9, C_PANEL, C_LINE);
    txt(x + 11, 20, clock_text, 24, C_TEXT);
}

/* ---- entry ------------------------------------------------------------ */
static void paint(void) {
    if ((int)page == 3) {
        ui_page_saver();
        return;
    }

    box(0, 0, 480, 272, C_BG);
    if ((int)page == 1)
        ui_page_focus();
    else if ((int)page == 2)
        ui_page_system();
    else
        ui_page_workstation();
    ui_tabs();
}
