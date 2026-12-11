/* Renders deck screens for the Mac app with the firmware's own drawing code: the preview is the board. */
#include "../firmware/src/deck.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 480
#define H 272
static uint32_t *surface;
static Deck D;
#include "../firmware/src/graphics.inc"
#include "../firmware/src/visual.inc"
#include "DeckBridge.h"

/* Mac page order: start, sessions, focus, music, clock. The one place that names the firmware's page enum. */
int deck_preview_page(int logical) {
    static const int map[] = {PAGE_START, PAGE_SESSIONS, PAGE_FOCUS, PAGE_MUSIC, PAGE_AMBIENT};
    return logical >= 0 && logical < 5 ? map[logical] : PAGE_START;
}

void deck_preview_reset(void) {
    memset(&D, 0, sizeof D);
    D.pressed = -1;
    D.f_minutes = 25;
    D.session_pages = 1;
    strcpy(D.clock, "--:--");
}

void deck_preview_tile(int i, const char *title, const char *meta, const char *state, int hue, const char *icon) {
    if (i < 0 || i > 3)
        return;
    Tile *t = &D.tiles[i];
    memset(t, 0, sizeof *t);
    snprintf(t->title, sizeof t->title, "%s", title);
    snprintf(t->meta, sizeof t->meta, "%s", meta);
    snprintf(t->state, sizeof t->state, "%s", state);
    t->hue = (uint8_t)hue;
    snprintf(t->icon, sizeof t->icon, "%s", icon);
    t->token = (uint32_t)(i + 1);
}

/* An app icon, ICON_PX square in premultiplied RGBA, kept under key until it is the least recently drawn. */
void deck_preview_icon(const char *key, const uint8_t *rgba) { icon_load(key, rgba); }

void deck_preview_feedback(int i, int phase, const char *title, uint32_t since) {
    if (i < 0 || i > 3)
        return;
    D.fb[i].phase = (uint8_t)phase;
    D.fb[i].since = since;
    D.fb[i].token = (uint32_t)(i + 1);
    snprintf(D.fb[i].title, sizeof D.fb[i].title, "%s", title);
}

void deck_preview_set(int page, int online, const char *clock, int scene, int reduce_motion, int pressed) {
    D.page = page;
    D.online = online;
    D.scene = scene;
    D.reduce_motion = reduce_motion;
    D.pressed = pressed;
    snprintf(D.clock, sizeof D.clock, "%s", clock);
}

/* Call after deck_preview_reset, before every render: the look the deck is in. */
void deck_preview_theme(int theme, int night, int face) {
    D.theme = theme >= 0 && theme < THEME_COUNT ? theme : THEME_GLASS;
    D.night = night ? 1 : 0;
    D.face = face >= 0 && face < BRAUN_FACES ? face : 0;
}

void deck_preview_focus(int state, int brk, int total, int left, int minutes, int blocks, const char *end) {
    D.f_state = state;
    D.f_break = brk;
    D.f_total = total;
    D.f_left = left;
    D.f_minutes = minutes;
    D.f_blocks = blocks;
    D.f_end_known = end && end[0];
    snprintf(D.f_end, sizeof D.f_end, "%s", end ? end : "");
}

void deck_preview_render(uint32_t ms, uint32_t *out) {
    static uint32_t frame[W * H];
    surface = frame;
    D.ms = ms;
    D.trans = 0;
    paint_page(D.page);
    /* undo the 180 degree mount rotation */
    for (int i = 0; i < W * H; i++)
        out[i] = frame[W * H - 1 - i];
}
