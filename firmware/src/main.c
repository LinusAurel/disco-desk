#include "stm32746g_discovery.h"
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "deck.h"

static Deck D;
static UART_HandleTypeDef uart;
static volatile uint16_t head, tail;
static volatile uint8_t overflow;
static uint8_t queue[1024];
static uint32_t heartbeat, last_poll, touch_count;
static int touch_ok;

void SysTick_Handler(void) { HAL_IncTick(); }
void USART1_IRQHandler(void) {
    uint32_t flags = USART1->ISR;
    if (flags & USART_ISR_RXNE) {
        uint8_t b = USART1->RDR;
        uint16_t next = (head + 1) % sizeof(queue);
        if (next != tail) {
            queue[head] = b;
            head = next;
        } else
            overflow = 1;
    }
    if (flags & USART_ISR_ORE) {
        USART1->ICR = USART_ICR_ORECF;
        overflow = 1;
    }
}
static void clock_init(void) {
    RCC_OscInitTypeDef o = {0};
    RCC_ClkInitTypeDef c = {0};
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    o.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    o.HSEState = RCC_HSE_ON;
    o.PLL.PLLState = RCC_PLL_ON;
    o.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    o.PLL.PLLM = 25;
    o.PLL.PLLN = 400;
    o.PLL.PLLP = RCC_PLLP_DIV2;
    o.PLL.PLLQ = 8;
    if (HAL_RCC_OscConfig(&o) != HAL_OK || HAL_PWREx_EnableOverDrive() != HAL_OK)
        NVIC_SystemReset();
    c.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    c.AHBCLKDivider = RCC_SYSCLK_DIV1;
    c.APB1CLKDivider = RCC_HCLK_DIV4;
    c.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&c, FLASH_LATENCY_6) != HAL_OK)
        NVIC_SystemReset();
}
/* ST-LINK mailbox above both display buffers, for probes with unreliable VCP. */
typedef struct {
    uint32_t magic, pending, produced;
    char input[120];
    uint8_t output[1024];
} DeskLink;
#define LINK ((volatile DeskLink *)0xc0200000u)
#define LINK_MAGIC 0x324b5344u
static int link_ready;
static void send_line(const char *s) {
    if (link_ready) {
        uint32_t pos = LINK->produced;
        for (const char *c = s; *c; c++)
            LINK->output[pos++ % 1024] = (uint8_t)*c;
        __DMB();
        LINK->produced = pos;
    }
    HAL_UART_Transmit(&uart, (uint8_t *)s, strlen(s), 100);
}
#define W 480
#define H 272
#define FRAME_BYTES (W * H * 4)
static uint32_t *surface;
static unsigned front, frames;
static int deck_locked;
/* only the clock: while the Mac is locked or not connected */
#define CLOCK_ONLY (deck_locked || !D.online)
static int dirty = 1, saver_seconds = 120, preferred_minutes = 25, before_ambient;
static void clock_tick(uint32_t now);
static uint32_t deadline, last_input, last_frame, press_time;
static int session_bank = 1;
static uint32_t freeze_until; /* holds the displayed frame still while the host reads it */
#include "graphics.inc"
/* SDRAM after the two frame buffers holds the cached Braun layer, below the ST-LINK mailbox at 0xc0200000 */
#define UI_LAYER ((uint32_t *)(LCD_FB_START_ADDRESS + 2 * FRAME_BYTES))
/* Album covers: the host writes RGB565 pixels over the probe into one of two slots above the
   mailbox (uncached device memory), then announces them with ART|slot|id|w|h|crc32. */
#define ART_BASE 0xc0300000u
#define ART_SLOT_BYTES 0x20000u
#include "visual.inc"

/* paint cost and frame pacing, read with METRICS */
static uint32_t m_paint_sum, m_paint_max, m_count, m_gap_max, m_last_present;

static void present(uint32_t now) {
    unsigned back = front ^ 1;
    surface = (uint32_t *)(LCD_FB_START_ADDRESS + back * FRAME_BYTES);
    D.ms = now;
    uint32_t c0 = DWT->CYCCNT;
    paint();
    uint32_t us = (DWT->CYCCNT - c0) / 200;
    __DSB();
    LTDC_Layer1->CFBAR = (uint32_t)surface;
    LTDC->SRCR = LTDC_SRCR_VBR;
    front = back;
    frames++;
    dirty = 0;
    m_paint_sum += us;
    m_count++;
    if (us > m_paint_max)
        m_paint_max = us;
    if (m_last_present && now - m_last_present > m_gap_max && D.page == PAGE_AMBIENT)
        m_gap_max = now - m_last_present;
    m_last_present = now;
}

/* ---- focus: the board is the clock while powered ----------------------- */
static void focus_report(void) {
    char msg[80];
    snprintf(msg, sizeof msg, "FOCUS|%d|%d|%d|%d|%d|%d|%d\n", D.f_state, D.f_break, D.f_total, D.f_left, D.f_blocks,
             D.f_minutes, D.f_today);
    send_line(msg);
}
static void go(int page, uint32_t now);
static void copy(char *dst, size_t n, const char *src);
static void focus_end_text(void) {
    D.f_end_known = 0;
    if (!b_clock_valid() || D.f_state != F_RUNNING)
        return;
    int m = (D.clock[0] - '0') * 600 + (D.clock[1] - '0') * 60 + (D.clock[3] - '0') * 10 + (D.clock[4] - '0');
    m = (m + (D.f_left + 59) / 60) % 1440;
    snprintf(D.f_end, sizeof D.f_end, "%02d:%02d", m / 60, m % 60);
    D.f_end_known = 1;
}
static void focus_start(uint32_t now, int brk) {
    D.f_break = brk;
    D.f_total = brk ? 300 : D.f_minutes * 60;
    D.f_left = D.f_total;
    D.f_state = F_RUNNING;
    deadline = now + (uint32_t)D.f_left * 1000;
    focus_end_text();
    focus_report();
}
static void focus_pause(uint32_t now) {
    int32_t ms = (int32_t)(deadline - now);
    D.f_left = ms <= 0 ? 0 : (ms + 999) / 1000;
    D.f_state = F_PAUSED;
    focus_report();
}
static void focus_resume(uint32_t now) {
    D.f_state = F_RUNNING;
    deadline = now + (uint32_t)D.f_left * 1000;
    focus_end_text();
    focus_report();
}
static void focus_finish(void) {
    if (!D.f_break) {
        D.f_blocks++;
        D.f_today += D.f_total - D.f_left;
        D.f_last = (D.f_total - D.f_left + 30) / 60;
    }
    D.f_state = F_DONE;
    D.f_left = 0;
    D.f_hold = 0;
    focus_report();
}
static void focus_tick(uint32_t now) {
    if (D.f_state != F_RUNNING)
        return;
    int32_t ms = (int32_t)(deadline - now);
    int left = ms <= 0 ? 0 : (ms + 999) / 1000;
    if (left != D.f_left) {
        D.f_left = left;
        dirty = 1;
    }
    if (!left) {
        int was_break = D.f_break;
        focus_finish();
        if (was_break) {
            D.f_break = 0;
            D.f_state = F_READY;
            focus_report();
        } else {
            focus_start(now, 1);
        }
        if (!CLOCK_ONLY) { /* a locked or disconnected deck keeps showing only the clock */
            if (D.page == PAGE_AMBIENT)
                D.trans = 2, D.trans_start = now;
            go(PAGE_FOCUS, now);
        }
        last_input = now;
        dirty = 1;
    }
}

/* ---- pages and tiles --------------------------------------------------- */
static void request_bank(int bank) {
    char msg[24];
    D.bank = bank;
    for (int i = 0; i < 4; i++) {
        memset(&D.tiles[i], 0, sizeof D.tiles[i]);
        strcpy(D.tiles[i].state, "IDLE");
        strcpy(D.tiles[i].title, "…");
        D.tiles[i].hue = 255;
        memset(&D.fb[i], 0, sizeof D.fb[i]);
    }
    snprintf(msg, sizeof msg, "BANK|%d\n", bank);
    send_line(msg);
}
static void go(int page, uint32_t now) {
    if (page == D.page || (CLOCK_ONLY && page != PAGE_AMBIENT))
        return;
    if (page == PAGE_AMBIENT) {
        before_ambient = D.page;
        D.trans = 1;
        D.trans_from = D.page;
        D.trans_start = now;
    }
    D.page = page;
    if (page == PAGE_START && D.bank != 0)
        request_bank(0);
    if (page == PAGE_SESSIONS && D.bank != session_bank)
        request_bank(session_bank);
    if (page == PAGE_FOCUS && D.bank != 0)
        request_bank(0); /* the focus page counts and offers what waits on the start page */
    dirty = 1;
}
/* ---- RTC: the board keeps time and date itself while it has power ------ */
/* The 32.768 kHz crystal (LSE) drives the RTC. It runs through resets, not through a power loss: on
   this board VBAT hangs on the 3.3 V rail. S lines from the host set it; without the host it turns
   the clock and the date, so a deck that boots without the Mac still shows the time. */
#define RTC_MAGIC 0x44534b31u /* in backup register 0: the calendar was set */
static int rtc_ok, rtc_valid, rtc_last_sec = -1;
typedef struct {
    int y, mo, d, wd, h, mi, s; /* wd 1 Monday .. 7 Sunday */
} Stamp;
static uint32_t bcd(int v) { return (uint32_t)((v / 10) << 4 | v % 10); }
static int unbcd(uint32_t v) { return (int)((v >> 4 & 0xf) * 10 + (v & 0xf)); }
static void rtc_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    PWR->CR1 |= PWR_CR1_DBP;
    while (!(PWR->CR1 & PWR_CR1_DBP)) {
    }
    uint32_t bd = RCC->BDCR;
    if ((bd & RCC_BDCR_RTCEN) && (bd & RCC_BDCR_RTCSEL) == RCC_BDCR_RTCSEL_0 && (bd & RCC_BDCR_LSERDY)) {
        rtc_ok = 1; /* running since before this reset */
        rtc_valid = RTC->BKP0R == RTC_MAGIC && (RTC->ISR & RTC_ISR_INITS);
        return;
    }
    if (bd & RCC_BDCR_RTCSEL) { /* only a backup domain reset changes the clock source */
        RCC->BDCR |= RCC_BDCR_BDRST;
        RCC->BDCR &= ~RCC_BDCR_BDRST;
    }
    RCC->BDCR |= RCC_BDCR_LSEON;
    uint32_t t0 = HAL_GetTick();
    while (!(RCC->BDCR & RCC_BDCR_LSERDY))
        if (HAL_GetTick() - t0 > 3000)
            return; /* no crystal: the deck counts on from the host's lines as before */
    RCC->BDCR = (RCC->BDCR & ~RCC_BDCR_RTCSEL) | RCC_BDCR_RTCSEL_0 | RCC_BDCR_RTCEN;
    rtc_ok = 1;
}
static int weekday(int y, int m, int d) { /* 1 Monday .. 7 Sunday */
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3)
        y--;
    int w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
    return w ? w : 7;
}
static void rtc_read(Stamp *t) {
    uint32_t tr = RTC->TR, dr = RTC->DR; /* reading TR holds DR until it is read */
    t->h = unbcd(tr >> 16 & 0x3f);
    t->mi = unbcd(tr >> 8 & 0x7f);
    t->s = unbcd(tr & 0x7f);
    t->y = 2000 + unbcd(dr >> 16 & 0xff);
    t->wd = (int)(dr >> 13 & 7);
    t->mo = unbcd(dr >> 8 & 0x1f);
    t->d = unbcd(dr & 0x3f);
}
static void rtc_set(const Stamp *t) {
    RTC->WPR = 0xca;
    RTC->WPR = 0x53;
    RTC->ISR |= RTC_ISR_INIT;
    uint32_t t0 = HAL_GetTick();
    while (!(RTC->ISR & RTC_ISR_INITF))
        if (HAL_GetTick() - t0 > 100) {
            RTC->WPR = 0xff;
            return;
        }
    RTC->PRER = 255; /* 32768 / 128 / 256 = 1 Hz, synchronous divider first */
    RTC->PRER = 127u << 16 | 255;
    RTC->CR &= ~RTC_CR_FMT;
    RTC->TR = bcd(t->h) << 16 | bcd(t->mi) << 8 | bcd(t->s);
    RTC->DR = bcd(t->y % 100) << 16 | (uint32_t)weekday(t->y, t->mo, t->d) << 13 | bcd(t->mo) << 8 | bcd(t->d);
    RTC->ISR &= ~RTC_ISR_INIT;
    RTC->WPR = 0xff;
    RTC->BKP0R = RTC_MAGIC;
    rtc_valid = 1;
    rtc_last_sec = -1;
}
/* S|...|YYYY-MM-DD: set the RTC when it is unset or off by two seconds or more. */
static void rtc_follow(const char *day, const char *clock, int ss) {
    if (!rtc_ok || !day || strlen(day) != 10 || day[4] != '-' || day[7] != '-')
        return;
    Stamp h = {atoi(day), atoi(day + 5), atoi(day + 8), 0, (clock[0] - '0') * 10 + clock[1] - '0',
               (clock[3] - '0') * 10 + clock[4] - '0', ss < 0 ? 0 : ss > 59 ? 59 : ss};
    if (h.y < 2000 || h.y > 2099 || h.mo < 1 || h.mo > 12 || h.d < 1 || h.d > 31)
        return;
    if (rtc_valid) {
        Stamp r;
        rtc_read(&r);
        int diff = (h.h * 3600 + h.mi * 60 + h.s) - (r.h * 3600 + r.mi * 60 + r.s);
        if (r.y == h.y && r.mo == h.mo && r.d == h.d && diff > -2 && diff < 2)
            return;
    }
    rtc_set(&h);
}
/* Without the host the RTC turns clock and date; the second hand follows its second. */
static void rtc_tick(uint32_t now) {
    if (!rtc_valid)
        return;
    Stamp t;
    rtc_read(&t);
    if (t.s == rtc_last_sec)
        return;
    int first = rtc_last_sec < 0;
    rtc_last_sec = t.s;
    if (D.online || t.mo < 1 || t.mo > 12 || t.wd < 1)
        return; /* the host's lines lead while it is there */
    static const char *const wd[] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
    static const char *const months[] = {"Januar", "Februar", "März",     "April",   "Mai",      "Juni",
                                         "Juli",   "August",  "September", "Oktober", "November", "Dezember"};
    char clock[6], date[32];
    snprintf(clock, sizeof clock, "%02d:%02d", t.h % 24, t.mi % 60);
    snprintf(date, sizeof date, "%s, %d. %s", wd[t.wd - 1], t.d, months[t.mo - 1]);
    if (strcmp(clock, D.clock)) {
        memcpy(D.clock, clock, 6);
        dirty = 1;
    }
    if (strcmp(date, D.date)) {
        if (D.date[0])
            D.f_today = 0; /* a new day */
        copy(D.date, sizeof D.date, date);
        dirty = 1;
    }
    /* a changed second marks its start to within a tick; the first reading only to within a second */
    uint32_t at = now - (uint32_t)t.s * 1000;
    if (first || (int32_t)(at - b_minute_at) > 400 || (int32_t)(b_minute_at - at) > 400)
        b_minute_at = at;
}

static void toast(const char *s, uint32_t now) {
    copy(D.toast, sizeof D.toast, s);
    D.toast_until = now + 5000;
}

static int hit(int x, int y) { return ui_hit(x, y); }

static void tap_tile(int i, uint32_t now) {
    Tile *t = &D.tiles[i];
    Feedback *f = &D.fb[i];
    if (!D.online) {
        *f = (Feedback){t->token, now, FB_OFFLINE, "Mac getrennt", ""};
        toast("Mac getrennt · Kabel prüfen", now);
        return;
    }
    if (!strcmp(t->state, "EMPTY") || !t->token) {
        toast("Am Mac belegen", now);
        return;
    }
    static uint32_t last[4];
    if (f->phase == FB_PENDING && now - f->since < 30000)
        return; /* a second fast tap would only queue the same switch */
    if (last[i] && now - last[i] < 350)
        return; /* a bounce or double tap right after a quick answer */
    last[i] = now;
    *f = (Feedback){t->token, now, FB_PENDING, "", ""};
    char msg[48];
    snprintf(msg, sizeof msg, "TAP|%d|%lu|%d\n", i, (unsigned long)t->token, D.bank);
    send_line(msg);
}

static void end_break(void) {
    D.f_break = 0;
    D.f_state = F_READY;
    D.f_left = 0;
    focus_report();
}
static void press_focus(int id, uint32_t now) {
    if (id == ID_START) {
        focus_start(now, 0);
    } else if (id == ID_SCALE) {
        focus_report(); /* the length chosen */
    } else if (id == ID_PAUSE) {
        if (D.f_state == F_RUNNING)
            focus_pause(now);
        else if (D.f_state == F_PAUSED)
            focus_resume(now);
    } else if (id == ID_NEXT) {
        D.f_break = 0;
        focus_start(now, 0);
    } else if (id == ID_ENDBREAK) {
        end_break();
    }
}
static void set_face(int face) {
    D.face = (face % BRAUN_FACES + BRAUN_FACES) % BRAUN_FACES;
    char msg[16];
    snprintf(msg, sizeof msg, "FACE|%d\n", D.face);
    send_line(msg);
}

/* Music keys: the host steers Spotify; play or pause shows at once and the next M line confirms it. */
static void press_media(int k, uint32_t now) {
    static const char *const names[4] = {"prev", "toggle", "next", "show"};
    char msg[24];
    snprintf(msg, sizeof msg, "MEDIA|%s\n", names[k]);
    send_line(msg);
    if (k == 1 && (D.m_state == M_PLAY || D.m_state == M_PAUSE)) {
        int pos = D.m_pos + (D.m_state == M_PLAY ? (int)(now - D.m_at) : 0);
        D.m_pos = pos > D.m_dur ? D.m_dur : pos;
        D.m_at = now;
        D.m_state = D.m_state == M_PLAY ? M_PAUSE : M_PLAY;
    }
    dirty = 1;
}
static uint32_t crc32(const volatile uint8_t *p, uint32_t n) {
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = c >> 1 ^ (0xedb88320u & -(c & 1));
    }
    return ~c;
}
static void release(int id, int sx, int sy, int ex, int ey, uint32_t now) {
    int dx = ex - sx, dy = ey - sy;
    if (id != ID_SCALE && abs(dx) > 50 && abs(dx) > abs(dy) * 2) {
        int p = D.page;
        do
            p += dx < 0 ? 1 : -1;
        while (p >= 0 && p < PAGE_COUNT && !ui_page_shown(p));
        if (p >= 0 && p < PAGE_COUNT)
            go(p, now);
        return;
    }
    if (D.page == PAGE_SESSIONS && abs(dy) > 40 && abs(dy) > abs(dx) * 2 && D.session_pages > 1) {
        session_bank = (session_bank - 1 + (dy < 0 ? 1 : -1) + D.session_pages) % D.session_pages + 1;
        request_bank(session_bank);
        return;
    }
    if (id < 0 || (id != ID_SCALE && hit(ex, ey) != id))
        return; /* finger slid off: no action */
    if (id >= ID_DOT && id < ID_DOT + PAGE_COUNT)
        go(id - ID_DOT, now);
    else if (id >= ID_MEDIA && id < ID_MEDIA + 4)
        press_media(id - ID_MEDIA, now);
    else if (id < 4)
        tap_tile(id, now);
    else if (id == ID_WAITING || id == ID_WAITING + 1)
        tap_tile(break_wait[id - ID_WAITING], now);
    else if (id != ID_FINISH)
        press_focus(id, now);
}

/* ---- touch: one path for the panel and for SIM injection --------------- */
static int t_held, t_wake, t_sx, t_sy, t_ex, t_ey;
static void touch_event(int down, int x, int y, uint32_t now) {
    if (down) {
        t_ex = x;
        t_ey = y;
        last_input = now;
        if (!t_held) {
            t_held = 1;
            t_sx = x;
            t_sy = y;
            press_time = now;
            touch_count++;
            t_wake = D.page == PAGE_AMBIENT;
            if (t_wake) {
                D.pressed = -1; /* decided on release: a swipe changes the clock face, a tap wakes */
            } else {
                D.pressed = hit(x, y);
                if (D.pressed == ID_SCALE)
                    D.f_minutes = b_fscale_minutes(x);
            }
            dirty = 1;
        } else if (D.pressed == ID_SCALE) { /* the pointer follows the finger, also off the scale */
            int m = b_fscale_minutes(x);
            if (m != D.f_minutes)
                D.f_minutes = m, dirty = 1;
        } else if (D.pressed >= 0 && hit(x, y) != D.pressed && D.pressed != 21) {
            D.pressed = -1;
            dirty = 1;
        }
    } else if (t_held) {
        t_held = 0;
        int id = D.pressed;
        D.pressed = -1;
        D.f_hold = 0;
        last_input = now;
        if (!t_wake) {
            release(id, t_sx, t_sy, t_ex, t_ey, now);
        } else if (deck_locked) {
            /* locked: the clock stays, nothing behind it can be reached from the deck */
        } else if (abs(t_ex - t_sx) > 50 && abs(t_ex - t_sx) > abs(t_ey - t_sy) * 2) {
            set_face(D.face + (t_ex < t_sx ? 1 : -1));
        } else if (!D.online) {
            /* disconnected: tiles and sessions need the Mac, so the clock stays */
        } else {
            D.page = before_ambient == PAGE_AMBIENT ? PAGE_START : before_ambient;
            D.trans = 2;
            D.trans_start = now;
        }
        dirty = 1;
    }
}
/* DISPLAY|0 switches the panel and backlight off until the next touch or DISPLAY|1 */
static int display_off, display_wake_up;
static void display_set(int on) {
    if (on == !display_off)
        return;
    display_off = !on;
    t_held = 0; /* a stroke cut by the panel switching off must not fire on the next touch */
    D.pressed = -1;
    if (on)
        BSP_LCD_DisplayOn();
    else
        BSP_LCD_DisplayOff();
    dirty = 1;
}
static void poll_touch(uint32_t now) {
    TS_StateTypeDef t = {0};
    if (BSP_TS_GetState(&t) != TS_OK)
        return;
    if (display_off || display_wake_up) { /* the touch that wakes the panel does nothing else */
        if (t.touchDetected)
            display_set(1), display_wake_up = 1;
        else
            display_wake_up = 0;
        return;
    }
    if (t.touchDetected && t.touchX[0] < W && t.touchY[0] < H)
        touch_event(1, W - 1 - t.touchX[0], H - 1 - t.touchY[0], now);
    else if (!t.touchDetected)
        touch_event(0, 0, 0, now);
}
/* SIM|x0|y0|x1|y1|ms replays a raw panel stroke in panel coordinates, after the I2C read. */
static int sim_active, sim_x0, sim_y0, sim_x1, sim_y1, sim_ms;
static uint32_t sim_start;
static void sim_tick(uint32_t now) {
    if (!sim_active)
        return;
    uint32_t t = now - sim_start;
    if (t > (uint32_t)sim_ms) {
        touch_event(0, 0, 0, now);
        sim_active = 0;
        return;
    }
    int x = sim_x0 + (sim_x1 - sim_x0) * (int)t / (sim_ms ? sim_ms : 1);
    int y = sim_y0 + (sim_y1 - sim_y0) * (int)t / (sim_ms ? sim_ms : 1);
    touch_event(1, W - 1 - x, H - 1 - y, now);
}

/* RLE snapshot of the displayed buffer, in physical scan order, for bench verification. */
static void capture(void) {
    const uint32_t *pixels = (const uint32_t *)(LCD_FB_START_ADDRESS + front * FRAME_BYTES);
    uint8_t bytes[192];
    int n = 0;
    send_line("FRAME 480 272 RGB888 RLE8\n");
    for (int i = 0; i < W * H;) {
        unsigned c = pixels[i], run = 1;
        while (run < 255 && i + (int)run < W * H && pixels[i + run] == c)
            run++;
        bytes[n++] = run;
        bytes[n++] = c >> 16;
        bytes[n++] = c >> 8;
        bytes[n++] = c;
        if (n == sizeof bytes) {
            HAL_UART_Transmit(&uart, bytes, n, 100);
            n = 0;
        }
        i += run;
    }
    if (n)
        HAL_UART_Transmit(&uart, bytes, n, 100);
}

static char *field(char **save) {
    char *s = *save, *p = s;
    if (!s)
        return NULL;
    while (*p && *p != '|')
        p++;
    if (*p) {
        *p = 0;
        *save = p + 1;
    } else {
        *save = NULL;
    }
    return s;
}
static void copy(char *dst, size_t n, const char *src) {
    /* never cut inside a UTF-8 sequence */
    size_t k = strlen(src);
    if (k >= n) {
        k = n - 1;
        while (k && ((unsigned char)src[k] & 0xC0) == 0x80)
            k--;
    }
    memcpy(dst, src, k);
    dst[k] = 0;
}

static void process(char *line) {
    uint32_t now = HAL_GetTick();
    if (!strcmp(line, "CAPTURE")) {
        capture();
        return;
    }
    if (!strcmp(line, "PING")) {
        char msg[120];
        snprintf(msg, sizeof msg, "DECK 3 LCD=%08lx TOUCH=%d TAPS=%lu PAGE=%d FRAMES=%u BANK=%d FB=%08lx F=%d\n",
                 (unsigned long)LTDC->GCR, touch_ok, (unsigned long)touch_count, D.page, frames, D.bank,
                 (unsigned long)(LCD_FB_START_ADDRESS + front * FRAME_BYTES), D.f_state);
        send_line(msg);
        return;
    }
    if (!strcmp(line, "METRICS")) {
        char msg[120];
        snprintf(msg, sizeof msg, "METRICS|%lu|%lu|%lu|%lu|%d\n", (unsigned long)m_count,
                 (unsigned long)(m_count ? m_paint_sum / m_count : 0), (unsigned long)m_paint_max,
                 (unsigned long)m_gap_max, D.page);
        send_line(msg);
        m_paint_sum = m_paint_max = m_count = m_gap_max = 0;
        return;
    }
    char *save = line, *type = field(&save);
    if (!type)
        return;
    if (!strcmp(type, "S")) { /* S|HH:MM|date|session_pages|SS|YYYY-MM-DD */
        char *clock = field(&save), *date = field(&save), *pages = field(&save), *secs = field(&save);
        if (!clock || strlen(clock) != 5 || clock[0] < '0' || clock[0] > '2' || clock[1] < '0' || clock[1] > '9' ||
            clock[2] != ':' || clock[3] < '0' || clock[3] > '5' || clock[4] < '0' || clock[4] > '9' || !date || !pages)
            return;
        if (strcmp(D.clock, clock) || !D.online)
            dirty = 1;
        if (secs) { /* the second hand counts from the host's second, a late line does not hold it back */
            int ss = atoi(secs);
            uint32_t at = now - (uint32_t)(ss < 0 ? 0 : ss > 59 ? 59 : ss) * 1000;
            if (strcmp(D.clock, clock) || (int32_t)(at - b_minute_at) > 400 || (int32_t)(b_minute_at - at) > 400)
                b_minute_at = at;
        } else if (strcmp(D.clock, clock))
            b_minute_at = now;
        memcpy(D.clock, clock, 6);
        if (D.date[0] && strcmp(D.date, date))
            D.f_today = 0; /* a new day */
        copy(D.date, sizeof D.date, date);
        int p = atoi(pages);
        D.session_pages = p < 1 ? 1 : p > 8 ? 8 : p;
        if (session_bank > D.session_pages) {
            session_bank = 1;
            if (D.page == PAGE_SESSIONS)
                request_bank(1);
        }
        heartbeat = now;
        if (!D.online) {
            D.online = 1;
            /* the host may have missed our page while away */
            request_bank(D.bank);
        }
        rtc_follow(field(&save), clock, secs ? atoi(secs) : 0);
        focus_end_text();
        return;
    }
    if (!strcmp(type, "DISPLAY")) { /* DISPLAY|0 or DISPLAY|1 */
        char *v = field(&save);
        if (v && (*v == '0' || *v == '1') && !v[1])
            display_set(*v == '1');
        return;
    }
    if (!strcmp(type, "MSG")) { /* MSG|text: a short message in the header */
        char *v = field(&save);
        if (v && *v) {
            toast(v, now);
            D.toast_until = now + 10000;
            dirty = 1;
        }
        return;
    }
    if (!strcmp(type, "LOOK")) { /* LOOK|night|face */
        char *b = field(&save), *c = field(&save);
        if (!b || !c || b[1] || c[1] || *b < '0' || *c < '0')
            return;
        int night = *b - '0', face = *c - '0';
        if (night > 1 || face >= BRAUN_FACES)
            return;
        D.night = night;
        D.face = face;
        dirty = 1;
        return;
    }
    if (!strcmp(type, "T")) { /* T|bank|i|token|state|hue|icon|title|meta */
        char *f[8];
        int n = 0;
        while (n < 8 && (f[n] = field(&save)))
            n++;
        if (n < 8)
            return;
        int b = atoi(f[0]), i = atoi(f[1]);
        if (b != D.bank || i < 0 || i > 3)
            return;
        Tile t = {0};
        t.token = strtoul(f[2], NULL, 10);
        copy(t.state, sizeof t.state, f[3]);
        t.hue = (uint8_t)atoi(f[4]);
        if (icon_key_ok(f[5]))
            copy(t.icon, sizeof t.icon, f[5]);
        copy(t.title, sizeof t.title, f[6]);
        copy(t.meta, sizeof t.meta, f[7]);
        if (memcmp(&D.tiles[i], &t, sizeof t)) {
            if (D.tiles[i].token != t.token)
                memset(&D.fb[i], 0, sizeof D.fb[i]);
            D.tiles[i] = t;
            dirty = 1;
        }
        if (t.icon[0] && !icon_ready(t.icon)) { /* evicted or a chunk was lost: ask once */
            char msg[16];
            snprintf(msg, sizeof msg, "ICON|%s\n", t.icon);
            send_line(msg);
        }
        heartbeat = now;
        return;
    }
    if (!strcmp(type, "I")) { /* I|key|chunk|base64: part of an app icon */
        char *key = field(&save), *n = field(&save), *data = field(&save);
        if (key && n && data && icon_chunk(key, atoi(n), data) && icon_ready(key))
            dirty = 1;
        return;
    }
    if (!strcmp(type, "R")) { /* R|token|ok|title|detail */
        char *tok = field(&save), *ok = field(&save), *title = field(&save), *detail = field(&save);
        if (!tok || !ok || !title)
            return;
        uint32_t token = strtoul(tok, NULL, 10);
        for (int i = 0; i < 4; i++) {
            Feedback *f = &D.fb[i];
            if (f->token != token || f->phase != FB_PENDING)
                continue;
            f->phase = *ok == '1' ? FB_OK : FB_ERR;
            f->since = now;
            if (f->phase == FB_OK) {
                copy(D.last_at, sizeof D.last_at, D.clock);
                copy(D.last_title, sizeof D.last_title, D.tiles[i].title);
            }
            copy(f->title, sizeof f->title, title);
            copy(f->detail, sizeof f->detail, detail ? detail : "");
            if (f->phase == FB_ERR && detail && *detail)
                toast(detail, now);
            dirty = 1;
        }
        return;
    }
    if (!strcmp(type, "L")) { /* L|ms: last verified switch latency */
        char *v = field(&save);
        if (v)
            D.last_ms = atoi(v);
        return;
    }
    if (!strcmp(type, "F")) { /* F|state|break|total|left|blocks|minutes[|today seconds], from the Mac or a restore */
        char *f[6];
        for (int j = 0; j < 6; j++)
            if (!(f[j] = field(&save)))
                return;
        int st = atoi(f[0]), total = atoi(f[2]), left = atoi(f[3]), mins = atoi(f[5]);
        if (st < F_READY || st > F_DONE || total < 0 || total > 7200 || left < 0 || left > total || mins < 5 ||
            mins > 120)
            return;
        D.f_state = st;
        D.f_break = atoi(f[1]) != 0;
        D.f_total = total;
        D.f_left = left;
        int blocks = atoi(f[4]);
        D.f_blocks = blocks < 0 ? 0 : blocks > 999 ? 999 : blocks;
        D.f_minutes = mins;
        char *today = field(&save); /* the host restores the day's total after a board restart */
        if (today && atoi(today) >= 0 && atoi(today) <= 86400)
            D.f_today = atoi(today);
        if (st == F_RUNNING)
            deadline = now + (uint32_t)left * 1000;
        focus_end_text();
        dirty = 1;
        focus_report();
        return;
    }
    if (!strcmp(type, "C")) { /* C|minutes|saver|motion|revision */
        char *a = field(&save), *b = field(&save), *mo = field(&save), *rev = field(&save);
        if (!a || !b || !mo || !rev || strlen(rev) > 40)
            return;
        int minutes = atoi(a), seconds = atoi(b);
        if (minutes < 5 || minutes > 120 || seconds < 0 || seconds > 3600)
            return;
        preferred_minutes = minutes;
        if (D.f_state == F_READY && D.f_minutes != minutes)
            D.f_minutes = minutes;
        saver_seconds = seconds;
        D.reduce_motion = *mo == '1';
        char reply[64];
        snprintf(reply, sizeof reply, "CONFIG %s\n", rev);
        send_line(reply);
        dirty = 1;
        return;
    }
    if (!strcmp(type, "LOCK")) { /* LOCK|1 shows the clock and keeps it until LOCK|0 */
        char *v = field(&save);
        if (v && (*v == '0' || *v == '1') && !v[1]) {
            int was = deck_locked;
            deck_locked = *v == '1';
            if (deck_locked && !was) { /* the host repeats the state; only a change acts */
                display_set(1);
                go(PAGE_AMBIENT, now);
            }
            dirty = 1;
        }
        return;
    }
    if (!strcmp(type, "M")) { /* M|state|duration_ms|cover_id|position_ms */
        char *st = field(&save), *du = field(&save), *ar = field(&save), *po = field(&save);
        if (!st || !du || !ar || !po)
            return;
        int state = !strcmp(st, "PLAY") ? M_PLAY : !strcmp(st, "PAUSE") ? M_PAUSE : !strcmp(st, "STOP") ? M_STOP : M_OFF;
        long dur = atol(du), pos = atol(po);
        if (dur < 0 || dur > 24L * 3600 * 1000 || pos < 0)
            return;
        D.m_state = state;
        D.m_dur = (int)dur;
        D.m_pos = (int)(pos > dur ? dur : pos);
        D.m_at = now;
        D.m_art = atoi(ar);
        dirty = 1;
        if (!ui_page_shown(PAGE_MUSIC)) { /* Spotify closed or idle: the music page leaves the row */
            if (before_ambient == PAGE_MUSIC)
                before_ambient = PAGE_START;
            if (D.page == PAGE_MUSIC)
                go(PAGE_START, now);
        }
        return;
    }
    if (!strcmp(type, "MT")) { /* MT|title|artist|album */
        char *t = field(&save), *a = field(&save), *al = field(&save);
        if (!t || !a || !al)
            return;
        copy(D.m_title, sizeof D.m_title, t);
        copy(D.m_artist, sizeof D.m_artist, a);
        copy(D.m_album, sizeof D.m_album, al);
        dirty = 1;
        return;
    }
    if (!strcmp(type, "ART")) { /* ART|slot|id|w|h|crc32: a cover is in SDRAM */
        char *f[5];
        for (int j = 0; j < 5; j++)
            if (!(f[j] = field(&save)))
                return;
        int slot = atoi(f[0]), id = atoi(f[1]);
        if ((slot != 0 && slot != 1) || id <= 0 || atoi(f[2]) != M_COVER || atoi(f[3]) != M_COVER)
            return;
        const volatile uint8_t *px = (const volatile uint8_t *)(ART_BASE + (uint32_t)slot * ART_SLOT_BYTES);
        if (crc32(px, M_COVER * M_COVER * 2) != strtoul(f[4], NULL, 10))
            return; /* torn or stale: keep the placeholder, the host sends it again */
        music_cover((const volatile uint16_t *)px, id);
        dirty = 1;
        return;
    }
    if (!strcmp(type, "G")) { /* G|page */
        char *v = field(&save);
        if (v && *v >= '0' && *v < '0' + PAGE_COUNT && !CLOCK_ONLY) {
            go(*v - '0', now);
            last_input = now;
        }
        return;
    }
    if (!strcmp(type, "FREEZE")) {
        char *v = field(&save);
        int ms = v ? atoi(v) : 0;
        freeze_until = now + (uint32_t)(ms < 0 ? 0 : ms > 20000 ? 20000 : ms);
        if (D.online && ms > 0)
            heartbeat = now; /* the host is busy reading, not gone; tick() allows for the freeze */
        return;
    }
    if (!strcmp(type, "SIM")) {
        char *f[5];
        for (int j = 0; j < 5; j++)
            if (!(f[j] = field(&save)))
                return;
        int ms = atoi(f[4]);
        if (ms < 0 || ms > 5000)
            return;
#define SIM_CLAMP(v, hi) ((v) < 0 ? 0 : (v) > (hi) ? (hi) : (v))
        sim_x0 = SIM_CLAMP(atoi(f[0]), W - 1);
        sim_y0 = SIM_CLAMP(atoi(f[1]), H - 1);
        sim_x1 = SIM_CLAMP(atoi(f[2]), W - 1);
        sim_y1 = SIM_CLAMP(atoi(f[3]), H - 1);
        sim_ms = ms;
        sim_start = now;
        sim_active = 1;
        return;
    }
}

static int animating(uint32_t now) {
    if (D.trans)
        return 1;
    if (D.page == PAGE_AMBIENT)
        return 1;
    if (D.pressed == 21 && (D.f_state == F_RUNNING || D.f_state == F_PAUSED))
        return 1;
    if (D.page == PAGE_START || D.page == PAGE_SESSIONS) {
        for (int i = 0; i < 4; i++) {
            if (D.fb[i].phase == FB_PENDING)
                return 1;
            if (D.fb[i].phase != FB_NONE && now - D.fb[i].since < 6200)
                return 1; /* to clear the feedback on time */
        }
        if (D.toast[0] && (int32_t)(D.toast_until - now) > -100)
            return 1;
    }
    if (D.page == PAGE_FOCUS && D.f_state == F_RUNNING)
        return 1;
    if (D.page == PAGE_MUSIC && D.m_state == M_PLAY)
        return 1;
    if (D.page == PAGE_FOCUS)
        for (int i = 0; i < 4; i++)
            if (D.fb[i].phase != FB_NONE && now - D.fb[i].since < 6200)
                return 1;
    return 0;
}

static void tick(uint32_t now) {
    sim_tick(now);
    if (D.online && (int32_t)(now - heartbeat) > 8000 && (int32_t)(now - freeze_until) > 8000) {
        D.online = 0;
        for (int i = 0; i < 4; i++)
            if (D.fb[i].phase == FB_PENDING)
                D.fb[i] = (Feedback){D.fb[i].token, now, FB_OFFLINE, "Mac getrennt", ""};
        go(PAGE_AMBIENT, now);
        dirty = 1;
    }
    for (int i = 0; i < 4; i++)
        if (D.fb[i].phase == FB_PENDING && now - D.fb[i].since > 30000) {
            D.fb[i].phase = FB_ERR;
            D.fb[i].since = now;
            strcpy(D.fb[i].title, "Keine Antwort");
            toast("Mac antwortet nicht", now);
            dirty = 1;
        }
    focus_tick(now);
    /* hold to finish: one second, visible as a filling bar */
    if (D.pressed == 21 && t_held && (D.f_state == F_RUNNING || D.f_state == F_PAUSED)) {
        int h = (int)(now - press_time);
        D.f_hold = h > 1000 ? 1000 : h;
        if (h >= 1000) {
            int was_break = D.f_break;
            focus_finish();
            if (was_break)
                end_break();
            else
                focus_start(now, 1);
            D.pressed = -1;
        }
    }
    rtc_tick(now);
    clock_tick(now);
    /* the clock takes over after a while, except from a finished block or from music that plays */
    if (D.page != PAGE_AMBIENT && saver_seconds && now - last_input >= (uint32_t)saver_seconds * 1000 &&
        !(D.page == PAGE_FOCUS && D.f_state == F_DONE) && !(D.page == PAGE_MUSIC && D.m_state == M_PLAY)) {
        go(PAGE_AMBIENT, now);
    }
    if (touch_ok && !sim_active && now - last_poll >= 10) {
        last_poll = now;
        poll_touch(now);
    }
    /* the clock and transitions at ~33 fps, other motion at 25 fps, static pages only on change;
       the clock without a sweeping hand only needs its seconds */
    uint32_t interval = D.trans || D.page == PAGE_AMBIENT ? 30 : 40;
    if (!D.trans && D.page == PAGE_AMBIENT && (D.face || D.reduce_motion))
        interval = 200;
    if (!D.trans && D.page == PAGE_MUSIC && D.reduce_motion)
        interval = 500; /* only the needle moves */
    if ((int32_t)(freeze_until - now) <= 0 && !(LTDC->SRCR & LTDC_SRCR_VBR) && (dirty || (animating(now) && now - last_frame >= interval))) {
        last_frame = now;
        present(now);
    }
}

/* Turn the minute on the deck's own count when the host's next line is late. */
static void clock_tick(uint32_t now) {
    char *c = D.clock;
    if ((rtc_valid && !D.online) || c[2] != ':' || now - b_minute_at < 60000)
        return;
    b_minute_at += 60000;
    int m = ((c[0] - '0') * 10 + c[1] - '0') * 60 + (c[3] - '0') * 10 + c[4] - '0' + 1;
    m %= 1440;
    snprintf(c, 6, "%02d:%02d", m / 60, m % 60);
    dirty = 1;
}

static void deck_init(void) {
    memset(&D, 0, sizeof D);
    D.pressed = -1;
    D.f_minutes = preferred_minutes;
    D.session_pages = 1;
    strcpy(D.clock, "--:--");
    D.page = PAGE_AMBIENT; /* until the Mac is there, only the clock */
    before_ambient = PAGE_START;
    for (int i = 0; i < 4; i++) {
        strcpy(D.tiles[i].state, "IDLE");
        strcpy(D.tiles[i].title, "…");
        D.tiles[i].hue = 255;
    }
    last_input = HAL_GetTick();
}

/* SDRAM defaults to device memory: uncached and strictly ordered. The frame buffers become normal
   write-through memory, so drawing reads hit the cache while the LTDC and the ST-LINK mailbox
   above them (outside this region) still see every write. */
static void mpu_init(void) {
    MPU_Region_InitTypeDef r = {0};
    HAL_MPU_Disable();
    r.Enable = MPU_REGION_ENABLE;
    r.Number = MPU_REGION_NUMBER0;
    r.BaseAddress = 0xC0000000u;
    r.Size = MPU_REGION_SIZE_2MB;
    r.AccessPermission = MPU_REGION_FULL_ACCESS;
    r.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    r.IsCacheable = MPU_ACCESS_CACHEABLE;
    r.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    r.TypeExtField = MPU_TEX_LEVEL0;
    r.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    HAL_MPU_ConfigRegion(&r);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

int main(void) {
    mpu_init();
    SCB_EnableICache();
    SCB_EnableDCache();
    HAL_Init();
    clock_init();
    HAL_DBGMCU_EnableDBGSleepMode();
    uart.Init.BaudRate = 115200;
    uart.Init.WordLength = UART_WORDLENGTH_8B;
    uart.Init.StopBits = UART_STOPBITS_1;
    uart.Init.Parity = UART_PARITY_NONE;
    uart.Init.Mode = UART_MODE_TX_RX;
    uart.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    uart.Init.OverSampling = UART_OVERSAMPLING_16;
    BSP_COM_Init(COM1, &uart);
    __HAL_UART_ENABLE_IT(&uart, UART_IT_RXNE);
    HAL_NVIC_SetPriority(USART1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    BSP_LCD_Init();
    BSP_LCD_LayerDefaultInit(0, LCD_FB_START_ADDRESS);
    BSP_LCD_SelectLayer(0);
    BSP_LCD_DisplayOn();
    LINK->magic = 0;
    LINK->pending = 0;
    LINK->produced = 0;
    __DMB();
    LINK->magic = LINK_MAGIC;
    link_ready = 1;
    touch_ok = BSP_TS_Init(480, 272) == TS_OK;
    deck_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    present(HAL_GetTick());
    rtc_init(); /* returns at once after a reset; the first power-up waits for the crystal */
    rtc_tick(HAL_GetTick());
    present(HAL_GetTick());
    send_line("HELLO DISCO-3\n");
    char line[120];
    size_t n = 0;
    int dropping = 0;
    for (;;) {
        static uint32_t last_mail;
        if (HAL_GetTick() - last_mail >= 4) {
            last_mail = HAL_GetTick();
            unsigned length = LINK->pending;
            if (length) {
                char input[120];
                if (length < sizeof input) {
                    for (unsigned i = 0; i < length; i++)
                        input[i] = LINK->input[i];
                    input[length] = 0;
                    process(input);
                }
                __DMB();
                LINK->pending = 0;
            }
        }
        if (overflow) {
            overflow = 0;
            dropping = 1;
        }
        while (tail != head) {
            uint8_t c = queue[tail];
            tail = (tail + 1) % sizeof(queue);
            if (c == '\n') {
                if (!dropping) {
                    line[n] = 0;
                    process(line);
                }
                n = 0;
                dropping = 0;
            } else if (c >= 32 && c != 127 && n < sizeof(line) - 1)
                line[n++] = c;
            else if (c != '\r')
                dropping = 1;
        }
        tick(HAL_GetTick());
        __WFI();
    }
}
