/* App icons on the tiles: ICON_PX square, premultiplied RGBA as AppKit draws it. The host sends each icon
   once in base64 chunks (I lines, see PROTOCOL.md); a few slots keep them, the least recently drawn
   one is replaced first. Included by visual.inc; the Mac preview fills the slots with icon_load. */
#define ICON_BYTES (ICON_PX * ICON_PX * 4)
#define ICON_CHUNK 72 /* bytes per I line, 96 base64 characters */
#define ICON_CHUNKS ((ICON_BYTES + ICON_CHUNK - 1) / ICON_CHUNK)
#define ICON_SLOTS 12
#define ICON_FULL ((ICON_CHUNKS < 64 ? (1ull << ICON_CHUNKS) : 0ull) - 1ull)

typedef struct {
    char key[9];
    uint64_t got; /* one bit per chunk received */
    uint32_t used;
    uint8_t px[ICON_BYTES];
} IconSlot;
static IconSlot icon_slots[ICON_SLOTS];
static uint32_t icon_clock;

static int icon_key_ok(const char *k) {
    int n = 0;
    for (; k[n]; n++)
        if (!((k[n] >= '0' && k[n] <= '9') || (k[n] >= 'a' && k[n] <= 'f')))
            return 0;
    return n == 8;
}
static IconSlot *icon_slot(const char *key, int make) {
    IconSlot *old = &icon_slots[0];
    for (int i = 0; i < ICON_SLOTS; i++) {
        if (!strcmp(icon_slots[i].key, key))
            return &icon_slots[i];
        if (icon_slots[i].used < old->used)
            old = &icon_slots[i];
    }
    if (!make)
        return 0;
    memcpy(old->key, key, 9);
    old->got = 0;
    old->used = ++icon_clock;
    return old;
}
static int icon_ready(const char *key) {
    IconSlot *s = key[0] ? icon_slot(key, 0) : 0;
    return s && s->got == ICON_FULL;
}
static int b64_value(char c) {
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}
/* One I line: chunk n of the icon, base64. Returns 1 when it was stored. */
static int icon_chunk(const char *key, int n, const char *b64) {
    if (!icon_key_ok(key) || n < 0 || n >= ICON_CHUNKS)
        return 0;
    uint8_t buf[ICON_CHUNK];
    int len = 0, acc = 0, bits = 0;
    for (const char *c = b64; *c && *c != '='; c++) {
        int v = b64_value(*c);
        if (v < 0)
            return 0;
        acc = acc << 6 | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (len == ICON_CHUNK)
                return 0;
            buf[len++] = (uint8_t)(acc >> bits);
        }
    }
    int want = n == ICON_CHUNKS - 1 ? ICON_BYTES - n * ICON_CHUNK : ICON_CHUNK;
    if (len != want)
        return 0;
    IconSlot *s = icon_slot(key, 1);
    memcpy(s->px + n * ICON_CHUNK, buf, (size_t)len);
    s->got |= 1ull << n;
    return 1;
}
static void icon_load(const char *key, const uint8_t *rgba) {
    if (!icon_key_ok(key))
        return;
    IconSlot *s = icon_slot(key, 1);
    memcpy(s->px, rgba, ICON_BYTES);
    s->got = ICON_FULL;
}
/* Draws the icon with its top left at x, y; dim draws it grey and half faded. Returns 0 when it is not here. */
static int icon_draw(int x, int y, const char *key, int dim) {
    IconSlot *s = key[0] ? icon_slot(key, 0) : 0;
    if (!s || s->got != ICON_FULL)
        return 0;
    s->used = ++icon_clock;
    const uint8_t *p = s->px;
    for (int j = 0; j < ICON_PX; j++)
        for (int i = 0; i < ICON_PX; i++, p += 4) {
            unsigned r = p[0], g = p[1], b = p[2], a = p[3];
            if (!a)
                continue;
            if (dim) {
                unsigned l = (r * 77 + g * 150 + b * 29) >> 8;
                r = g = b = l / 2;
                a /= 2;
            }
            int px = x + i, py = y + j;
            if ((unsigned)px >= W || (unsigned)py >= H)
                continue;
            uint32_t *d = surface + (H - 1 - py) * W + W - 1 - px;
            unsigned k = 255 - a, o = *d;
            unsigned dr = (o >> 16 & 255) * k / 255 + r, dg = (o >> 8 & 255) * k / 255 + g, db = (o & 255) * k / 255 + b;
            *d = 0xff000000u | (dr > 255 ? 255 : dr) << 16 | (dg > 255 ? 255 : dg) << 8 | (db > 255 ? 255 : db);
        }
    return 1;
}
