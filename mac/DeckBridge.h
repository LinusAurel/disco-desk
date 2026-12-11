#include <stdint.h>
int deck_preview_page(int logical);
void deck_preview_reset(void);
void deck_preview_tile(int i, const char *title, const char *meta, const char *state, int hue, const char *icon);
void deck_preview_icon(const char *key, const uint8_t *rgba);
void deck_preview_feedback(int i, int phase, const char *title, uint32_t since);
void deck_preview_set(int page, int online, const char *clock, int scene, int reduce_motion, int pressed);
void deck_preview_theme(int theme, int night, int face);
void deck_preview_focus(int state, int brk, int total, int left, int minutes, int blocks, const char *end);
void deck_preview_render(uint32_t ms, uint32_t *out);
