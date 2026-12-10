/* Draw in desk coordinates. The scan-out buffer is physically rotated by 180 degrees. */
#include "font.inc"
typedef struct {
    const unsigned *off;
    const unsigned char *adv, *mask;
    int size;
} Face;
static const Face faces[] = {{off13, adv13, mask13, 13}, {off15, adv15, mask15, 15}, {off16, adv16, mask16, 16},
                             {off18, adv18, mask18, 18}, {off28, adv28, mask28, 28}, {off17, adv17, mask17, 17},
                             {off46, adv46, mask46, 46}, {off62, adv62, mask62, 62}, {off76, adv76, mask76, 76},
                             {off14, adv14, mask14, 14}, {off22, adv22, mask22, 22}, {off32, adv32, mask32, 32},
                             {off100, adv100, mask100, 100}, {off136, adv136, mask136, 136}};
/* Sizes 17, 22, 32, 46, 62, 76, 100 and 136 are the light numeral faces; they hold only "0123456789: %h". */
static int is_num(int h) { return h == 17 || h == 22 || h == 32 || h == 46 || h == 62 || h == 76 || h == 100 || h == 136; }
static const Face *face(int h) {
    for (unsigned i = 0; i < sizeof faces / sizeof faces[0]; i++)
        if (faces[i].size == h)
            return &faces[i];
    return &faces[1];
}
#define SHY 0xffffu /* soft hyphen: invisible unless a line breaks there */
/* UTF-8 to glyph index. Extras follow ASCII in the order of EXTRAS in tools/make_font.py. */
static unsigned next_glyph(const char **s) {
    unsigned char c = (unsigned char)*(*s)++;
    if (c >= 32 && c < 127)
        return c - 32;
    if (c == 0xc3 && **s) {
        static const unsigned char tails[] = {0x84, 0x96, 0x9c, 0xa4, 0xb6, 0xbc, 0x9f};
        unsigned char tail = (unsigned char)*(*s)++;
        for (unsigned i = 0; i < sizeof tails; i++)
            if (tails[i] == tail)
                return 95 + i;
        return '?' - 32;
    }
    if (c == 0xc2 && (unsigned char)**s == 0xad) {
        (*s)++;
        return SHY;
    }
    if (c == 0xc2 && (unsigned char)**s == 0xb7) {
        (*s)++;
        return 102; /* middle dot */
    }
    if (c == 0xe2 && (unsigned char)(*s)[0] == 0x80 && (*s)[1]) {
        unsigned char tail = (unsigned char)(*s)[1];
        *s += 2;
        return tail == 0xa6 ? 103 : tail == 0x93 ? 104 : tail == 0xba ? 105 : '?' - 32;
    }
    while ((((unsigned char)**s) & 0xc0) == 0x80)
        (*s)++;
    return '?' - 32;
}
static unsigned num_glyph(char c) {
    return c >= '0' && c <= '9' ? (unsigned)(c - '0') : c == ':' ? 10 : c == '%' ? 12 : c == 'h' ? 13 : 11;
}
static int adv_of(const Face *f, unsigned g) { return g == SHY ? 0 : f->adv[g]; }
static int tw(const char *s, int h) {
    int w = 0;
    if (is_num(h)) {
        while (*s)
            w += face(h)->adv[num_glyph(*s++)];
        return w;
    }
    while (*s)
        w += adv_of(face(h), next_glyph(&s));
    return w;
}
static void dot(int x, int y, unsigned c) {
    if ((unsigned)x < W && (unsigned)y < H)
        surface[(H - 1 - y) * W + W - 1 - x] = 0xff000000 | c;
}
static unsigned mix(unsigned old, unsigned color, unsigned alpha) {
    unsigned inv = 256 - alpha;
    unsigned rb = (((old & 0xff00ff) * inv + (color & 0xff00ff) * alpha) >> 8) & 0xff00ff;
    unsigned green = (((old & 0xff00) * inv + (color & 0xff00) * alpha) >> 8) & 0xff00;
    return rb | green;
}
static void blend(int x, int y, unsigned c, unsigned alpha) {
    if ((unsigned)x < W && (unsigned)y < H && alpha) {
        uint32_t *p = surface + (H - 1 - y) * W + W - 1 - x;
        *p = 0xff000000 | (alpha >= 255 ? c : mix(*p, c, alpha));
    }
}
static void box(int x, int y, int w, int h, unsigned c) {
    int right = x + w, bottom = y + h;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (right > W)
        right = W;
    if (bottom > H)
        bottom = H;
    if (right <= x || bottom <= y)
        return;
    for (int j = y; j < bottom; j++) {
        uint32_t *p = surface + (H - 1 - j) * W + W - right;
        for (int i = x; i < right; i++)
            *p++ = 0xff000000 | c;
    }
}
static void ln(int x, int y, int u, int v, unsigned c) {
    int dx = abs(u - x), sx = x < u ? 1 : -1, dy = -abs(v - y), sy = y < v ? 1 : -1, err = dx + dy;
    for (;;) {
        dot(x, y, c);
        if (x == u && y == v)
            break;
        int e = 2 * err;
        if (e >= dy) {
            err += dy;
            x += sx;
        }
        if (e <= dx) {
            err += dx;
            y += sy;
        }
    }
}
static void glyph(int x, int y, const Face *f, unsigned g, int w, unsigned color) {
    const unsigned char *a = f->mask + f->off[g];
    int pad = (f->size * 17 + 99) / 100; /* matches tools/make_font.py */
    y -= pad;
    for (int j = 0; j < f->size + pad; j++)
        for (int i = 0; i < w; i++) {
            int alpha = *a++;
            if (alpha)
                blend(x + i, y + j, color, (unsigned)alpha);
        }
}
static void txt(int x, int y, const char *s, int h, unsigned color) {
    const Face *f = face(h);
    while (*s) {
        unsigned g = is_num(h) ? num_glyph(*s++) : next_glyph(&s);
        if (g == SHY)
            continue;
        int w = f->adv[g];
        glyph(x, y, f, g, w, color);
        x += w;
    }
}
/* Tabular digits: every digit takes the width of '0' so a running clock does not jitter. */
static int tab_width(const char *s, int h) {
    const Face *f = face(h);
    int cell = f->adv[is_num(h) ? 0 : '0' - 32], w = 0;
    for (; *s; s++)
        w += (*s >= '0' && *s <= '9') ? cell : f->adv[is_num(h) ? num_glyph(*s) : (unsigned)(*s - 32)];
    return w;
}
static void txt_tab(int x, int y, const char *s, int h, unsigned color) {
    const Face *f = face(h);
    int cell = f->adv[is_num(h) ? 0 : '0' - 32];
    for (; *s; s++) {
        unsigned g = is_num(h) ? num_glyph(*s) : (unsigned)(*s - 32);
        int w = f->adv[g];
        if (*s >= '0' && *s <= '9') {
            glyph(x + (cell - w) / 2, y, f, g, w, color);
            x += cell;
        } else {
            glyph(x, y, f, g, w, color);
            x += w;
        }
    }
}
/* Fits text into width. When it is too long, keeps the head and the part from `keep` on,
   joined by an ellipsis, so similar titles stay distinguishable. keep < 0 cuts the tail. */
static void fit_keep(int x, int y, const char *s, int h, unsigned c, int width, int keep) {
    if (tw(s, h) <= width) {
        txt(x, y, s, h, c);
        return;
    }
    char out[96];
    const char *tail = "";
    int n = 0, len = (int)strlen(s);
    if (keep > 0 && keep < len) {
        tail = s + keep;
        while (tw(tail, h) > width * 3 / 5 && *tail) {
            const char *p = tail;
            next_glyph(&p);
            tail = p;
        }
    }
    int w = tw("…", h) + tw(tail, h);
    const char *p = s;
    while (*p && n < 80 && p < s + (keep > 0 ? keep : len)) {
        const char *start = p;
        int a = adv_of(face(h), next_glyph(&p));
        if (w + a > width)
            break;
        w += a;
        while (start < p)
            out[n++] = *start++;
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    snprintf(out + n, sizeof out - (size_t)n, "…%s", tail);
    txt(x, y, out, h, c);
}
static void fit(int x, int y, const char *s, int h, unsigned c, int width) { fit_keep(x, y, s, h, c, width, -1); }

/* Anti-aliased rounded rectangle; corners match the Mac app's continuous radii closely enough at 1x. */
static void rounded(int x, int y, int w, int h, int r, unsigned fill) {
    if (r < 1) {
        box(x, y, w, h, fill);
        return;
    }
    if (r > h / 2)
        r = h / 2;
    if (r > w / 2)
        r = w / 2;
    for (int j = 0; j < h; j++) {
        int edge = j < h / 2 ? j : h - 1 - j;
        if (edge >= r) {
            box(x, y + j, w, 1, fill);
            continue;
        }
        /* coverage of the corner pixel column, 16x supersampled along x */
        int dy2 = (2 * (r - edge) - 1) * (2 * (r - edge) - 1); /* (2*dy)^2 with pixel centers */
        int inner = r;
        for (int i = 0; i < r; i++) {
            int dx = 2 * (r - i) - 1;
            if (dx * dx + dy2 <= 4 * r * r) {
                inner = i;
                break;
            }
        }
        box(x + inner, y + j, w - 2 * inner, 1, fill);
        if (inner > 0) {
            int dx = 2 * (r - inner) + 1;
            int d2 = dx * dx + dy2, r2 = 4 * r * r;
            unsigned a = d2 <= r2 ? 255u : (unsigned)(255 - (d2 - r2) * 255 / (4 * r + 4));
            if ((int)a > 0) {
                blend(x + inner - 1, y + j, fill, a > 255 ? 255 : a);
                blend(x + w - inner, y + j, fill, a > 255 ? 255 : a);
            }
        }
    }
}
static void panel(int x, int y, int w, int h, int r, unsigned fill, unsigned stroke) {
    rounded(x, y, w, h, r, stroke);
    rounded(x + 1, y + 1, w - 2, h - 2, r - 1, fill);
}
/* Two-pixel ring for focus states, drawn as stroke-fill-stroke. */
static void ring(int x, int y, int w, int h, int r, unsigned stroke, unsigned fill) {
    rounded(x, y, w, h, r, stroke);
    rounded(x + 2, y + 2, w - 4, h - 4, r - 2, fill);
}

static int sin8(unsigned phase) {
    static const short lut[256] = {
        0,    6,    13,   19,   25,   31,   37,   44,   50,   56,   62,   68,   74,   80,   86,   92,
        98,   103,  109,  115,  120,  126,  131,  136,  142,  147,  152,  157,  162,  167,  171,  176,
        180,  185,  189,  193,  197,  201,  205,  208,  212,  215,  219,  222,  225,  228,  231,  233,
        236,  238,  240,  242,  244,  246,  247,  249,  250,  251,  252,  253,  254,  254,  255,  255,
        255,  255,  255,  254,  254,  253,  252,  251,  250,  249,  247,  246,  244,  242,  240,  238,
        236,  233,  231,  228,  225,  222,  219,  215,  212,  208,  205,  201,  197,  193,  189,  185,
        180,  176,  171,  167,  162,  157,  152,  147,  142,  136,  131,  126,  120,  115,  109,  103,
        98,   92,   86,   80,   74,   68,   62,   56,   50,   44,   37,   31,   25,   19,   13,   6,
        0,    -6,   -13,  -19,  -25,  -31,  -37,  -44,  -50,  -56,  -62,  -68,  -74,  -80,  -86,  -92,
        -98,  -103, -109, -115, -120, -126, -131, -136, -142, -147, -152, -157, -162, -167, -171, -176,
        -180, -185, -189, -193, -197, -201, -205, -208, -212, -215, -219, -222, -225, -228, -231, -233,
        -236, -238, -240, -242, -244, -246, -247, -249, -250, -251, -252, -253, -254, -254, -255, -255,
        -255, -255, -255, -254, -254, -253, -252, -251, -250, -249, -247, -246, -244, -242, -240, -238,
        -236, -233, -231, -228, -225, -222, -219, -215, -212, -208, -205, -201, -197, -193, -189, -185,
        -180, -176, -171, -167, -162, -157, -152, -147, -142, -136, -131, -126, -120, -115, -109, -103,
        -98,  -92,  -86,  -80,  -74,  -68,  -62,  -56,  -50,  -44,  -37,  -31,  -25,  -19,  -13,  -6};
    return lut[phase & 255];
}
/* Fades the whole frame toward `to` by level/256, for page transitions. */
static void fade_frame(unsigned to, unsigned level) {
    if (!level)
        return;
    if (level >= 256) {
        box(0, 0, W, H, to);
        return;
    }
    for (int i = 0; i < W * H; i++)
        surface[i] = 0xff000000 | mix(surface[i], to, level);
}
