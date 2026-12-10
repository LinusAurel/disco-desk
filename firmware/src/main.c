#include "stm32746g_discovery.h"
#include "stm32746g_discovery_lcd.h"
#include "stm32746g_discovery_ts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CARDS 4
#define BG 0xff101518U
#define PANEL 0xff20282eU
#define WHITE 0xfff0f3f1U
#define MUTED 0xff9aa9aeU
#define ACCENT 0xff88dac4U
typedef struct {
    char label[22], state[9], detail[26];
    uint32_t token;
} Card;
static Card cards[CARDS];
static UART_HandleTypeDef uart;
static volatile uint16_t head, tail;
static volatile uint8_t overflow;
static uint8_t queue[1024];
static uint32_t heartbeat, last_poll, touch_count;
static int online, touch_ok, selected = -1;
static const char *names[] = {"Codex", "Claude Code", "Muse", "Aktion"};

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
static unsigned front, anim, frames;
static int page, before_sleep, timer_running, timer_minutes = 25, timer_left = 1500;
static int preferred_minutes = 25, saver_seconds = 120, scene_id, break_mode;
static int focus_done, cpu_pct = -1, dirty = 1, bank;
static uint32_t deadline, last_input, last_frame, press_time, pressed_token;
static char clock_text[6] = "--:--";
#include "graphics.inc"
#include "visual.inc"

static void present(void) {
    unsigned back = front ^ 1;
    surface = (uint32_t *)(LCD_FB_START_ADDRESS + back * FRAME_BYTES);
    paint();
    __DSB();
    LTDC_Layer1->CFBAR = (uint32_t)surface;
    LTDC->SRCR = LTDC_SRCR_VBR;
    front = back;
    frames++;
    dirty = 0;
}

static int slot(int x, int y) {
    x -= 10;
    y -= 47;
    if (x < 0 || y < 0 || x >= 460 || y >= 168 || x % 235 >= 225 || y % 87 >= 81)
        return -1;
    return (y / 87) * 2 + x / 235;
}

static void switch_bank(int delta) {
    if (!online)
        return;
    bank = (bank + delta + 4) % 4;
    for (int i = 0; i < 4; i++) {
        memset(&cards[i], 0, sizeof cards[i]);
        strcpy(cards[i].label, "...");
    }
    char out[] = "BANK 0\n";
    out[5] += (char)bank;
    send_line(out);
    dirty = 1;
}

static void gesture(int x, int y, int endx, int endy, uint32_t now) {
    int dx = endx - x, dy = endy - y;
    if (abs(dx) > 40 && abs(dx) * 5 > abs(dy) * 7) {
        page = (page + (dx < 0 ? 1 : 2)) % 3;
        return;
    }
    if (page == 0 && abs(dy) > 36 && abs(dy) > abs(dx)) {
        switch_bank(dy < 0 ? 1 : -1);
        return;
    }
    if (abs(dx) > 20 || abs(dy) > 20)
        return;
    if (page == 0 && y < 41 && endy < 41 && x < 320) {
        switch_bank(1);
        return;
    }
    if (y >= 221 && endy >= 221) {
        page = x / 160;
        return;
    }
    if (page == 0 && online) {
        int i = slot(x, y);
        if (i >= 0 && slot(endx, endy) == i && pressed_token) {
            char msg[40];
            snprintf(msg, sizeof msg, "TAP %d %lu\n", i, (unsigned long)pressed_token);
            send_line(msg);
        }
    } else if (page == 1 && y >= 145 && y <= 211) {
        if (x >= 10 && x <= 232) {
            if (timer_running) {
                timer_running = 0;
            } else {
                if (!timer_left)
                    timer_left = timer_minutes * 60;
                deadline = now + (uint32_t)timer_left * 1000;
                timer_running = 1;
                focus_done = 0;
            }
        } else if (x >= 245 && x <= 469) {
            if (focus_done && !break_mode) {
                break_mode = 1;
                timer_minutes = 5;
                timer_left = 300;
                focus_done = 0;
                timer_running = 1;
                deadline = now + 300000;
                return;
            }
            if (timer_running && now - press_time < 650)
                return;
            if (break_mode) {
                break_mode = 0;
                timer_minutes = preferred_minutes;
                timer_left = 0;
            }
            if (!timer_running && timer_left == timer_minutes * 60)
                timer_minutes = timer_minutes == preferred_minutes ? (preferred_minutes == 50 ? 25 : 50)
                                                                   : preferred_minutes;
            timer_running = focus_done = 0;
            timer_left = timer_minutes * 60;
        }
    } else if (page == 2 && y >= 152 && y <= 211) {
        before_sleep = 2;
        page = 3;
    }
}

static void poll_touch(uint32_t now) {
    static int held, wake, sx, sy, ex, ey;
    TS_StateTypeDef t = {0};
    if (BSP_TS_GetState(&t) != TS_OK)
        return;
    if (t.touchDetected) {
        if (t.touchX[0] >= W || t.touchY[0] >= H)
            return;
        ex = W - 1 - t.touchX[0];
        ey = H - 1 - t.touchY[0];
        last_input = now;
        if (!held) {
            sx = ex;
            sy = ey;
            press_time = now;
            held = 1;
            touch_count++;
            wake = (page == 3);
            if (wake)
                page = before_sleep;
            selected = (page == 0 && !wake) ? slot(ex, ey) : -1;
            pressed_token = selected >= 0 ? cards[selected].token : 0;
            dirty = 1;
        }
    } else if (held) {
        held = 0;
        selected = -1;
        last_input = now;
        if (!wake)
            gesture(sx, sy, ex, ey, now);
        dirty = 1;
    }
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
static void process(char *line) {
    if (!strcmp(line, "CAPTURE")) {
        capture();
        return;
    }
    if (!strcmp(line, "PING")) {
        char msg[120];
        snprintf(msg, sizeof msg, "DECK 2 LCD=%08lx TOUCH=%d TAPS=%lu PAGE=%d FRAMES=%u BANK=%d\n",
                 (unsigned long)LTDC->GCR, touch_ok, (unsigned long)touch_count, page, frames, bank);
        send_line(msg);
        return;
    }
    char *save = NULL, *type = strtok_r(line, "|", &save);
    if (!type)
        return;
    if (!strcmp(type, "SYS")) {
        char *clock = strtok_r(NULL, "|", &save), *cpu = strtok_r(NULL, "|", &save);
        if (!clock || strlen(clock) != 5 || clock[2] != ':' || !cpu)
            return;
        int load = atoi(cpu);
        if (strcmp(clock_text, clock) || load != cpu_pct)
            dirty = 1;
        memcpy(clock_text, clock, 6);
        cpu_pct = load >= 0 && load <= 100 ? load : -1;
        return;
    }
    if (!strcmp(type, "SHOW")) {
        char *v = strtok_r(NULL, "|", &save);
        if (!v || strlen(v) != 1 || *v < '0' || *v > '3')
            return;
        if (page != 3)
            before_sleep = page;
        page = *v - '0';
        selected = -1;
        last_input = HAL_GetTick();
        dirty = 1;
        return;
    }
    if (!strcmp(type, "CONFIG")) {
        char *a = strtok_r(NULL, "|", &save), *b = strtok_r(NULL, "|", &save),
             *revision = strtok_r(NULL, "|", &save);
        if (!a || !b || !revision || strlen(revision) > 36)
            return;
        char *ambient = strtok_r(NULL, "|", &save);
        int minutes = atoi(a), seconds = atoi(b);
        if (ambient && *ambient >= '0' && *ambient <= '2')
            scene_id = *ambient - '0';
        if (!(minutes == 15 || minutes == 25 || minutes == 45 || minutes == 50) ||
            !(seconds == 0 || seconds == 30 || seconds == 60 || seconds == 120 || seconds == 300))
            return;
        if (preferred_minutes != minutes && !timer_running && timer_left == timer_minutes * 60) {
            timer_minutes = minutes;
            timer_left = minutes * 60;
            dirty = 1;
        }
        preferred_minutes = minutes;
        saver_seconds = seconds;
        char reply[56];
        snprintf(reply, sizeof reply, "CONFIG %s\n", revision);
        send_line(reply);
        return;
    }
    if (strcmp(type, "CARD"))
        return;
    char *f[6];
    for (int j = 0; j < 6; j++) {
        f[j] = strtok_r(NULL, "|", &save);
        if (!f[j])
            return;
    }
    int i = atoi(f[0]);
    if (i < 0 || i > 3 || atoi(f[4]) != bank)
        return;
    Card c = {0};
    snprintf(c.state, sizeof c.state, "%.8s", f[1]);
    snprintf(c.label, sizeof c.label, "%.21s", f[2]);
    snprintf(c.detail, sizeof c.detail, "%.25s", f[3]);
    c.token = strtoul(f[5], NULL, 10);
    if (memcmp(&cards[i], &c, sizeof c) || !online)
        dirty = 1;
    cards[i] = c;
    heartbeat = HAL_GetTick();
    online = 1;
    char msg[40];
    snprintf(msg, sizeof msg, "ACK %d %lu\n", i, (unsigned long)c.token);
    send_line(msg);
}
int main(void) {
    SCB_EnableICache();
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
    for (int i = 0; i < CARDS; i++)
        snprintf(cards[i].label, sizeof cards[i].label, "%s", names[i]);
    last_input = HAL_GetTick();
    present();
    send_line("HELLO DISCO-2\n");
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
            } else if (c >= 32 && c < 127 && n < sizeof(line) - 1)
                line[n++] = c;
            else if (c != '\r')
                dropping = 1;
        }
        uint32_t now = HAL_GetTick();
        if (online && now - heartbeat > 15000) {
            online = 0;
            strcpy(clock_text, "--:--");
            cpu_pct = -1;
            dirty = 1;
        }
        if (timer_running) {
            int32_t ms = (int32_t)(deadline - now);
            int left = ms <= 0 ? 0 : (ms + 999) / 1000;
            if (left != timer_left) {
                timer_left = left;
                if (page == 1)
                    dirty = 1;
            }
            if (!left) {
                timer_running = 0;
                focus_done = 1;
                if (break_mode) {
                    break_mode = 0;
                    timer_minutes = preferred_minutes;
                    timer_left = timer_minutes * 60;
                    focus_done = 0;
                }
                page = 1;
                last_input = now;
                send_line("FOCUS DONE\n");
                dirty = 1;
            }
        }
        if (page != 3 && !(timer_running && page == 1) && saver_seconds &&
            now - last_input >= (uint32_t)saver_seconds * 1000) {
            before_sleep = page;
            page = 3;
            dirty = 1;
        }
        if (touch_ok && now - last_poll >= 12) {
            last_poll = now;
            poll_touch(now);
        }
        if (now - last_frame >= 50 && !(LTDC->SRCR & LTDC_SRCR_VBR) &&
            (dirty || ((page == 3 || (page == 0 && online)) && anim != now / 100))) {
            last_frame = now;
            anim = now / 100;
            present();
        }
        __WFI();
    }
}
