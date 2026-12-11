/* UI state shared by the firmware and the Mac app's 1:1 preview, which compiles the same renderer. */
#ifndef DECK_H
#define DECK_H
#include <stdint.h>

enum { PAGE_START, PAGE_SESSIONS, PAGE_FOCUS, PAGE_MUSIC, PAGE_AMBIENT, PAGE_COUNT };
enum { FB_NONE, FB_PENDING, FB_OK, FB_ERR, FB_OFFLINE };
enum { F_READY, F_RUNNING, F_PAUSED, F_DONE };
enum { THEME_GLASS, THEME_BRAUN, THEME_COUNT };
#define BRAUN_FACES 2 /* clock faces of the Braun theme: 0 hands, 1 digits */
#define ICON_PX 26 /* app icons on the tiles, square */
enum { M_OFF, M_STOP, M_PAUSE, M_PLAY }; /* Spotify: closed, nothing loaded, paused, playing */
#define M_COVER 200 /* album cover on the music page, square, RGB565 */

typedef struct {
    char title[44]; /* UTF-8 */
    char meta[36];
    char state[8]; /* WAIT WORK DONE IDLE ENDED APP OFF EMPTY */
    uint8_t hue;   /* session colour 0..7, 255 for none */
    uint8_t keep;  /* byte where the distinguishing part of the title starts */
    char icon[9]; /* key of the app icon, 8 hex digits; empty for none */
    uint32_t token;
} Tile;

typedef struct {
    uint32_t token, since;
    uint8_t phase;
    char title[32], detail[48];
} Feedback;

typedef struct {
    Tile tiles[4];
    Feedback fb[4];
    int page, bank, session_pages, online, pressed, scene, reduce_motion;
    char clock[6], date[32], toast[64];
    uint32_t toast_until;
    int cpu, last_ms;
    char last_at[6], last_title[32]; /* last verified switch, as the deck saw it */
    /* focus block, all in seconds */
    int f_state, f_break, f_total, f_left, f_minutes, f_hold, f_blocks, f_end_known;
    int f_today, f_last; /* focused seconds today; minutes of the block that just ended */
    uint32_t scene_at;   /* when the scene last changed on the deck, to name it briefly */
    int theme, night, face; /* look: THEME_*, night palette (Braun only), Braun clock face */
    char f_end[6];
    /* animation: ms clock, transition start and kind (0 none, 1 to ambient, 2 wake) */
    uint32_t ms, trans_start;
    int trans, trans_from;
    /* music page: the position counts on from m_at (a D.ms value) while playing */
    int m_state, m_dur, m_pos, m_art; /* M_*, ms, ms, id of the cover this track wants (0 none) */
    uint32_t m_at;
    char m_title[48], m_artist[36], m_album[36];
    const volatile uint16_t *m_cover; /* M_COVER square, or 0 */
    int m_cover_id;                   /* id of the pixels in m_cover */
    unsigned m_tint[2];               /* two colours of the cover for its glow */
} Deck;

#define DECK_HUES 8
#endif
