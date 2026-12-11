/* Disco Desk interface: state words, touch ids and text helpers shared by the Braun look (braun.inc),
   plus the entry points the firmware and the Mac preview call. Reads only the Deck state D. */

#include "icons.inc"

/* touch ids */
#define ID_DOT 10      /* 10..14 */
#define ID_PAUSE 20    /* pause or resume */
#define ID_FINISH 21   /* hold to finish */
#define ID_NEXT 22     /* next block from the break */
#define ID_ENDBREAK 23
#define ID_LENGTH 40   /* 40..43 */
#define ID_WAITING 50  /* 50..51, a waiting session shown in the break */
#define ID_MEDIA 60    /* 60 previous, 61 play or pause, 62 next, 63 show Spotify */

static const int lengths[4] = {15, 25, 50, 90};

static int ui_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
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
/* The music page is in the row only while Spotify on the Mac has a track loaded. */
static int ui_page_shown(int p) { return p != PAGE_MUSIC || (D.online && (D.m_state == M_PLAY || D.m_state == M_PAUSE)); }
static int ui_toast_live(void) { return D.toast[0] && (int32_t)(D.toast_until - D.ms) > 0; }
static void ui_mmss(char *out, int n, int seconds) {
    if (seconds < 0)
        seconds = 0;
    if (seconds >= 6000)
        snprintf(out, (size_t)n, "%d h %02d", seconds / 3600, seconds / 60 % 60);
    else
        snprintf(out, (size_t)n, "%d:%02d", seconds / 60, seconds % 60);
}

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

/* ---- text -------------------------------------------------------------- */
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

static int ui_waiting(void) {
    int n = 0;
    for (int i = 0; i < 4; i++)
        n += ui_eq(D.tiles[i].state, "WAIT");
    return n;
}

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
static int ui_today(void) {
    int s = D.f_today;
    if (ui_focus_active() && !D.f_break)
        s += D.f_total - D.f_left;
    return s;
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

#include "braun.inc"
static int ui_hit(int x, int y) { return braun_hit(x, y); }
static void paint_page(int page) { braun_paint_page(page); }

/* Transitions dissolve through the ground: 360 ms out, 360 ms in; wake is a quick 220 ms rise. */
static void paint(void) {
    uint32_t t = D.ms - D.trans_start;
    unsigned ground = b_pals[D.night ? 1 : 0].bg;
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
