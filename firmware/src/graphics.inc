/* Draw in desk coordinates. The scan-out buffer is physically rotated by 180 degrees. */
#include "font.inc"
typedef struct {
    const unsigned *off;
    const unsigned char *adv, *mask;
    int size;
} Face;
static const Face faces[] = {{off12, adv12, mask12, 12},
                             {off16, adv16, mask16, 16},
                             {off24, adv24, mask24, 24},
                             {off40, adv40, mask40, 40}};
static const Face *face(int h) { return &faces[h == 40 ? 3 : h == 24 ? 2 : h == 16 ? 1 : 0]; }
static unsigned next_glyph(const char **s) {
    unsigned char c = (unsigned char)*(*s)++;
    if (c >= 32 && c < 127)
        return c - 32;
    if (c == 0xc3 && **s) {
        static const unsigned char tails[] = {0x84, 0x96, 0x9c, 0xa4, 0xb6, 0xbc, 0x9f};
        unsigned char tail = (unsigned char)**s;
        if ((tail & 0xc0) == 0x80)
            (*s)++;
        for (unsigned i = 0; i < sizeof tails; i++)
            if (tails[i] == tail)
                return 95 + i;
    }
    return '?' - 32;
}
static int tw(const char *s, int h) {
    int w = 0;
    while (*s)
        w += face(h)->adv[next_glyph(&s)];
    return w;
}
static void dot(int x, int y, unsigned c) {
    if ((unsigned)x < W && (unsigned)y < H)
        surface[(H - 1 - y) * W + W - 1 - x] = 0xff000000 | c;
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
static void txt(int x, int y, const char *s, int h, unsigned color) {
    const Face *f = face(h);
    while (*s) {
        unsigned g = next_glyph(&s);
        int w = f->adv[g];
        const unsigned char *a = f->mask + f->off[g];
        for (int j = 0; j < f->size; j++)
            for (int i = 0; i < w; i++) {
                int alpha = *a++;
                if (!alpha || (unsigned)(x + i) >= W || (unsigned)(y + j) >= H)
                    continue;
                uint32_t *p = surface + (H - 1 - y - j) * W + W - 1 - x - i;
                if (alpha == 255) {
                    *p = color | 0xff000000;
                    continue;
                }
                unsigned old = *p, inv = 256 - alpha;
                unsigned rb = (((old & 0xff00ff) * inv + (color & 0xff00ff) * alpha) >> 8) & 0xff00ff;
                unsigned green = (((old & 0xff00) * inv + (color & 0xff00) * alpha) >> 8) & 0xff00;
                *p = 0xff000000 | rb | green;
            }
        x += w;
    }
}
static void fit(int x, int y, const char *s, int h, unsigned c, int width) {
    if (tw(s, h) <= width) {
        txt(x, y, s, h, c);
        return;
    }
    char out[80];
    int n = 0, w = tw("..", h);
    while (*s && n < 75) {
        const char *start = s;
        int a = face(h)->adv[next_glyph(&s)];
        if (w + a > width)
            break;
        w += a;
        while (start < s)
            out[n++] = *start++;
    }
    strcpy(out + n, "..");
    txt(x, y, out, h, c);
}
/* Symmetric scanline corners keep the compact screen close to the Mac controls. */
static void rounded(int x, int y, int w, int h, int r, unsigned fill) {
    for (int j = 0; j < h; j++) {
        int edge = j < h / 2 ? j : h - 1 - j, cut = 0;
        if (edge < r) {
            int dy = r - 1 - edge;
            while (cut < r && (r - 1 - cut) * (r - 1 - cut) + dy * dy > r * r)
                cut++;
        }
        box(x + cut, y + j, w - 2 * cut, 1, fill);
    }
}
static void panel(int x, int y, int w, int h, int r, unsigned fill, unsigned stroke) {
    rounded(x, y, w, h, r, stroke);
    rounded(x + 1, y + 1, w - 2, h - 2, r - 1, fill);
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
