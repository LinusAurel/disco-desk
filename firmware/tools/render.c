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

static void tile(int i, const char *title, const char *meta, const char *state, int hue, int keep, int icon) {
    Tile *t = &D.tiles[i];
    snprintf(t->title, sizeof t->title, "%s", title);
    snprintf(t->meta, sizeof t->meta, "%s", meta);
    snprintf(t->state, sizeof t->state, "%s", state);
    t->hue = (uint8_t)hue;
    t->keep = (uint8_t)keep;
    t->icon = (uint8_t)icon;
    t->token = (uint32_t)(i + 1);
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
    tile(0, "Master-Prompt für Codex", "platform", "WAIT", 2, 0, ICON_TERMINAL);
    tile(1, "Pro\u00adduk\u00adtent\u00adschei\u00addun\u00adgen offen", "platform", "WAIT", 1, 0, ICON_TERMINAL);
    tile(2, "Bambu Studio", "keil-v3-petg", "WORK", 255, 0, ICON_APP);
    tile(3, "Fokus-Playlist", "Kurzbefehl", "IDLE", 255, 0, ICON_SHORTCUT);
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
    tile(3, "Muse", "App", "OFF", 255, 0, ICON_APP);
    D.fb[3] = (Feedback){4, D.ms - 300, FB_ERR, "Mac gesperrt", "erst entsperren"};
    SAVE("02-feedback");
    base();
    tile(0, "Disco Desk v3", "disco-desk", "ENDED", 2, 0, ICON_TERMINAL);
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, ICON_APP);
    tile(2, "Notizen", "App", "OFF", 255, 0, ICON_APP);
    tile(3, "", "", "EMPTY", 255, 0, ICON_EMPTY);
    D.pressed = 3;
    strcpy(D.toast, "Am Mac im Deck-Editor belegen");
    D.toast_until = D.ms + 4000;
    SAVE("03-states-empty-toast");
    base();
    D.online = 0;
    D.fb[1] = (Feedback){2, D.ms - 300, FB_OFFLINE, "Mac nicht verbunden", ""};
    SAVE("04-offline");
    base();
    D.page = PAGE_SESSIONS;
    D.bank = 1;
    D.session_pages = 6;
    tile(0, "Disco Desk v3", "disco-desk", "WORK", 2, 0, ICON_TERMINAL);
    tile(1, "Codex-Kontingent verbrauchen", "platform", "IDLE", 5, 0, ICON_TERMINAL);
    tile(2, "Disco Desk Druckbild geprüft", "disco-desk", "DONE", 1, 0, ICON_DESKTOP);
    tile(3, "Marino: neue Rechnungen", "platform", "WAIT", 5, 0, ICON_CODEX);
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
    tile(0, "disco-desk", "Produktarbeit", "IDLE", 0, 0, ICON_TERMINAL);
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, ICON_APP);
    SAVE("11-focus-running-90");
    base();
    D.page = PAGE_FOCUS;
    D.f_state = F_RUNNING;
    D.f_break = 1;
    D.f_total = 300;
    D.f_left = 288;
    D.f_last = 25;
    D.f_blocks = 0;
    tile(1, "Marino: neue Rechnungen", "platform", "WAIT", 5, 0, ICON_CODEX);
    SAVE("12-break");
    tile(0, "disco-desk", "Produktarbeit", "IDLE", 0, 0, ICON_TERMINAL);
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, ICON_APP);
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
#undef SAVE
    look_theme = THEME_GLASS;
    look_night = 0;
}
int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    braun(dir, 0);
    braun(dir, 1);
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
    D.fb[1] = (Feedback){2, D.ms - 300, FB_OFFLINE, "Mac nicht verbunden", ""};
    strcpy(D.toast, "Mac nicht erreichbar · Kabel prüfen");
    D.toast_until = D.ms + 4000;
    save(dir, "06-start-offline");
    base();
    tile(3, "", "", "EMPTY", 255, 0, ICON_EMPTY);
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
    tile(0, "disco-desk", "Produktarbeit", "IDLE", 0, 0, ICON_TERMINAL);
    tile(1, "Bambu Studio", "keil-v3-petg", "APP", 255, 0, ICON_APP);
    D.f_blocks = 4;
    save(dir, "13-focus-break-quiet");
    base();
    D.page = PAGE_SESSIONS;
    D.bank = 1;
    D.session_pages = 6;
    tile(0, "Disco Desk v3", "disco-desk", "WORK", 2, 0, ICON_TERMINAL);
    tile(1, "Codex-Kontingent verbrauchen", "platform", "IDLE", 5, 0, ICON_TERMINAL);
    tile(2, "Druckbild geprüft", "disco-desk", "DONE", 1, 0, ICON_DESKTOP);
    tile(3, "Marino: neue Rechnungen", "platform", "WAIT", 5, 0, ICON_CODEX);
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
