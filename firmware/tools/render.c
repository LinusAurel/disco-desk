/* Renders deck screens with the firmware's own drawing code, 1:1 as seen on the mounted board.
   cc -O2 -I../src render.c -o render && ./render out_dir
   Nachtglas screens keep their plain names; Braun screens are named braun-day-* and braun-night-*. */
#include "deck.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 480
#define H 272
static uint32_t frame[W * H];
static uint32_t *surface = frame;
static Deck D;
static int look_theme, look_night; /* applied by base() */
#include "graphics.inc"
#include "visual.inc"

/* App icons: DECK_ICONS/<app>.rgba (ICON_PX square, premultiplied RGBA, as host/deck.py makes them) when
   that folder is given, otherwise a plain rounded square in a colour of the name. */
static void app_icon(const char *app, char *key) {
    unsigned h = 2166136261u;
    for (const char *c = app; *c; c++)
        h = (h ^ (unsigned char)*c) * 16777619u;
    snprintf(key, 9, "%08x", h);
    if (icon_ready(key))
        return;
    static uint8_t px[ICON_BYTES];
    char path[512];
    const char *dir = getenv("DECK_ICONS");
    FILE *f = 0;
    if (dir) {
        snprintf(path, sizeof path, "%s/%s.rgba", dir, app);
        f = fopen(path, "rb");
    }
    if (f && fread(px, 1, sizeof px, f) == sizeof px) {
        fclose(f);
    } else {
        if (f)
            fclose(f);
        unsigned c = 0x404040u + (h & 0x7F7F7Fu);
        for (int j = 0; j < ICON_PX; j++)
            for (int i = 0; i < ICON_PX; i++) {
                int dx = i < 8 ? 8 - i : i > ICON_PX - 9 ? i - (ICON_PX - 9) : 0;
                int dy = j < 8 ? 8 - j : j > ICON_PX - 9 ? j - (ICON_PX - 9) : 0;
                int in = i >= 2 && j >= 2 && i < ICON_PX - 2 && j < ICON_PX - 2 && dx * dx + dy * dy <= 36;
                uint8_t *p = px + (j * ICON_PX + i) * 4;
                p[0] = in ? c >> 16 & 255 : 0, p[1] = in ? c >> 8 & 255 : 0, p[2] = in ? c & 255 : 0, p[3] = in ? 255 : 0;
            }
    }
    icon_load(key, px);
}
static void tile(int i, const char *title, const char *meta, const char *state, int hue, int keep, const char *app) {
    Tile *t = &D.tiles[i];
    memset(t->icon, 0, sizeof t->icon);
    if (app[0])
        app_icon(app, t->icon);
    snprintf(t->title, sizeof t->title, "%s", title);
    snprintf(t->meta, sizeof t->meta, "%s", meta);
    snprintf(t->state, sizeof t->state, "%s", state);
    t->hue = (uint8_t)hue;
    t->keep = (uint8_t)keep;
    t->token = (uint32_t)(i + 1);
}
/* Album cover: DECK_COVER (M_COVER square RGB565, as host/spotify.py makes it) when set, otherwise a
   drawn stand-in: night sky, a low sun, two ridges and an orange horizon. */
static uint16_t cover_px[M_COVER * M_COVER];
static uint16_t rgb565(unsigned c) { return (uint16_t)((c >> 19 & 31) << 11 | (c >> 10 & 63) << 5 | (c >> 3 & 31)); }
static void load_cover(void) {
    const char *path = getenv("DECK_COVER");
    FILE *f = path ? fopen(path, "rb") : 0;
    if (f && fread(cover_px, 1, sizeof cover_px, f) == sizeof cover_px) {
        fclose(f);
        return;
    }
    if (f)
        fclose(f);
    for (int y = 0; y < M_COVER; y++)
        for (int x = 0; x < M_COVER; x++) {
            int dx = x - 136, dy = y - 68;
            unsigned c = y < 116 ? 0x1F3A5Fu : 0x0F1E33u;
            if (dx * dx + dy * dy < 44 * 44)
                c = 0xE9B53Au;
            int ridge = x < 60 ? 140 - x * 36 / 60 : x < 110 ? 104 + (x - 60) * 28 / 50 : x < 160 ? 132 - (x - 110) * 36 / 50 : 96 + (x - 160) * 24 / 40;
            if (y > ridge)
                c = 0x2C5C8Au;
            if (y >= 166 && y < 170)
                c = 0xE8692Cu;
            if (y >= 170)
                c = 0x0F1E33u;
            cover_px[y * M_COVER + x] = rgb565(c);
        }
}
static void music(int state, int cover) {
    D.page = PAGE_MUSIC;
    D.m_state = state;
    D.m_dur = 188000;
    D.m_pos = 161000;
    D.m_at = D.ms;
    D.m_art = cover ? 1 : 0;
    snprintf(D.m_title, sizeof D.m_title, "Lichtlinie über der Stadt");
    snprintf(D.m_artist, sizeof D.m_artist, "Kassel Kollektiv");
    snprintf(D.m_album, sizeof D.m_album, "Nachtglas");
    if (cover)
        music_cover(cover_px, 1);
}
static void base(void) {
    memset(&D, 0, sizeof D);
    D.online = 1;
    D.pressed = -1;
    D.scene = 3;
    D.theme = look_theme;
    D.night = look_night;
    D.ms = 100000;
    D.f_minutes = 25;
    D.f_blocks = 2;
    strcpy(D.clock, "09:41");
    strcpy(D.date, "Donnerstag, 10. Dezember");
    tile(0, "Master-Prompt für Codex", "platform", "WAIT", 2, 0, "claude");
    tile(1, "Pro\u00adduk\u00adtent\u00adschei\u00addun\u00adgen offen", "platform", "WAIT", 1, 0, "codex");
    tile(2, "Bambu Studio", "keil-v3-petg", "WORK", 255, 0, "bambu");
    tile(3, "Fokus-Playlist", "Kurzbefehl", "IDLE", 255, 0, "shortcuts");
}
static void save(const char *dir, const char *name) {
    D.trans = 0;
    paint_page(D.page);
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    /* undo the 180 degree mount rotation so the image reads as the user sees it */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t c = frame[(H - 1 - y) * W + W - 1 - x];
            unsigned char px[3] = {(unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c};
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}
static void braun(const char *dir, int night) {
    char n[64];
    const char *p = night ? "braun-night" : "braun-day";
#define SAVE(name) (snprintf(n, sizeof n, "%s-%s", p, name), save(dir, n))
    look_theme = THEME_BRAUN;
    look_night = night;
    base();
    SAVE("01-start");
    base();
    D.pressed = 0;
    D.fb[1] = (Feedback){2, D.ms - 300, FB_PENDING, "", ""};
    D.fb[2] = (Feedback){3, D.ms - 300, FB_OK, "vorne", ""};
    tile(3, "Muse", "App", "OFF", 255, 0, "muse");
    D.fb[3] = (Feedback){4, D.ms - 300, FB_ERR, "Mac gesperrt", "erst entsperren"};
    SAVE("02-feedback");
    base();
    tile(0, "Disco Desk v3", "disco-desk", "ENDED", 2, 0, "claude");
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, "bambu");
    tile(2, "Notizen", "App", "OFF", 255, 0, "notes");
    tile(3, "", "", "EMPTY", 255, 0, "");
    D.pressed = 3;
    strcpy(D.toast, "Am Mac im Deck-Editor belegen");
    D.toast_until = D.ms + 4000;
    SAVE("03-states-empty-toast");
    base();
    D.online = 0;
    D.fb[1] = (Feedback){2, D.ms - 300, FB_OFFLINE, "Mac getrennt", ""};
    SAVE("04-offline");
    base();
    D.page = PAGE_SESSIONS;
    D.bank = 1;
    D.session_pages = 6;
    tile(0, "Disco Desk v3", "disco-desk", "WORK", 2, 0, "claude");
    tile(1, "Codex-Kontingent verbrauchen", "platform", "IDLE", 5, 0, "claude");
    tile(2, "Disco Desk Druckbild geprüft", "disco-desk", "DONE", 1, 0, "claude");
    tile(3, "Marino: neue Rechnungen", "platform", "WAIT", 5, 0, "codex");
    SAVE("05-sessions");
    base();
    D.page = PAGE_FOCUS;
    D.f_today = 4200;
    SAVE("06-focus-choose");
    D.pressed = ID_LENGTH + 2;
    SAVE("07-focus-choose-pressed");
    base();
    D.page = PAGE_FOCUS;
    D.f_state = F_RUNNING;
    D.f_total = 1500;
    D.f_left = 1092;
    D.f_today = 4200;
    D.f_end_known = 1;
    strcpy(D.f_end, "10:05");
    SAVE("08-focus-running");
    D.pressed = ID_FINISH;
    D.f_hold = 600;
    SAVE("09-focus-hold");
    D.pressed = -1;
    D.f_hold = 0;
    D.f_state = F_PAUSED;
    SAVE("10-focus-paused");
    D.f_state = F_RUNNING;
    D.f_minutes = 90;
    D.f_total = 5400;
    D.f_left = 3100;
    tile(0, "disco-desk", "Produktarbeit", "IDLE", 0, 0, "claude");
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, "bambu");
    SAVE("11-focus-running-90");
    base();
    D.page = PAGE_FOCUS;
    D.f_state = F_RUNNING;
    D.f_break = 1;
    D.f_total = 300;
    D.f_left = 288;
    D.f_last = 25;
    D.f_blocks = 0;
    tile(1, "Marino: neue Rechnungen", "platform", "WAIT", 5, 0, "codex");
    SAVE("12-break");
    tile(0, "disco-desk", "Produktarbeit", "IDLE", 0, 0, "claude");
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, "bambu");
    D.f_blocks = 2;
    D.pressed = ID_NEXT;
    SAVE("13-break-quiet");
    base();
    D.page = PAGE_AMBIENT;
    D.f_today = 4200;
    b_minute_at = D.ms - 23000;
    SAVE("14-clock-hands");
    D.face = 1;
    SAVE("15-clock-digits");
    D.f_state = F_RUNNING;
    D.f_total = 1500;
    D.f_left = 1092;
    SAVE("17-clock-digits-focus");
    D.face = 0;
    SAVE("16-clock-hands-focus");
    D.f_state = F_READY;
    D.online = 0;
    SAVE("18-clock-hands-offline");
    D.face = 1;
    SAVE("19-clock-digits-offline");
    base();
    music(M_PLAY, 1);
    SAVE("20-music-playing");
    D.pressed = ID_MEDIA + 1;
    SAVE("21-music-pressed");
    base();
    music(M_PAUSE, 1);
    SAVE("22-music-paused");
    base();
    music(M_PLAY, 0);
    snprintf(D.m_title, sizeof D.m_title, "VOGUE (feat. Tame Impala & FKA Twigs) Extended Club Version");
    D.m_dur = 612000;
    SAVE("23-music-no-cover-long");
    base();
    music(M_OFF, 0);
    SAVE("24-music-closed");
    D.online = 0;
    SAVE("25-music-offline");
#undef SAVE
    look_theme = THEME_GLASS;
    look_night = 0;
}
int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    load_cover();
    braun(dir, 0);
    braun(dir, 1);
    base();
    music(M_PLAY, 1);
    save(dir, "19-music");
    base();
    save(dir, "01-start");
    base();
    D.pressed = 0;
    save(dir, "02-start-pressed");
    base();
    D.fb[0] = (Feedback){1, D.ms - 300, FB_PENDING, "", ""};
    save(dir, "03-start-pending");
    base();
    D.fb[0] = (Feedback){1, D.ms - 300, FB_OK, "vorne", ""};
    save(dir, "04-start-ok");
    base();
    D.fb[0] = (Feedback){1, D.ms - 300, FB_ERR, "Sitzung beendet", ""};
    strcpy(D.toast, "Tippen setzt sie in Terminal fort");
    D.toast_until = D.ms + 4000;
    save(dir, "05-start-ended");
    base();
    D.online = 0;
    strcpy(D.clock, "09:41");
    D.fb[1] = (Feedback){2, D.ms - 300, FB_OFFLINE, "Mac getrennt", ""};
    strcpy(D.toast, "Mac nicht erreichbar · Kabel prüfen");
    D.toast_until = D.ms + 4000;
    save(dir, "06-start-offline");
    base();
    tile(3, "", "", "EMPTY", 255, 0, "");
    save(dir, "07-start-empty");
    base();
    D.page = PAGE_FOCUS;
    D.f_today = 7860;
    save(dir, "08-focus-choose");
    base();
    D.page = PAGE_FOCUS;
    D.f_state = F_RUNNING;
    D.f_minutes = 50;
    D.f_total = 3000;
    D.f_left = 1934;
    D.f_today = 5400;
    D.f_end_known = 1;
    strcpy(D.f_end, "10:13");
    save(dir, "09-focus-running");
    D.pressed = 21;
    D.f_hold = 600;
    save(dir, "10-focus-hold");
    D.pressed = -1;
    D.f_hold = 0;
    D.f_state = F_PAUSED;
    save(dir, "11-focus-paused");
    base();
    D.page = PAGE_FOCUS;
    D.f_state = F_RUNNING;
    D.f_break = 1;
    D.f_total = 300;
    D.f_left = 288;
    D.f_last = 50;
    D.f_blocks = 3;
    save(dir, "12-focus-break");
    tile(0, "disco-desk", "Produktarbeit", "IDLE", 0, 0, "claude");
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, "bambu");
    D.f_blocks = 4;
    save(dir, "13-focus-break-quiet");
    base();
    D.page = PAGE_SESSIONS;
    D.bank = 1;
    D.session_pages = 6;
    tile(0, "Disco Desk v3", "disco-desk", "WORK", 2, 0, "claude");
    tile(1, "Codex-Kontingent verbrauchen", "platform", "IDLE", 5, 0, "claude");
    tile(2, "Druckbild geprüft", "disco-desk", "DONE", 1, 0, "claude");
    tile(3, "Marino: neue Rechnungen", "platform", "WAIT", 5, 0, "codex");
    save(dir, "07-sessions");
    base();
    D.page = PAGE_AMBIENT;
    save(dir, "15-ambient");
    D.f_state = F_RUNNING;
    D.f_total = 1500;
    D.f_left = 1092;
    save(dir, "16-ambient-focus");
    base();
    D.page = PAGE_AMBIENT;
    D.scene = 5;
    D.scene_at = D.ms - 500;
    save(dir, "17-ambient-named");
    for (int k = 0; k < 10; k++) {
        char n[32];
        D.scene = k;
        D.scene_at = 0;
        snprintf(n, sizeof n, "18-scene-%d", k);
        save(dir, n);
    }
    return 0;
}
