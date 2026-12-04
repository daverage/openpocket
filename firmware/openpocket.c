/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket X — Milestone 1 (boot + screen) — Donner Pocket X.
 * SCREEN (reverse-engineered from the stock firmware): SOFTWARE SPI on PORT B
 *   CS = PB1, D/C = PB5, CLK = PB6, DO = PB7   (PC7 is not the screen's: the button lights' enable, px_leds.h)
 * (the FM-1 used port C: that was the cause of the black screen.)
 * Init sequence + 40-line offset: taken verbatim from the Pocket X firmware.
 * Safety net: 2 failed boots -> UBOOT (re-flashable), + backup fm1-1.bin.
 */
#include <stdint.h>
#define AUDIO_PROBE 0      /* 1 = audio test (find IN/OUT on the I2S) instead of the UI */
#define DSP_CPU1 1         /* 1 = DSP engine on the 2nd core (automatic fallback to CPU0 on trouble) */
#if DSP_CPU1 && !AUDIO_PROBE
#define FM1_CPU1 1         /* fm1_irq.h hands 2nd-core faults to fm1_cpu1.h */
#define FM1_CPU1_FALLBACK 1
#else
#undef DSP_CPU1
#define DSP_CPU1 0
#endif
#define FELUCCA_ID "FM-1_900"
#include "fm1_time.h"
#ifdef OP_IRQSTAT
#include "px_irqstat.h"   /* research: what TIMER5 (USB, prio 4) costs the audio interrupt (prio 3) */
#endif
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_clock.h"     /* v106: the system clock at 396 MHz (OP_CPU_MULT); the clock probe test build shows the registers */
#include "fm1_guard.h"
#if DSP_CPU1
#include "fm1_cpu1.h"
#endif
#include "font8x8.h"
#include "libc.c"           /* memset / memcpy / memcmp (felucca-bsp, MPL-2.0): also used by the JieLi I2S driver */

/* ---- GPIO port B/C (base 0x50000 + port*0x40 ; OUT +0x00, DIR +0x08 ; DIR 0=output) ---- */
#define PB_OUT (*(volatile uint32_t *)0x50040u)
#define PB_DIR (*(volatile uint32_t *)0x50048u)
#define PC_OUT (*(volatile uint32_t *)0x50080u)
#define PC_DIR (*(volatile uint32_t *)0x50088u)
#define CS  (1u << 1)   /* PB1 */
#define DC  (1u << 5)   /* PB5 */
#define CLK (1u << 6)   /* PB6 */
#define DO  (1u << 7)   /* PB7 */
#define PC7 (1u << 7)

#define PX_ROW_OFFSET 0u
#define C(c) ((uint16_t)(((c) >> 8) | ((c) << 8)))
enum { RED=0xF800, GRN=0x07E0, BLU=0x001F, WHT=0xFFFF, BLK=0x0000, CYN=0x07FF, YEL=0xFFE0, ORG=0xFD20 };

extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _rt_start[], _rt_end[], _rt_load[], _bss_hi_start[], _bss_hi_end[], _pool_tail_start[], _pool_tail_end[],
                _bss_lo_start[], _bss_lo_end[];
static volatile struct { uint32_t magic, pending, failed; } guard __attribute__((section(".noinit")));

static uint32_t ms_now(void) { return (uint32_t)(fm1_ticks() / (FM1_TICKS_PER_US * 1000u)); }

/* ---- screen link: HARDWARE SPI1 + DMA (LCD_HW 1) or software SPI (LCD_HW 0, the old code, fallback) ----
 * PB6 = SPI1_CLK(A), PB7 = SPI1_DO(A) per the AC791x datasheets in the JieLi SDK; IOMAP_CON1 bit 4 = 0 -> group A
 * (as in the SDK's SPI1_PLATFORM_DATA). PB5 (D/C) stays a GPIO, like the FM-1's D/C on the group B DI pin.
 * SPI1 registers and CON = 0x4021 setting: Felucca's screen driver (bsp/boards/fm1/fm1_lcd_hw.h). */
#ifndef LCD_HW
#define LCD_HW 1
#endif
#define LCD_BAUD 2u                     /* SPI1 clock = LSB / (BAUD + 1): 66 MHz / 3 = 22 MHz at v106's 396 MHz (60 / 3 = 20 at 360) */
#if LCD_HW
#define LSPI_CON  (*(volatile uint32_t *)0x11D00u)
#define LSPI_BAUD (*(volatile uint32_t *)0x11D04u)
#define LSPI_BUF  (*(volatile uint32_t *)0x11D08u)
#define LSPI_ADR  (*(volatile uint32_t *)0x11D0Cu)
#define LSPI_CNT  (*(volatile uint32_t *)0x11D10u)
#define IOMAP_CON1 (*(volatile uint32_t *)0x51020u)
static uint32_t lcd_timeouts;
static int lspi_busy;                   /* a DMA transfer is in progress */
static void lspi_wait(void)
{
    uint32_t n;
    if (!lspi_busy) return;
    for (n = 0; n < 2000000u && !(LSPI_CON & 0x8000u); n++) ;
    if (n == 2000000u) lcd_timeouts++;
    LSPI_CON |= 0x4000u;                /* clear the done flag */
    lspi_busy = 0;
}
static void lspi_init(void)
{
    IOMAP_CON1 &= ~0x10u;               /* SPI1 on group A: PB6/PB7 */
    LSPI_CON = 0x4021u;
    LSPI_BAUD = LCD_BAUD;
    lspi_busy = 0;
}
static inline void spi_byte(uint8_t b)  /* one byte, blocking */
{
    lspi_wait();
    LSPI_CON |= 0x4000u;
    LSPI_BUF = b;
    lspi_busy = 1;
    lspi_wait();
}
static void lspi_dma(const void *p, uint32_t n)   /* start n bytes from RAM (does not wait) */
{
    lspi_wait();
    LSPI_CON |= 0x4000u;
    LSPI_ADR = (uint32_t)(uintptr_t)p;
    LSPI_CNT = n;
    lspi_busy = 1;
}
#else
static inline void spi_byte(uint8_t b)
{
    int i;
    for (i = 0; i < 8; i++) {
        if (b & 0x80u) PB_OUT |= DO; else PB_OUT &= ~DO;
        PB_OUT &= ~CLK;
        PB_OUT |= CLK;             /* rising edge */
        b = (uint8_t)(b << 1);
    }
    PB_OUT &= ~CLK;
}
#endif
static void lcd_cmd(uint8_t c, const uint8_t *data, uint32_t n)
{
    PB_OUT &= ~CS;                 /* select */
    PB_OUT &= ~DC;                 /* command */
    spi_byte(c);
    if (n) {
        uint32_t i;
        PB_OUT |= DC;              /* data */
        for (i = 0; i < n; i++) spi_byte(data[i]);
    }
    PB_OUT |= CS;                  /* deselect */
}

static const uint8_t PX_INIT[] = {   /* EXACT sequence from the Pocket X firmware (21 commands) */
    0x01,0, 0x11,0,
    0x2A,4, 0x00,0x00,0x00,0xEF,
    0x2B,4, 0x00,0x28,0x01,0x17,
    0xB2,5, 0x0C,0x0C,0x0C,0x00,0x33,
    0x20,0,
    0xB7,1, 0x56, 0xBB,1, 0x18, 0xC0,1, 0x2C,
    0xC2,1, 0x01, 0xC3,1, 0x1F, 0xC4,1, 0x20, 0xC6,1, 0x0F,
    0xD0,2, 0xA6,0xA1,
    0xE0,14, 0xD0,0x0D,0x14,0x0B,0x0B,0x07,0x3A,0x44,0x50,0x08,0x13,0x13,0x2D,0x32,
    0xE1,14, 0xD0,0x0D,0x14,0x0B,0x0B,0x07,0x3A,0x44,0x50,0x08,0x13,0x13,0x2D,0x32,
    0x36,1, 0x00, 0x3A,1, 0x55, 0xE7,1, 0x00,
    0x51,1, 0xFF,                  /* max brightness */
    0x21,0, 0x29,0,                /* INVON, DISPON */
};
static void lcd_init(void)
{
    const uint8_t *p = PX_INIT, *end = PX_INIT + sizeof PX_INIT;
    PB_DIR &= ~(CS | DC | CLK | DO);   /* outputs */
    PC_DIR &= ~PC7;
    PB_OUT |= CS; PB_OUT &= ~CLK;      /* CS high, CLK low */
    PC_OUT |= PC7;                     /* PC7 high: the button lights off (their enable, low = on: px_leds.h) */
#if LCD_HW
    lspi_init();
#endif
    fm1_delay_ms(50);
    while (p < end) {
        uint8_t cmd = *p++, len = *p++;
        lcd_cmd(cmd, p, len);
        p += len;
        if (cmd == 0x01) fm1_delay_ms(150);
        else if (cmd == 0x11) fm1_delay_ms(120);
    }
}
/* DMA pixel buffers (2: fill one while the other is being sent) */
#define LBUF_PX 1024u
#if LCD_HW
static uint8_t lbuf[2][LBUF_PX * 2u] __attribute__((aligned(4)));
static uint32_t lb_i;
#endif
static uint32_t lb_n;
/* filled rectangle (16-bit coords + 40-line offset) */
static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t rgb)
{
    if (w == 0u || h == 0u || x >= 240u || y >= 240u) return;   /* v23: a negative size (huge unsigned) used to */
    if (x + w > 240u) w = 240u - x;                            /* stream 4 billion pixels = black screen forever */
    if (y + h > 240u) h = 240u - y;
    uint8_t a[4]; uint32_t i, yo = y + PX_ROW_OFFSET, x1 = x + w - 1u, y1 = yo + h - 1u, px = w * h;
    uint16_t sw = rgb;   /* sent high byte first, no swap */
    a[0]=(uint8_t)(x>>8);  a[1]=(uint8_t)x;  a[2]=(uint8_t)(x1>>8); a[3]=(uint8_t)x1;  lcd_cmd(0x2A,a,4);
    a[0]=(uint8_t)(yo>>8); a[1]=(uint8_t)yo; a[2]=(uint8_t)(y1>>8); a[3]=(uint8_t)y1;  lcd_cmd(0x2B,a,4);
    PB_OUT &= ~CS; PB_OUT &= ~DC; spi_byte(0x2C); PB_OUT |= DC;   /* RAMWR, then data */
#if LCD_HW
    {   /* one buffer filled with the colour, resent as many times as needed (constant contents) */
        uint8_t *b = lbuf[0];
        uint32_t fill = px < LBUF_PX ? px : LBUF_PX;
        for (i = 0; i < fill; i++) { b[2u * i] = (uint8_t)(sw >> 8); b[2u * i + 1u] = (uint8_t)sw; }
        while (px) {
            uint32_t n = px < LBUF_PX ? px : LBUF_PX;
            lspi_dma(b, n * 2u);
            px -= n;
            fm1_wdt_feed();
        }
        lspi_wait();
    }
#else
    for (i = 0; i < px; i++) {
        spi_byte((uint8_t)(sw >> 8));
        spi_byte((uint8_t)sw);
        if ((i & 0x3FFu) == 0) fm1_wdt_feed();   /* feed the watchdog during large fills */
    }
#endif
    PB_OUT |= CS;
}

/* ================= OpenPocket UI (on-device sound editor) ================= */
/* palette (RGB565) matching the simulator: dark background + orange accent */
enum { UI_BG=0x0841, UI_PANEL=0x18E3, UI_SEL=0xFB00, UI_ACC=0xFD20,
       UI_TXT=0xEF7D, UI_DIM=0x8410, UI_OK=0x4E6B, UI_OFF=0x2124 };

/* write window + pixel stream (CS stays low between pixels) */
static void lcd_win(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint8_t a[4]; uint32_t yo=y+PX_ROW_OFFSET, x1=x+w-1u, y1=yo+h-1u;
    a[0]=(uint8_t)(x>>8);a[1]=(uint8_t)x;a[2]=(uint8_t)(x1>>8);a[3]=(uint8_t)x1; lcd_cmd(0x2A,a,4);
    a[0]=(uint8_t)(yo>>8);a[1]=(uint8_t)yo;a[2]=(uint8_t)(y1>>8);a[3]=(uint8_t)y1; lcd_cmd(0x2B,a,4);
    PB_OUT &= ~CS; PB_OUT &= ~DC; spi_byte(0x2C); PB_OUT |= DC;
    lb_n = 0;
}
#if LCD_HW
static void lb_flush(void)
{
    if (!lb_n) return;
    lspi_dma(lbuf[lb_i], lb_n * 2u);    /* waits for the previous transfer (the other buffer), then starts this one */
    lb_i ^= 1u; lb_n = 0;
}
static inline void lcd_px(uint16_t c)
{
    uint8_t *p = &lbuf[lb_i][lb_n * 2u];
    p[0] = (uint8_t)(c >> 8); p[1] = (uint8_t)c;
    if (++lb_n == LBUF_PX) lb_flush();
}
static inline void lcd_end(void){ lb_flush(); lspi_wait(); PB_OUT |= CS; }
#else
static inline void lcd_px(uint16_t c){ spi_byte((uint8_t)(c>>8)); spi_byte((uint8_t)c); }
static inline void lcd_end(void){ PB_OUT |= CS; }
#endif

#include "ui_text.h"                    /* anti-aliased text (Inter), rounded boxes */

/* one character (scale sx,sy), fg on bg */
static void lcd_char(uint32_t x, uint32_t y, char ch, uint16_t fg, uint16_t bg, uint32_t s)
{
    if (ch < 0x20 || ch > 0x7E) ch = ' ';
    const uint8_t *g = FONT8X8[ch - 0x20];
    lcd_win(x, y, 8u*s, 8u*s);
    for (uint32_t row=0; row<8u; row++)
        for (uint32_t ry=0; ry<s; ry++)
            for (uint32_t col=0; col<8u; col++) {
                uint16_t c = (g[row] & (0x80u>>col)) ? fg : bg;
                for (uint32_t rx=0; rx<s; rx++) lcd_px(c);
            }
    lcd_end();
}
static void lcd_text(uint32_t x, uint32_t y, const char *str, uint16_t fg, uint16_t bg, uint32_t s)
{
    while (*str) { lcd_char(x, y, *str++, fg, bg, s); x += 8u*s; }
}
/* ---- preset: the v2 engine's struct (engine/px_dsp.h), edited directly by the UI ---- */
#include "px_dsp.h"
#include "px_midi.h"                    /* MIDI map and settings (docs/MIDI.md) */
static px_preset_t PRESET;
static uint32_t cur_preset = 0;
static uint32_t master_vol = 80;        /* 0..100, follows the MASTER knob (ADC channel 2) */
static void st_get(uint32_t k, px_preset_t *p);   /* px_store.h: the saved preset of slot k, else the factory one */
static uint8_t preset_new;                             /* v40.3: a preset was loaded: the sound follows at once */
static uint8_t ui_fs = 0xFFu;                          /* v48: the footswitches' assignment beside PRESET (ui.h, px_store.h) */
static uint8_t st_fs_of(uint32_t k);
#if AUDIO_PROBE
static void load_preset(uint32_t i) { st_get(i, &PRESET); ui_fs = st_fs_of(i); preset_new = 1; }
#else
static void st_gs_of(uint32_t k, uint8_t *out);
static uint8_t st_mode_of(uint32_t k);                 /* v100: the preset's saved footswitch mode (px_store.h) */
static void load_preset(uint32_t i);                   /* (defined after ui.h: it loads the gestures too, ui_gs) */
#endif

#if AUDIO_PROBE
void fm1_timer5_irq(void) { }
#endif
#if !AUDIO_PROBE
void op_audio_irq(void) { }           /* internal DAC: not used by the Pocket X */
#endif
/* readable crash screen: vector, PC, return address, bus error register — then reboot */
static void hex8(char *b, uint32_t v){ static const char H[]="0123456789ABCDEF";
    for (int i=0;i<8;i++) b[i]=H[(v>>(28-4*i))&15u]; b[8]=0; }
static void fm1_fault(const fm1_crash_t *c)
{
#ifdef OP_WDTEXC   /* research: no screen, no waits. OP_WDTTEST 2: stall here on purpose, to see whether the hardware watchdog still resets */
    (void)c;
#if defined(OP_WDTTEST) && OP_WDTTEST == 2
    for (;;) { }
#else
    *(volatile uint32_t *)0x10000u |= 1u << 4;           /* the CPU reset, as the double-fault path */
    for (;;) { }
#endif
#else
    char h[9];
    lcd_rect(0,0,240,240,RED);
    lcd_text(8,8,"CRASH",WHT,RED,2);
    lcd_text(8,40,"VEC",WHT,RED,1); hex8(h,c->vec);  lcd_text(64,40,h,WHT,RED,1);
    lcd_text(8,56,"PC", WHT,RED,1); hex8(h,c->pc);   lcd_text(64,56,h,WHT,RED,1);
    lcd_text(8,72,"RETS",WHT,RED,1);hex8(h,c->rets); lcd_text(64,72,h,WHT,RED,1);
    lcd_text(8,88,"DBG",WHT,RED,1); hex8(h,c->dbg);  lcd_text(64,88,h,WHT,RED,1);
    lcd_text(8,104,"EMU",WHT,RED,1);hex8(h,c->emu);  lcd_text(64,104,h,WHT,RED,1);
    lcd_text(8,136,"Take a photo :)",WHT,RED,1);
    for (int i=0;i<6;i++){ fm1_wdt_feed(); fm1_delay_ms(1000); }
    fm1_reboot();
#endif
}

/* ---- Inputs: rotary encoder (PC0/PC1) + push button (PA2) ----
 * Reverse-engineered from the stock firmware (timer ISR reading PC_IN & 0x3). */
#define PA_IN   (*(volatile uint32_t *)0x50004u)
#define PA_DIR  (*(volatile uint32_t *)0x50008u)
#define PA_DIE  (*(volatile uint32_t *)0x5000Cu)
#define PA_PU   (*(volatile uint32_t *)0x50010u)
#define PB_IN   (*(volatile uint32_t *)0x50044u)
#define PB_DIE  (*(volatile uint32_t *)0x5004Cu)
#define PB_PU   (*(volatile uint32_t *)0x50050u)
#define PC_IN   (*(volatile uint32_t *)0x50084u)
#define PC_DIR  (*(volatile uint32_t *)0x50088u)
#define PC_DIE  (*(volatile uint32_t *)0x5008Cu)
#define PC_PU   (*(volatile uint32_t *)0x50090u)
#define PC_PD   (*(volatile uint32_t *)0x50094u)
/* port H (index 7): declared by Felucca and read by the stock firmware. NO port D on this chip. */
#define PH_IN   (*(volatile uint32_t *)0x501C4u)
#define PH_DIE  (*(volatile uint32_t *)0x501CCu)
#define PH_PU   (*(volatile uint32_t *)0x501D0u)
#define PH_DIR  (*(volatile uint32_t *)0x501C8u)
#define ENC_MASK 0x3u      /* PC0=A, PC1=B */
#ifndef OP_VERSION_NUM                  /* a test channel build (firmware/build.sh, OP_CHANNEL) sets its own number and tag */
#define OP_VERSION_NUM "106"  /* the system clock at 396 MHz (was 360) */
#define OP_BUILD_NUM "1005"   /* v100: the build is 900 + the version; from v100 on it no longer reads "9" + the version */
#endif
#ifndef OP_TAG
#define OP_TAG ""
#endif
#ifndef OP_GUARD_STACK      /* hardware stack-limit guard (fm1_guard.h). build.sh turns it off for the Bluetooth test image, */
#define OP_GUARD_STACK 1    /* whose task stacks (ble_os.c) lie outside [_ustack_lo, _sstack_top]; app.ld checks this at link time */
#endif
#define OP_VERSION "v" OP_VERSION_NUM OP_TAG   /* shown at boot: changes with every released build */
#define PROBE 0            /* 1 = GPIO diagnostic: shows the pins that change at the bottom */
#define ADC_PROBE 0        /* 1 = ADC diagnostic: shows the channels that move at the bottom (C2:512) */
#define LED_PROBE 0        /* 1 = LED map (issue #8, led_probe.h): the knob picks a bit of the lights' 595, it blinks; no sound */
#define PA_PD   (*(volatile uint32_t *)0x50014u)

/* ---- Controls mapped on the real pedal (diagnostic) ----
 * "pressed" = differs from the idle state captured at boot (works whatever the polarity) */
#define PA_FX     (1u<<0)
#define PA_HOME   (1u<<1)
#define PA_FS_UP  (1u<<2)              /* right footswitch ▲ */
#define PA_FS_DN  (1u<<3)              /* left footswitch ▼ */
#define PH_PUSH   ((1u<<4)|(1u<<6))    /* PARA knob push */
#define PH_MOD    ((1u<<7)|(1u<<8))
#define PH_AMP    (1u<<9)
#define PA_KNOWN  (PA_FX|PA_HOME|PA_FS_UP|PA_FS_DN)
#define PH_KNOWN  (PH_PUSH|PH_MOD|PH_AMP)
#define PA_MASTER (1u<<10)             /* MASTER knob = analog pot on PA10 */

static uint32_t base_pa, base_ph;      /* idle state */

static void input_init(void)
{
    PC_DIR |= ENC_MASK; PC_DIE |= ENC_MASK; PC_PU |= ENC_MASK;   /* encoder */
    PA_DIR |= PA_KNOWN; PA_DIE |= PA_KNOWN; PA_PU |= PA_KNOWN;   /* confirmed buttons */
    PH_DIR |= PH_KNOWN; PH_DIE |= PH_KNOWN; PH_PU |= PH_KNOWN;
#if PROBE
    /* unknown pins: digital input + pull-up only (direction left untouched) */
    PA_DIE |= 0xFFFFu; PA_PU |= 0xFFFFu;
    PC_DIE |= 0xFF7Cu; PC_PU |= 0xFF7Cu;                       /* except PC0/1 (encoder), PC7 (screen) */
    PH_DIE |= 0xFFFFu; PH_PU |= 0xFFFFu;
    PB_DIE |= 0xFF1Du; PB_PU |= 0xFF1Du;                       /* except PB1/5/6/7 (screen) */
#endif
    PC_DIR &= ~PC7; PC_OUT |= PC7;      /* PC7, the button lights' enable: high = off until px_leds.h turns them on */
    PC_DIR |= 1u << 9; PC_DIE &= ~(1u << 9); PC_PU &= ~(1u << 9); PC_PD &= ~(1u << 9);   /* PC9: the battery divider (analog) */
}
static void input_baseline(void)
{
    fm1_delay_ms(30);                   /* let the pull-ups settle */
    base_pa = PA_IN & 0xFFFFu; base_ph = PH_IN & 0xFFFFu;
}

#if PROBE
/* 16-pins/port diagnostic: shows the NAME of the pins that change (e.g. "PA12 PH4"). "--" = none. */
static uint32_t probe_base[4], probe_prev[4], probe_t = 0;
static const uint32_t PROBE_MASK[4] = { 0xFFFFu, 0xFF1Du, 0xFF7Cu, 0xFFFFu };
static void probe_capture(void)
{
    probe_base[0]=PA_IN&0xFFFFu; probe_base[1]=PB_IN&0xFFFFu; probe_base[2]=PC_IN&0xFFFFu; probe_base[3]=PH_IN&0xFFFFu;
    for (int i=0;i<4;i++) probe_prev[i]=0xFFFFFFFFu;
}
static void probe_line(uint32_t now)
{
    uint32_t v[4] = { PA_IN&0xFFFFu, PB_IN&0xFFFFu, PC_IN&0xFFFFu, PH_IN&0xFFFFu };
    int same = 1; for (int i=0;i<4;i++) if (v[i]!=probe_prev[i]) same = 0;
    if (same && (now - probe_t) < 400u) return;
    for (int i=0;i<4;i++) probe_prev[i]=v[i];
    probe_t = now;
    char s[40]; int n = 0; static const char PN[4] = {'A','B','C','H'};
    for (int p = 0; p < 4 && n < 33; p++) {
        uint32_t d = (v[p] ^ probe_base[p]) & PROBE_MASK[p];
        for (int b = 0; b < 16 && n < 33; b++)
            if (d & (1u << b)) {
                s[n++]='P'; s[n++]=PN[p];
                if (b >= 10) { s[n++]='1'; s[n++]=(char)('0'+b-10); } else s[n++]=(char)('0'+b);
                s[n++]=' ';
            }
    }
    if (!n) { s[n++]='-'; s[n++]='-'; }
    s[n] = 0;
    lcd_rect(0,224,240,16,UI_PANEL);
    lcd_text(6,228,s,UI_ACC,UI_PANEL,1);
}
#endif

/* ---- Analog inputs (SARADC) ----
 * Felucca's driver (MPL-2.0, same chip). DO NOT call fm1_adc_init():
 * it switches PB1/PB6 to analog, and on the Pocket X those are screen pins. */
#include "fm1_adc.h"
#define ADC_CH_MASTER 2      /* MASTER knob (PA10): 0..1023 */
#define ADC_CH_KEYS   9      /* analog keypad: CAB ~617, DLY ~706, REV ~788 (measured) */
enum { KEY_NONE = 0, KEY_CAB, KEY_DLY, KEY_REV };
static int32_t keys_idle = -1;
static void adc_pins_analog(void)
{   /* PA7/PA8 (possible analog keypad), PA10 (MASTER): analog inputs, no pull */
    uint32_t m = (1u<<7) | (1u<<8) | PA_MASTER;
    PA_DIE &= ~m; PA_PU &= ~m; PA_PD &= ~m; PA_DIR |= m;
}
/* "clean" ADC read: a 1st conversion is discarded (the sampling capacitor still holds
 * the previous channel's voltage — ghosting), then the real one */
static int32_t adc_read2(uint32_t ch)
{
    (void)fm1_adc_read(ch);
    return fm1_adc_read(ch);
}

/* ---- battery (v37): as the stock firmware reads it. On the Pocket X the chip's own VBAT pin is a regulated 3.3 V (it
 * reads 3.31 V charged or not, on USB or not: v36 read it, so the gauge never moved) and its 5 V input is not the USB's.
 * The cell is on PC9 (ADC channel 8) through a 1:2 divider: PocketX_016 (f_02026f60, adc_get_value(8) = f_02025682;
 * BlackBox the same) maps raw 528 and below to 0 %, 636 and above to 100 %, (raw x 100 - 52700) / 109 between, on an
 * average of 300 readings. PC9 is an analog input (input_init). Only the ADC: nothing analog is switched (the PMU test bus
 * readings of the first v37 builds are gone). */
static int bat_mv, bat_usb_mv;         /* last readings (0: none); bat_usb_mv stays 0 (no USB sense found yet) */
static int32_t bat_raw[5] = {-1, -1, -1, -1, -1};   /* the tuner page's raw line: PC9, 0x16A10 bit 16, overruns, clips, peak */
static int bat_pct = -1;               /* the gauge (-1: no reading) */
static int32_t bat_c9q;                /* PC9 smoothed, x4 */
static void bat_read(void)
{
    int32_t c9 = 0, n = 0;
    (void)fm1_adc_read(8u);                             /* (the sampling capacitor still holds the last channel) */
    for (int k = 0; k < 8; k++) { int32_t v = fm1_adc_read(8u); if (v >= 0) { c9 += v; n++; } }
    c9 = n ? c9 / n : -1;
    bat_raw[0] = c9;
    bat_raw[1] = (int32_t)((*(volatile uint32_t *)0x16A10u >> 16) & 1u);   /* (stock reads it beside the gauge: charging?) */
    if (c9 < 100) { bat_mv = 0; bat_pct = -1; bat_c9q = 0; return; }   /* no divider there: no gauge */
    bat_c9q = bat_c9q ? (bat_c9q * 3 + c9 * 4) / 4 : c9 * 4;   /* a little smoothing */
    int r = (int)(bat_c9q / 4);
    bat_pct = r > 635 ? 100 : r < 528 ? 0 : (r * 100 - 52700) / 109;
    bat_mv = r * 6600 / 1023;                           /* the cell, roughly (3.3 V reference, 1:2): for the tuner page */
}
#define KEY_DEBUG 0          /* 1 = shows the raw value of channel 9 at the bottom right (K####) */
/* identifies the analog keypad button by the nearest value (±42 window),
 * independent of the idle state */
static int keys_decode(int32_t v)
{
    static const int32_t REF[3] = { 617, 706, 788 };   /* CAB, DLY, REV */
    if (v < 0) return KEY_NONE;
    int best = -1; int32_t bd = 100000;
    for (int i = 0; i < 3; i++) { int32_t e = v - REF[i]; if (e < 0) e = -e; if (e < bd) { bd = e; best = i; } }
    return (bd <= 42) ? best + 1 : KEY_NONE;
}
static void keys_capture_idle(void)
{
    fm1_delay_ms(20);
    keys_idle = fm1_adc_read(ADC_CH_KEYS);
    /* if a button was held at boot (value close to a button's), assume idle is 1023 */
    static const int32_t REF[3] = { 617, 706, 788 };
    for (int i = 0; i < 3 && keys_idle >= 0; i++) {
        int32_t e = keys_idle - REF[i]; if (e < 0) e = -e;
        if (e <= 45) { keys_idle = 1023; break; }
    }
}
#if ADC_PROBE
#define ADC_NCH 16
static int32_t adc_base[ADC_NCH];
static uint32_t adc_t = 0;
static char adc_last[40];
static int adc_skip(uint32_t ch) { return ch == 3u || ch == 4u; }   /* PB1/PB6 = screen */
static void adc_capture(void)
{
    fm1_delay_ms(20);
    for (uint32_t ch = 0; ch < ADC_NCH; ch++) adc_base[ch] = adc_skip(ch) ? -1 : fm1_adc_read(ch);
    adc_last[0] = 0;
}
static void adc_line(uint32_t now)
{
    if (now - adc_t < 150u) return;
    adc_t = now;
    char s[40]; int n = 0;
    for (uint32_t ch = 0; ch < ADC_NCH && n <= 20; ch++) {
        if (adc_skip(ch) || adc_base[ch] < 0) continue;
        int32_t v = fm1_adc_read(ch);
        if (v < 0) continue;
        int32_t d = v - adc_base[ch]; if (d < 0) d = -d;
        if (d > 60) {
            s[n++]='C';
            if (ch >= 10u) { s[n++]='1'; s[n++]=(char)('0'+ch-10u); } else s[n++]=(char)('0'+ch);
            s[n++]=':';
            s[n++]=(char)('0'+(v/1000)%10); s[n++]=(char)('0'+(v/100)%10);
            s[n++]=(char)('0'+(v/10)%10);   s[n++]=(char)('0'+v%10);
            s[n++]=' ';
        }
    }
    if (!n) { s[n++]='-'; s[n++]='-'; }
    s[n] = 0;
    static uint32_t drawn_t = 0;
    int same = 1; for (int i = 0; i <= n; i++) if (s[i] != adc_last[i]) { same = 0; break; }
    if (same && (now - drawn_t) < 1000u) return;   /* redraw on change, or every second */
    drawn_t = now;
    for (int i = 0; i <= n; i++) adc_last[i] = s[i];
    lcd_rect(0,224,240,16,UI_PANEL);
    lcd_text(6,228,s,UI_ACC,UI_PANEL,1);
}
#endif

/* generic debounce: returns 1 on the press edge */
typedef struct { uint8_t stab, last, cnt; } dbn_t;
static int dbn_press(dbn_t *d, int raw)
{
    if (raw == d->last) { if (d->cnt < 5u) d->cnt++; }
    else { d->cnt = 0; d->last = (uint8_t)raw; }
    if (d->cnt >= 3u && raw != d->stab) { d->stab = (uint8_t)raw; return raw; }
    return 0;
}
/* ===== boot diagnostics (v23b) : survive a reset in .noinit, shown at the next boot =====
 * stage = last boot step reached; blocks/load/peak/nans/c1/loops = audio state seen by the main loop. */
#define OPD_MAGIC 0x4F504442u
enum { ST_NONE, ST_INPUTS, ST_PRESET, ST_ENG_INIT, ST_ENG_SET, ST_I2S, ST_UI, ST_RUN, ST_OK, ST_N };
static const char *const ST_NAME[ST_N] = {"?", "INPUTS", "PRESET", "ENGINE INIT", "ENGINE SET", "I2S START",
                                          "UI DRAW", "FIRST 6 S", "OK"};
volatile struct { uint32_t magic, stage, blocks, load, peak, nans, c1, loops, crash_seen, safe; } op_diag
    __attribute__((section(".noinit")));
static struct { uint8_t vdc0, vdc1, sys0, sys1, dcdc, rst, pinr; } op_pwr;   /* supplies, reset source, pin reset (fm1_cstart) */
static void op_stage(uint32_t s, const char *txt)
{
    op_diag.stage = s;
    fm1_wdt_feed();
    (void)txt;
}

/* standard quadrature table: index = (old<<2)|new -> -1/0/+1 */
static const int8_t QDEC[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
#if AUDIO_PROBE
#include "audio_probe.h"
#else
#include "px_cacheram.h"     /* v37: data-cache ways as RAM (melodee's routine): the tuner's buffers (app.ld .cram) */
#include "px_audio.h"
#endif

#if !AUDIO_PROBE
#include "ui.h"
static void load_preset(uint32_t i)
{
    px_scene_record scene;
    st_get(i, &PRESET);
    ui_fs = st_fs_of(i);
    st_gs_of(i, ui_gs);
    st_scene_of(i, &scene);
    ui_scene_load(&scene);
    ui_fs_mode_load(st_mode_of(i));      /* v100: the footswitch mode it was saved in */
    preset_new = 1;
}
#include "px_lights.h"      /* the button lights follow the blocks (issue #8; px_leds.h drives them) */
#define PX_LIGHTS_OFF() lights_off()
#include "px_usb.h"         /* USB-MIDI + update entry (web installer) */
#include "px_store.h"       /* the user's presets in flash */
#include "ui_global.h"
#if !AUDIO_PROBE
static uint32_t ed_load(void) { return a_bypass ? a_peak : a_load; }   /* PING: the DSP load, as at the bottom right */
static uint32_t ed_flags(void) { return (a_bypass ? 1u : 0u) | (a_c1 ? 2u : 0u) | (a_shed ? 4u : 0u); }   /* v75: bit 2: a block is switched off for the load */
static float ed_tuner_hz(void) { static tn_sm_t sm; return tn_smooth(&sm, tuner_estimate()); }   /* v75 TUNER: what the stage view shows */
static uint32_t ed_shed_mask(void) { return a_shed; }
static uint32_t ed_shed_count(void) { return a_sh.total; }
static void ed_shed_clear(void) { a_unshed = 1; }
/* v40.1: the stacks' deepest use since boot. fm1_cstart paints them; the bytes at the bottom never written since are free */
#define OP_PAINT 0x5AA5C33Cu
extern char _ustack_top[];
static uint32_t stack_free(const char *lo, const char *hi)
{
    const uint32_t *p = (const uint32_t *)(const void *)lo;
    while ((const char *)p < hi && *p == OP_PAINT) p++;
    return (uint32_t)((const char *)p - lo);
}
#if OP_BLE_TEST
uint32_t ble_heap_min_free(void);
uint32_t ble_stack_min_free(void);
#endif
static uint32_t ed_stat(uint32_t k)                    /* PING, after the flags */
{
    return k == 0u ? a_peak : k == 1u ? a_peak_all : k == 2u ? a_xrun : k == 3u ? a_clip
         : k == 4u ? stack_free(_ustack_lo, _ustack_top) : k == 5u ? stack_free(_sstack_lo, _sstack_top)
#if OP_BLE_TEST
         : k == 6u ? ble_heap_min_free() : ble_stack_min_free();
#else
         : 0u;
#endif
}
/* PING's profile (14 bits each): each block's share of an audio block's time over the last second (%, a_pf) */
#if OP_IO64                /* research/io-latency: after the blocks, PING's extras: collect wait max, deadline margin min, interrupt max (us, last second), late chunks */
#define ED_PROF ((uint32_t)PX_NBLK + 4u)
static uint32_t ed_prof(uint32_t k) { return k < (uint32_t)PX_NBLK ? a_pf[k] : a_ex[k - (uint32_t)PX_NBLK]; }
#elif defined(OP_C1DIAG)   /* research/io-latency: after the blocks: fault handler branch, calls, count, echoes (fm1_cpu1.h op_c1d); with OP_REGDUMP, a read-only register report */
#ifdef OP_REGDUMP
/* READ ONLY. Layout after the blocks (14-bit figures): [0..3] c1d, then P33 regs 0..9, P33 0x94, P33 RST_SRC, then 3 figures (bits 0-13, 14-27, 28-31) of each of
 * 0x10014 SYS_CLK_CON, 0x1000C CLK_MUX, 0x10008 C1_SYS_DIV, 0x119A8 PLL1_CON0, 0x119AC PLL1_CON1, 0x119A0 PLL0_CON0, 0x40204 FLASH_DIV, 0x1EEE004 C1_CON,
 * then op_pwr vdc0, sys0 (levels read at boot), vdc1, sys1. 4 + 12 + 24 + 4 = 44 figures. */
#if (defined(OP_RSTCLR) || defined(OP_WDTEXC)) && !defined(OP_REGDUMP)
#error "OP_RSTCLR / OP_WDTEXC report through the register report: build with OP_REGDUMP"
#endif
#if defined(OP_WDTV2) && !defined(OP_WDTEXC)
#error "OP_WDTV2 is the watchdog diagnostic v2: build with OP_WDTEXC and OP_REGDUMP (and OP_C1DIAG)"
#endif
#ifdef OP_RSTCLR
#define OP_RS_N 25u              /* the reset-source record: a count, then 4 boots x (P3_RST_SRC before, after, P3_PMU_CON1 before, after, JL_SYSTEM RST_SRC in 2 figures) */
#else
#define OP_RS_N 0u
#endif
#ifdef OP_WDTEXC
#ifdef OP_WDTV2
#define OP_WX_PAGES 10u          /* v2: pages 0-4 the exception record (op_wx), pages 5-9 the retained boot records (op_wd.prev, op_wd.cur); page figure = page | pages << 8 */
#else
#define OP_WX_PAGES 5u           /* the watchdog-exception record: 60 words, 12 a PING (3 figures each), with the page number in front */
#endif
#define OP_WX_N 37u
#else
#define OP_WX_N 0u
#endif
#ifdef OP_C1STAT
#define OP_C1S_NW 25u            /* research: the second core's counters (fm1_cpu1.h), 3 figures each, after everything else */
#define OP_C1S_PAGES 3u          /* PING's figure count is one 7-bit byte (at most 127): the 25 words go 12 a PING after the page number | pages << 8, snapshot at page 0; an odd page count (the page advances twice a PING) */
#define OP_C1S_N 37u
static uint32_t op_c1s_pg, op_c1s_w[36];
#else
#define OP_C1S_N 0u
#endif
#ifdef OP_HWBENCH
#define OP_HWB_PAGES 27u         /* firmware/hwbench.c: hwb_w[] (324 words; an odd page count: the page advances twice a PING), 12 a PING (3 figures each), with the page number | pages << 8 in front */
#define OP_HWB_N 37u
extern uint32_t hwb_w[];
void hwb_run_all(void);
void hwb_bg(void);
static uint32_t op_hwb_pg;
#else
#define OP_HWB_N 0u
#endif
#ifdef OP_IRQSTAT
#define OP_IRQ_PAGES 3u          /* the 28 words of px_irqstat.h, 12 a PING (3 figures each) after the page number | pages << 8; a snapshot is taken at page 0. An odd page count (the page advances twice a PING). PING's figure count is one 7-bit byte: at most 127 */
#define OP_IRQ_N 37u
static uint32_t op_irq_pg, op_irq_w[36];
#else
#define OP_IRQ_N 0u
#endif
#define OP_RD_BASE 44u
#define OP_RD_N (OP_RD_BASE + OP_RS_N + OP_WX_N + OP_C1S_N + OP_HWB_N + OP_IRQ_N) /*              /* + the timed loop: 1M iterations in TIMER4 ticks (24 MHz), 2 figures: the measured clock, comparable between builds */
static uint16_t op_rd[OP_RD_N];
static uint32_t op_t4loop;
/* boot counter in .noinit: counts every boot since the RAM last lost power (a power loss clears it). A change mid-run is a reset the poller missed; the P33 reset
 * source is sticky (it read 0x04 on warm boots after a watchdog, and 0x01 again only after power loss), so it cannot tell a new reset from an old one. */
static volatile struct { uint32_t magic, seq; } op_bs __attribute__((section(".noinit")));
static void op_bs_tick(void)
{
    if (op_bs.magic != 0x42535131u) { op_bs.magic = 0x42535131u; op_bs.seq = 0; }
    op_bs.seq++;
}
#ifdef OP_RSTCLR
/* READ the reset source first (kept whole), then clear it as the SDK does after decoding it (system_reset_reason.c: p33_or_1byte(P3_PMU_CON1, BIT(6)), "clear the
 * power-on mark"), then read it again. 4 boots are kept in .noinit (a power loss clears them). */
#define OP_RS_MAGIC 0x52534331u
#define FM1_P3_PMU_CON1 0x31u
static struct { uint32_t magic, n; struct { uint32_t sysrst; uint8_t p3_before, p3_after, pmu_before, pmu_after; } e[4]; } op_rs __attribute__((section(".noinit")));
static void op_rs_boot(uint32_t p3_before)    /* from fm1_cstart, right after its own read of P3_RST_SRC */
{
    uint32_t n, sysrst = *(volatile uint32_t *)0x100C0u;
    uint8_t pm0 = (uint8_t)fm1_p33_read(FM1_P3_PMU_CON1);
    if (op_rs.magic != OP_RS_MAGIC || op_rs.n > 1000u) { op_rs.magic = OP_RS_MAGIC; op_rs.n = 0; }
    n = op_rs.n;
    fm1_p33_or(FM1_P3_PMU_CON1, 0x40u);
    if (n < 4u) {
        op_rs.e[n].sysrst = sysrst; op_rs.e[n].p3_before = (uint8_t)p3_before; op_rs.e[n].pmu_before = pm0;
        op_rs.e[n].p3_after = (uint8_t)fm1_p33_read(FM1_P3_RST_SRC); op_rs.e[n].pmu_after = (uint8_t)fm1_p33_read(FM1_P3_PMU_CON1);
    }
    op_rs.n = n + 1u;
}
#endif
#ifdef OP_WDTEXC
/* State at a CPU exception, written by op_wx_capture from fm1_fault_c (fm1_irq.h) with plain loads and stores only: no waits, no output, no allocation, no flash. */
#define OP_WX_MAGIC 0x57584331u
static struct { uint32_t magic; uint32_t w[60]; } op_wx __attribute__((section(".noinit")));
static uint32_t op_wx_pg;
static void op_wx_init(void) { uint32_t i; if (op_wx.magic != OP_WX_MAGIC) { op_wx.magic = OP_WX_MAGIC; for (i = 0; i < 60u; i++) op_wx.w[i] = 0; } }
static void op_wx_capture(const uint32_t *f)
{
    uint32_t i, *w;
    op_wx_init(); w = op_wx.w;
    w[0]++;                                  /* captures since the last power loss */
    w[1] = fm1_cnum(); w[2] = fm1_crash.vec;
    w[3] = f[16]; w[4] = f[17]; w[5] = f[18]; w[6] = f[25];                /* reti (the pc), rete, retx, the interrupted rets */
    w[7] = f[24]; w[8] = f[22]; w[9] = f[23]; w[10] = f[20]; w[11] = f[21]; /* sp, usp, ssp, psr, icfg */
    w[12] = FM1_EMU_MSG; w[13] = FM1_C1_EMU_MSG; w[14] = FM1_DBG_MSG;
    for (i = 0; i < 4u; i++) w[15 + i] = FM1_ETM_PC(i);
    w[19] = fm1_cpu1_mb.request; w[20] = fm1_cpu1_mb.complete; w[21] = fm1_cpu1_mb.rejected; w[22] = fm1_cpu1_mb.misread;
    w[23] = fm1_cpu1_mb.jobs; w[24] = fm1_cpu1_mb.ready; w[25] = (uint32_t)(uintptr_t)fm1_cpu1_mb.fn; w[26] = fm1_cpu1_mb.arg;
    w[27] = a_blocks; w[28] = op_diag.loops; w[29] = op_diag.stage; w[30] = a_load;
    w[31] = *(volatile uint32_t *)0x10804u / 24000u; w[32] = *(volatile uint32_t *)0x10804u;
    w[33] = CLK_SYS_CON; w[34] = CLK_PLL1_CON1; w[35] = CLK_HSB_CON;
    w[36] = (uint32_t)op_pwr.vdc1 | ((uint32_t)op_pwr.sys1 << 8) | ((uint32_t)op_pwr.rst << 16);
    w[37] = (uint32_t)fm1_cpu1_on | (fm1_cpu1_fault.count << 8);
    for (i = 0; i < 16u; i++) w[38 + i] = f[i];
    w[54] = op_bs.seq;
#ifdef OP_WDTTEST
    w[55] = OP_WDTTEST;
#endif
#ifdef OP_WDTV2
    w[56] = FM1_SYS_WDT_REG;                 /* the undocumented system-side register, as it is now */
    w[57] = OP_WD_MK;
    w[58] = op_wd.strikes;
#endif
}
#ifdef OP_WDTV2
/* The first thing fm1_fault_c does (fm1_irq.h): the vector and the time, as plain stores, before anything that could fail. The vector is the stub's index (fm1_vec.S):
 * 10 = the watchdog interrupt (IRQ_RTC_WDT_IDX), 1 = the CPU exception. A strike is counted here and cleared again once the main loop has run 30 s;
 * three in a row make the next boot arm the watchdog in reset mode (fm1_wdt_arm), which cannot enter this handler. */
static void op_wd_enter(const uint32_t *f)
{
    uint32_t v = (f[19] - (uint32_t)(uintptr_t)fm1_fatal_stubs) / 6u - 1u;
    op_wd.cur[22] = FM1_T4_CNT;
    op_wd.cur[23] = (op_wd.cur[23] & 3u) | (v << 8) | 4u;
    OP_WD_MK |= WDM_ENTER | (v == 10u ? WDM_VEC10 : 0u) | (v == 1u ? WDM_VEC1 : 0u);
    op_wd.strikes++;
}
/* after fm1_irq_init: vector 10 enabled at priority 7 with the fatal stub left in VEC[10], so a watchdog interrupt reaches fm1_fault_c with a full register frame.
 * Skipped in the reset-mode fallback. Only ICFG is written; the vector table, and every other vector, are as they were. */
static void op_wd_route(void)
{
    uint32_t sh = (10u & 7u) * 4u;
    OP_WD_MK |= WDM_IRQINIT;
    if (op_wd.strikes < 3u) {
        FM1_ICFG(10) = (FM1_ICFG(10) & ~(0xFu << sh)) | (0xFu << sh);
        op_wd.cur[23] |= 1u;
        OP_WD_MK |= WDM_ROUTE;
    }
    op_wd.cur[10] = FM1_ICFG(10); op_wd.cur[11] = FM1_ICFG(1);
    op_wd.cur[12] = FM1_VEC[10]; op_wd.cur[13] = FM1_VEC[1];
}
#endif
#endif
static void op_rd_snap(void)
{
    static const uint32_t ra[8] = {0x10014u, 0x1000Cu, 0x10008u, 0x119A8u, 0x119ACu, 0x119A0u, 0x40204u, 0x1EEE004u};
    uint32_t i, k = 0;
    for (i = 0; i < 10u; i++) op_rd[k++] = (uint16_t)fm1_p33_read((uint8_t)i);
    op_rd[k++] = (uint16_t)fm1_p33_read(0x94u);
    op_rd[k++] = (uint16_t)fm1_p33_read(FM1_P3_RST_SRC);
    for (i = 0; i < 8u; i++) {
        uint32_t v = *(volatile uint32_t *)(uintptr_t)ra[i];
        op_rd[k++] = (uint16_t)(v & 0x3FFFu); op_rd[k++] = (uint16_t)((v >> 14) & 0x3FFFu); op_rd[k++] = (uint16_t)(v >> 28);
    }
    op_rd[k++] = op_pwr.vdc0; op_rd[k++] = op_pwr.sys0; op_rd[k++] = (uint16_t)fm1_vdc14(); op_rd[k++] = (uint16_t)fm1_sysvdd();
    op_rd[k++] = (uint16_t)(op_t4loop & 0x3FFFu); op_rd[k++] = (uint16_t)(op_t4loop >> 14);
    op_rd[k++] = (uint16_t)(op_bs.seq & 0x3FFFu); op_rd[k++] = op_pwr.rst;
#ifdef OP_RSTCLR
    op_rd[k++] = (uint16_t)(op_rs.magic == OP_RS_MAGIC ? op_rs.n : 0u);
    for (i = 0; i < 4u; i++) {
        uint32_t v = op_rs.magic == OP_RS_MAGIC ? op_rs.e[i].sysrst : 0u;
        op_rd[k++] = op_rs.e[i].p3_before; op_rd[k++] = op_rs.e[i].p3_after; op_rd[k++] = op_rs.e[i].pmu_before; op_rd[k++] = op_rs.e[i].pmu_after;
        op_rd[k++] = (uint16_t)(v & 0x3FFFu); op_rd[k++] = (uint16_t)(v >> 14);
    }
#endif
#ifdef OP_WDTEXC
    op_wx_init(); op_wx_pg = (op_wx_pg + 1u) % OP_WX_PAGES;      /* one page of the record per PING: the reader asks once for each page */
#ifdef OP_WDTV2
    op_rd[k++] = (uint16_t)(op_wx_pg | (OP_WX_PAGES << 8));
#else
    op_rd[k++] = (uint16_t)op_wx_pg;
#endif
    for (i = 0; i < 12u; i++) {
#ifdef OP_WDTV2
        uint32_t v = op_wx_pg < 5u ? op_wx.w[op_wx_pg * 12u + i] : op_wd.prev[(op_wx_pg - 5u) * 12u + i];   /* prev[] and cur[] are one run of 60 words */
#else
        uint32_t v = op_wx.w[op_wx_pg * 12u + i];
#endif
        op_rd[k++] = (uint16_t)(v & 0x3FFFu); op_rd[k++] = (uint16_t)((v >> 14) & 0x3FFFu); op_rd[k++] = (uint16_t)(v >> 28);
    }
#endif
#ifdef OP_C1STAT
    {   /* words 0: bit 0 counters valid, 1 CPU1 on, 4-7 why it is off, 8-15 faults, 16-17 OP_C1SYNC; 1..5 the mailbox; 6-9 CPU0's lock, 10-13 CPU1's; 14-21 CPU1's timing; 22 polls; 23 blocks */
        uint32_t w[OP_C1S_NW];
        w[0] = (op_c1s0.magic == OP_C1S_MAGIC ? 1u : 0u) | ((uint32_t)fm1_cpu1_on << 1) | ((uint32_t)fm1_cpu1_gave_up << 4) | ((fm1_cpu1_fault.count & 0xFFu) << 8) | ((uint32_t)OP_C1SYNC << 16);
        w[1] = op_c1s0.pubs; w[2] = fm1_cpu1_mb.request; w[3] = fm1_cpu1_mb.complete; w[4] = fm1_cpu1_mb.rejected; w[5] = fm1_cpu1_mb.jobs;
        w[6] = op_c1s0.lk_n; w[7] = op_c1s0.lk_sum; w[8] = op_c1s0.lk_max; w[9] = op_c1s0.hold_max;
        w[10] = op_c1s1.lk_n; w[11] = op_c1s1.lk_sum; w[12] = op_c1s1.lk_max; w[13] = op_c1s1.hold_max;
        w[14] = op_c1s1.pick_sum; w[15] = op_c1s1.pick_max; w[16] = op_c1s1.turn_sum; w[17] = op_c1s1.turn_max;
        w[18] = op_c1s1.run_sum; w[19] = op_c1s1.run_max; w[20] = op_c1s1.hint_dis; w[21] = op_c1s1.rejects;
        w[22] = op_c1s0.polls; w[23] = a_blocks; w[24] = op_c1s1.idles;
        op_c1s_pg = (op_c1s_pg + 1u) % OP_C1S_PAGES;
        if (op_c1s_pg == 0) { for (i = 0; i < OP_C1S_NW; i++) op_c1s_w[i] = w[i]; }
        op_rd[k++] = (uint16_t)(op_c1s_pg | (OP_C1S_PAGES << 8));
        for (i = 0; i < 12u; i++) {
            const uint32_t v = op_c1s_w[op_c1s_pg * 12u + i];
            op_rd[k++] = (uint16_t)(v & 0x3FFFu); op_rd[k++] = (uint16_t)((v >> 14) & 0x3FFFu); op_rd[k++] = (uint16_t)(v >> 28);
        }
    }
#endif
#ifdef OP_HWBENCH
    op_hwb_pg = (op_hwb_pg + 1u) % OP_HWB_PAGES;
    op_rd[k++] = (uint16_t)(op_hwb_pg | (OP_HWB_PAGES << 8));
    for (i = 0; i < 12u; i++) {
        uint32_t v = hwb_w[op_hwb_pg * 12u + i];
        op_rd[k++] = (uint16_t)(v & 0x3FFFu); op_rd[k++] = (uint16_t)((v >> 14) & 0x3FFFu); op_rd[k++] = (uint16_t)(v >> 28);
    }
#endif
#ifdef OP_IRQSTAT
    {
        op_irq_pg = (op_irq_pg + 1u) % OP_IRQ_PAGES;
        if (op_irq_pg == 0) opi_words(op_irq_w);
        op_rd[k++] = (uint16_t)(op_irq_pg | (OP_IRQ_PAGES << 8));
        for (i = 0; i < 12u; i++) { const uint32_t v = op_irq_w[op_irq_pg * 12u + i]; op_rd[k++] = (uint16_t)(v & 0x3FFFu); op_rd[k++] = (uint16_t)((v >> 14) & 0x3FFFu); op_rd[k++] = (uint16_t)(v >> 28); }
    }
#endif
}
#define ED_PROF ((uint32_t)PX_NBLK + 4u + OP_RD_N)
#else
#define ED_PROF ((uint32_t)PX_NBLK + 4u)
#endif
static uint32_t ed_prof(uint32_t k)
{
    uint32_t v;
    if (k < (uint32_t)PX_NBLK) return a_pf[k];
#ifdef OP_REGDUMP
    if (k == (uint32_t)PX_NBLK) op_rd_snap();
    if (k >= (uint32_t)PX_NBLK + 4u) return op_rd[k - (uint32_t)PX_NBLK - 4u];
#endif
    v = k == (uint32_t)PX_NBLK ? op_c1d.br : k == (uint32_t)PX_NBLK + 1u ? op_c1d.calls : k == (uint32_t)PX_NBLK + 2u ? op_c1d.count : op_c1d.echoes;
    return op_c1d.magic == OP_C1D_MAGIC ? (v > 16383u ? 16383u : v) : 0u;
}
#else
#define ED_PROF ((uint32_t)PX_NBLK)
static uint32_t ed_prof(uint32_t k) { return a_pf[k]; }
#endif
#if OP_BLE_TEST             /* the log channel (firmware/ble/ble_diag.h): only this image answers DIAG, the normal firmware does not change */
#define ED_STATS 8u         /* PING also gives the Bluetooth heap's and tasks' lowest free bytes */
#define ED_DIAG_LINES 5u
#define ED_DIAG_LEN 224u
static void ed_diag_line(uint32_t i, char *out);
#endif
#if defined(OP_HWMATH_DIAG) && !OP_BLE_TEST   /* the hardware-math results, paged: 12 lines of up to 63 characters a reply (firmware/hwmath_diag.h) */
#define ED_DIAG_LINES 12u
#define ED_DIAG_LEN 64u
static void ed_diag_line(uint32_t i, char *out);
#endif
#include "px_editor.h"      /* the web editor (docs/EDITOR-PROTOCOL.md) */
#include "px_midi_io.h"     /* musical MIDI over USB (docs/MIDI.md) */
#endif
#endif
#if LED_PROBE
#if AUDIO_PROBE
#error "LED_PROBE needs the normal build: USB (the web installer) is the way back"
#endif
#include "led_probe.h"      /* the LED map (issue #8) */
#endif
#ifdef OP_HWMATH_DIAG
#include "hwmath_diag.h"   /* research: FFT / vector block measurements (test channel hwmath-diag) */
#endif
#if OP_BLE_TEST             /* the Bluetooth MIDI test image (docs/BLE-TEST.md): make ble */
#include "ble/ble_os.c"
#include "ble/ble_libc.c"
#include "ble/ble_cfg.c"
#include "ble/ble_rf.c"
#include "ble/ble_stubs.c"
#include "ble/ble_test.c"
#include "ble/ble_midi.c"
#include "ble/ble_diag.h"
static void ed_diag_line(uint32_t i, char *out)
{
    if (i == 0u) ble_boot_text(out, ms_now(), op_diag.safe, op_diag.stage, op_pwr.rst, guard.failed);
    else if (i == 1u) ble_last_text(out, &ble_last);
    else if (i == 2u) ble_test_line(out);
    else if (i == 3u) ble_midi_line(out);
    else ble_trace_line(out);
}
#endif

/* P3_RST_SRC as read at boot: why the chip last reset (fm1_sys.h) */
static void rst_names(char *l, uint32_t r)
{
    static const char *const N[7] = {"POWER-ON", "VDDIO LOW", "WATCHDOG", "VCM", "LONG PRESS", "1.2V", "SOFT"};
    int any = 0;
    for (int i = 0; i < 7; i++)
        if (r & (1u << i)) { if (any) b_str(l, "+"); b_str(l, N[i]); any = 1; }
    if (!any) b_str(l, "NONE");
}

#ifndef OP_VRAISE_VDC14
#define OP_VRAISE_VDC14 7u
#endif
#ifndef OP_VRAISE_SYSVDD
#define OP_VRAISE_SYSVDD 15u
#endif
#ifndef OP_CPU_MULT
#define OP_CPU_MULT 297u                /* v106: system clock = 24 MHz / 12 x mult x 2/3: 297 -> 396 MHz; 270 -> the stock 360 MHz */
#endif
static int op_clock_status;             /* fm1_clock_set_mult: 1 set, 0 left as found, -1 refused (stock put back) */
static void app_main(void)
{
    uint32_t boots_ok = 0;
    int32_t accum = 0;
    uint8_t enc_last;
    enum { B_PUSH, B_FSUP, B_FSDN, B_FX, B_MOD, B_AMP, B_CAB, B_DLY, B_REV, NBTN };
    dbn_t btn[NBTN] = {{0,0,0}};
    dbn_t bhome = {0,0,0};
    uint32_t adc_tick = 0, t_knob = 0, t_tuner = 0;
    int32_t master_raw = -100;
#if !OP_BLE_TEST                         /* v106: 396 MHz (PLL1 x297; stock 360 = x270). Before the second core, audio and interrupts. The Bluetooth test image
                                          * stays at 360: its controller library takes the system clock as 360 MHz (ble_rf.c sys_clk_get). A failed read-back puts the stock clock back. */
#ifdef OP_REGDUMP
    op_bs_tick();
#ifdef OP_WDTEXC
    op_wx_init();
#endif
#ifdef OP_WDTV2
    OP_WD_MK |= WDM_MAIN;
#endif
#endif
#ifdef OP_VRAISE   /* research/io-latency: the supplies up first (VDC14 then SYSVDD, a level per 100 us, as M-VAVE's own firmware does), the regulator mode (LDO / DC-DC) untouched */
    fm1_vdc14_raise(OP_VRAISE_VDC14);
    fm1_sysvdd_raise(OP_VRAISE_SYSVDD);
#ifdef OP_DCDC     /* the 1.3 V supply from its linear regulator onto the DC-DC, the SDK's order (1 ms apart) and the stock tuning; nothing else of v30's power setup (not VDDIO, WLDO12, CON1/2/KEEP) */
    if (!(fm1_p33_read(FM1_P3_ANA_CON0) & 0x08u)) {
        fm1_p33_or(FM1_P3_ANA_CON0, 0x04u);  fm1_delay_us(1000);
        fm1_p33_or(FM1_P3_ANA_CON0, 0x08u);  fm1_delay_us(1000);
        fm1_p33_and(FM1_P3_ANA_CON0, (uint8_t)~0x04u);  fm1_delay_us(1000);
    }
    fm1_p33_write(FM1_P3_ANA_CON7, 0xA5u);
    fm1_p33_write(FM1_P3_ANA_CON8, 0x96u);
#endif
#endif
#ifdef OP_DCDC_ONLY   /* research (docs/research/io-latency): the regulator mode and nothing else. The 1.3 V supply moves from its linear regulator onto the DC-DC, in the SDK's
                       * order (regulator on, 1 ms, DC-DC on, 1 ms, regulator off, 1 ms) and with the stock tuning bytes (ANA_CON7/8); VDC14 and SYSVDD stay at the boot loader's
                       * levels (3 and 11: no fm1_vdc14_raise, no fm1_sysvdd_raise), and VDDIO, WLDO12, ANA_CON1/2/5/KEEP are not touched (fm1_power_stock does those: not used).
                       * The always-on P33 keeps this across a reset: a later image that does not switch back still runs on the DC-DC until power is removed. */
    if (!(fm1_p33_read(FM1_P3_ANA_CON0) & 0x08u)) {
        fm1_p33_or(FM1_P3_ANA_CON0, 0x04u);  fm1_delay_us(1000);
        fm1_p33_or(FM1_P3_ANA_CON0, 0x08u);  fm1_delay_us(1000);
        fm1_p33_and(FM1_P3_ANA_CON0, (uint8_t)~0x04u);  fm1_delay_us(1000);
    }
    fm1_p33_write(FM1_P3_ANA_CON7, 0xA5u);
    fm1_p33_write(FM1_P3_ANA_CON8, 0x96u);
    op_pwr.dcdc = (uint8_t)((fm1_p33_read(FM1_P3_ANA_CON0) >> 2) & 3u);   /* bit 0 regulator on, bit 1 DC-DC on, read back */
#endif
    op_clock_status = fm1_clock_set_mult(OP_CPU_MULT);
#endif
#ifdef OP_REGDUMP
    {   /* read-only: a timed loop after the clock is set (pass 0 warms the cache), shown in the register report */
        uint32_t t0, n, acc = 0;
        for (int pass = 0; pass < 2; pass++) {
            t0 = CLK_T4_CNT;
            for (n = 0; n < 1000000u; n++) { __asm__ volatile("" : "+r"(acc)); acc += n; }
            op_t4loop = (uint32_t)(CLK_T4_CNT - t0);
        }
    }
#endif
#if !AUDIO_PROBE
    {   /* before the second core starts: the data-cache ways as RAM (through a pointer: it is RAM code) */
        void (*volatile f)(void) = pxc_init;
        f();
    }
#endif
#ifdef OP_HWBENCH   /* research: the hardware-arithmetic benchmark, phase A: alone on the chip (second core not started), interrupts still off (RAM code: through a pointer) */
    { void (*volatile f)(void) = hwb_run_all; f(); }
#endif
#if DSP_CPU1
#ifdef OP_C1STAT
    fm1_cpu1_bar_build(410u + OP_C1SYNC);   /* research: each synchronisation variant is its own build: the bar of another is lifted */
#else
    fm1_cpu1_bar_build(403u);            /* a new build gives the 2nd core another chance (v40.4: its job and the blocks' loops changed) */
#endif
    fm1_cpu1_start();                    /* at boot, before audio and interrupts (Felucca) */
#endif
    lcd_init();
    /* boot screen with the version: shows which image is running */
    lcd_rect(0,0,240,240,UI_BG);
    ft_box(0, 98, 240, "OPENPOCKET", &FT_MD, UI_ACC, UI_BG, 1);
#if OP_BLE_TEST
    ft_box(0, 126, 240, OP_VERSION " BLE TEST", &FT_SM, UI_DIM, UI_BG, 1);
#else
    ft_box(0, 126, 240, OP_VERSION, &FT_SM, UI_DIM, UI_BG, 1);
#endif
#if !AUDIO_PROBE
    ft_box(0, 150, 240, "STARTING", &FT_SM, UI_TXT, UI_BG, 1);   /* v42: a plain word first, the numbers small below */
    {   /* the supplies as found (fm1_cstart) and why the chip last reset */
        char l[32]; l[0] = 0;
        b_str(l, "PWR "); b_num(l, op_pwr.vdc0); b_str(l, " "); b_num(l, op_pwr.sys0); b_str(l, " (BOOT LEVELS)");
        ft_box(0, 196, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
        char h[9]; l[0] = 0;
        b_str(l, "RST "); rst_names(l, op_pwr.rst); b_str(l, " PINR "); hex8(h, op_pwr.pinr); b_str(l, h + 6);
        ft_box(0, 214, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
    }
#endif
#define OP_CLOCK_TITLE "CLOCK PROBE"
#ifdef OP_CLOCK_PROBE
    {   /* read-only: the clock registers as the bootloader left them, and a timed loop (TIMER4, 24 MHz crystal) to compare builds */
        uint32_t r[6], t0, t1, n, acc = 0; char l[40], h[9];
        fm1_clock_read(r);
        for (int pass = 0; pass < 2; pass++) {         /* pass 0 warms the cache; pass 1 is the one shown */
            t0 = CLK_T4_CNT;
            for (n = 0; n < 1000000u; n++) { __asm__ volatile("" : "+r"(acc)); acc += n; }
            t1 = CLK_T4_CNT;
        }
        lcd_rect(0, 0, 240, 240, UI_BG);
        ft_box(0, 6, 240, OP_CLOCK_TITLE, &FT_MD, UI_ACC, UI_BG, 1);
        static const char *const N[6] = {"SYS ", "MUX ", "PLL1 A ", "PLL1 B ", "PLL0 A ", "PLL0 B "};
        for (int i = 0; i < 6; i++) {
            l[0] = 0; b_str(l, N[i]); hex8(h, r[i]); b_str(l, h);
            ft_box(0, 40 + 20 * i, 240, l, &FT_SM, UI_TXT, UI_BG, 1);
        }
        l[0] = 0; b_str(l, "1M LOOPS "); b_num(l, (uint32_t)(t1 - t0)); b_str(l, " T4 TICKS");
        ft_box(0, 170, 240, l, &FT_SM, UI_TXT, UI_BG, 1);
        l[0] = 0; b_str(l, "HSB "); hex8(h, CLK_HSB_CON); b_str(l, h);
        ft_box(0, 190, 240, l, &FT_SM, UI_TXT, UI_BG, 1);
        ft_box(0, 214, 240, "PHOTO THIS. STARTS IN 30 S", &FT_SM, UI_DIM, UI_BG, 1);
        for (int i = 0; i < 300; i++) { fm1_wdt_feed(); fm1_delay_ms(100); }
        lcd_rect(0, 0, 240, 240, UI_BG);
    }
#endif
#ifdef OP_HWMATH_DIAG
    hwmath_diag_boot();
#endif
    for (int i = 0; i < 6; i++) { fm1_wdt_feed(); fm1_delay_ms(100); }
    /* --- report of the previous boot, if it did not finish (or crashed) --- */
    int safe = 0;
    {
        uint32_t cc = (fm1_crash.magic == FM1_CRASH_MAGIC) ? fm1_crash.count : 0u;
        if (op_diag.magic != OPD_MAGIC) {
            op_diag.magic = OPD_MAGIC; op_diag.stage = ST_OK; op_diag.crash_seen = 0; op_diag.safe = 0;   /* a crash left by an older build is shown once */
        }
        int crashed = cc != op_diag.crash_seen;
        uint32_t st = op_diag.stage < ST_N ? op_diag.stage : 0u;
        if ((st != ST_OK || crashed) && !op_diag.safe) {
            char l[48], h[9];
            safe = 1;                    /* this boot: DSP bypassed, so the pedal stays usable */
            lcd_rect(0, 0, 240, 240, UI_BG);   /* v42: what happened and what to do first, the numbers for a bug report below */
            ft_box(0, 6, 240, "LAST START FAILED", &FT_MD, RED, UI_BG, 1);
            ft_box(0, 34, 240, "THE EFFECTS ARE OFF FOR THIS START", &FT_SM, UI_TXT, UI_BG, 1);
            ft_box(0, 52, 240, "SWITCH OFF AND ON TO TRY AGAIN", &FT_SM, UI_TXT, UI_BG, 1);
            l[0] = 0; b_str(l, "STOPPED AT: "); b_str(l, ST_NAME[st]);
            ft_box(0, 78, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
            if (!crashed) {
                l[0] = 0; b_str(l, "RESET BY: "); rst_names(l, op_pwr.rst);
                ft_box(0, 96, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
            }
            if (crashed) {
                l[0] = 0; b_str(l, "CRASH  PC "); hex8(h, fm1_crash.pc); b_str(l, h);
                ft_box(0, 96, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
                l[0] = 0; b_str(l, "RETS "); hex8(h, fm1_crash.rets); b_str(l, h); b_str(l, "  VEC "); b_num(l, fm1_crash.vec);
                ft_box(0, 114, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
#ifdef OP_C1DIAG
                if (op_c1d.magic == OP_C1D_MAGIC) {
                    l[0] = 0; b_str(l, "BR "); b_num(l, op_c1d.br); b_str(l, " CALLS "); b_num(l, op_c1d.calls); b_str(l, " CNT "); b_num(l, op_c1d.count);
                    b_str(l, " ECH "); b_num(l, op_c1d.echoes);
                    ft_box(0, 132, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
                    l[0] = 0; b_str(l, "EMU0 "); hex8(h, op_c1d.emu0); b_str(l, h); b_str(l, " EMU1 "); hex8(h, op_c1d.emu1); b_str(l, h);
                    ft_box(0, 204, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
                    l[0] = 0; b_str(l, "RQ "); b_num(l, op_c1d.req); b_str(l, " CP "); b_num(l, op_c1d.comp); b_str(l, " RJ "); b_num(l, op_c1d.rej);
                    b_str(l, " CPU "); b_num(l, op_c1d.cpu);
                    ft_box(0, 222, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
                }
#else
                l[0] = 0; b_str(l, "DSP CODE AT "); hex8(h, (uint32_t)(uintptr_t)px_block_label); b_str(l, h);
                ft_box(0, 132, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
#endif
                l[0] = 0; b_str(l, "UPTIME "); b_num(l, fm1_crash.uptime_ms); b_str(l, " MS  DBG "); hex8(h, fm1_crash.dbg); b_str(l, h);
                ft_box(0, 150, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
            }
            l[0] = 0; b_str(l, "BLOCKS "); b_num(l, op_diag.blocks); b_str(l, "  LOAD "); b_num(l, op_diag.load);
            b_str(l, "%  PEAK "); b_num(l, op_diag.peak); b_str(l, "%");
            ft_box(0, 168, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
            l[0] = 0; b_str(l, "NAN "); b_num(l, op_diag.nans); b_str(l, "  CPU1 "); b_num(l, op_diag.c1);
            b_str(l, "  LOOPS "); b_num(l, op_diag.loops);
            ft_box(0, 186, 240, l, &FT_SM, UI_DIM, UI_BG, 1);
#ifndef OP_C1DIAG
            ft_box(0, 212, 240, "PHOTO THIS FOR A BUG REPORT", &FT_SM, UI_ACC, UI_BG, 1);
#endif
            for (int i = 0; i < 120; i++) { fm1_wdt_feed(); fm1_delay_ms(100); }   /* 12 s */
            lcd_rect(0, 0, 240, 240, UI_BG);
            ft_box(0, 98, 240, "OPENPOCKET", &FT_MD, UI_ACC, UI_BG, 1);
            ft_box(0, 126, 240, OP_VERSION " SAFE MODE", &FT_SM, UI_DIM, UI_BG, 1);
        }
#if OP_BLE_TEST
        ble_last = (ble_boot_t){ st != ST_OK || crashed, crashed, st, op_diag.blocks, op_diag.load, op_diag.peak, op_diag.nans, op_diag.c1,
                                 op_diag.loops, fm1_crash.vec, fm1_crash.pc, fm1_crash.rets, fm1_crash.dbg, fm1_crash.emu, fm1_crash.uptime_ms };
#endif
        op_diag.crash_seen = cc; op_diag.safe = (uint32_t)safe;
        op_diag.blocks = op_diag.load = op_diag.peak = op_diag.nans = op_diag.c1 = op_diag.loops = 0;
    }
    op_stage(ST_INPUTS, "INPUTS...");
    input_init();
    adc_pins_analog();
    input_baseline();
    keys_capture_idle();
    op_stage(ST_PRESET, "PRESET...");
    load_preset(cur_preset);
#if LED_PROBE
    px_flash_boot();
    px_store_boot();
    px_usb_start();                      /* USB-MIDI + update entry: the web installer is the way back */
    fm1_irq_enable_all();                /* audio_start does it in the normal build; here no audio is started */
    led_probe_run();                     /* never returns */
#endif
#if AUDIO_PROBE
    audio_probe_run();
#else
    a_hold = 1;                          /* DSP bypassed until the UI is up and 1.5 s have passed */
    px_flash_boot();                     /* the flash's size; a staging area an update left */
    px_store_boot();                     /* the saved presets and the settings; start on the last one saved */
    if (st_mode_of(cur_preset) > 2u) {   /* v100: a preset saved with its mode has it already (load_preset) */
        ui_scene_mode = ui_scene_start && (st_ui & 2u);
        ui_stomp = !ui_scene_mode && (st_ui & 1u);
    }
    px_usb_start();                      /* USB-MIDI device + update entry (web installer); v42: USB audio when set */
    audio_start();                       /* guitar -> DSP engine -> output, amp enabled */
    leds_init();                         /* the button lights: all off loaded, then on (PC7 low), as stock */
    op_stage(ST_UI, "SCREEN...");
    lcd_rect(0, 0, 240, 240, UI_BG);
    ui_invalidate();
    ui_render();
    op_stage(ST_RUN, 0);
#endif
#if OP_BLE_TEST
    ble_os_init();                       /* the task table, before the main loop polls it (ble_os.c: it lives in NOINIT) */
    if (!safe)                           /* after a failed boot Bluetooth stays off: the pedal runs, and can be re-flashed */
        ble_test_start();                /* radio on, controller and host up, advertising (the pedal keeps working) */
#endif
    enc_last = (uint8_t)(PC_IN & ENC_MASK);
    for (;;) {
        uint32_t now = ms_now();
        fm1_wdt_feed();
#ifdef OP_HWBENCH
        { void (*volatile f)(void) = hwb_bg; f(); }   /* phase B: a subset with the audio, USB and MIDI interrupts live */
#endif
#if OP_BLE_TEST
        ble_test_poll();
#endif
#if !AUDIO_PROBE
        px_usb_service(now);             /* web installer: handshake, update, UBOOT soft key */
        px_midi_service();               /* USB-MIDI: Program / Control Change in, the pedal's own changes out */
        lt_style = st_cfg.lights & 3u; lt_off = (st_cfg.lights >> 2) & 1u; lt_c = ui_tn_c; lt_have = ui_tn_have;   /* v75 */
        lights_update(&PRESET, ui_mode == M_TUNER, ui_byp, now);   /* the button lights follow the blocks */
        if (ui_mode != M_TUNER) {        /* DSP load in the status corner: "DSP 42%", "PEAK 150%" (bypassed), "SAFE 42%" */
            static uint32_t t_cpu;
            static uint8_t ld_shown;
            if (now - t_cpu >= 500u || a_ld != ld_shown) {   /* (LOADING on and off at once) */
                t_cpu = now; ld_shown = a_ld;
                mid_c1_off = a_c1 ? 0u : (fm1_cpu1_gave_up ? fm1_cpu1_gave_up : 0xFFu);   /* v41: why the 2nd core stopped (MIDI page) */
                char c[16];
                int late = a_xrun && a_blocks - a_xrun_at < 700u;   /* a block ran late in the last 2 s: "DSP 88%!" in red */
                uint32_t ld = a_bypass ? a_peak : a_load;
                ui_dg.load = ld; ui_dg.peak = a_peak; ui_dg.cl[0] = ui_dg.cl[1] = 0u;   /* (v42: the diagnostics page) */
                ui_dg.cores = (uint8_t)(a_c1 ? 1u : 0u);
                ui_dg.split = 0u; ui_dg.guard = (uint8_t)(a_c1 ? 93u : 85u);   /* (px_audio.h's dsp_load limits) */
                ui_dg.late = (uint8_t)late; ui_dg.bypass = a_bypass;
                ui_shed = a_shed;                              /* v75: SHED while a block is off for the load */
                ui_load_text(c, ld, safe, a_bypass, late);
                int kind = ui_load_kind(ld, safe, a_bypass, late, a_ld);   /* v40.3: LOADING a NAM model; v42: amber when high */
                bat_raw[2] = (int32_t)a_xrun; bat_raw[3] = (int32_t)a_clip; bat_raw[4] = (int32_t)a_peak_all;   /* diagnostics page */
#if OP_BLE_TEST
                {   /* "STARTING 4 C1 42%": the Bluetooth state first; FAILED and ADVERTISING scroll their long lines instead (ble_status.h) */
                    char b[48], full[128]; int k, j;
                    static uint32_t scroll;
                    ble_test_state(b);
                    if (ble_state == BLE_FAILED || ble_state == BLE_ADV) {   /* longer than the status area: scroll it (ble_status.h) */
                        if (ble_conn) ble_midi_line(full); else ble_test_line(full);
                        ble_marquee(full, scroll++, 11, b);
                    } else {
                        for (k = 0; b[k]; k++) ;
                        b[k++] = ' ';
                        for (j = 0; c[j]; j++) b[k++] = c[j];
                        b[k] = 0;
                    }
                    ui_status(b, kind);
                }
#else
                ui_status(c, kind);
#endif
            }
        }
        if (ui_tn_dirty) {                               /* v75: the knob moved the tuner's A: kept with the next save */
            ui_tn_dirty = 0;
            const int hz = (int)(ui_tn_ref + 0.5f);
            st_cfg.tn = hz == 440 ? 0u : (uint8_t)(hz - 414);
        }
        if ((ui_mode == M_TUNER || ui_mode == M_DIAG) && now - t_tuner >= 100u) {
            t_tuner = now;
            if (ui_mode == M_TUNER) {
                static tn_sm_t tn_sm;
                if (ui_tn_fresh) { memset(&tn_sm, 0, sizeof tn_sm); ui_tn_fresh = 0; }
                tuner_draw(tn_smooth(&tn_sm, tuner_estimate()));
            } else diag_draw();
        }
#endif
        if (!boots_ok && now > 6000u) {   /* 4.5 s of DSP first: a pedal that resets under load is caught */ boots_ok = 1; guard.pending = 0; guard.failed = 0; op_diag.stage = ST_OK; }
#if !AUDIO_PROBE
        if (a_hold && !safe && now > 1500u) a_hold = 0;   /* DSP on */
        {
            static uint32_t t_diag;
            op_diag.loops++;
#if defined(OP_RSTTEST) && defined(OP_RSTCLR)   /* research: the reset-source test, once per power-up: boot 1 -> CPU soft reset, boot 2 -> a hard stall until the watchdog (8 s), boot 3 and on: nothing */
            if (now > 20000u && !safe && op_rs.n == 1u) { fm1_irq_off(); *(volatile uint32_t *)0x10000u |= 1u << 4; for (;;) { } }
            if (now > 20000u && !safe && op_rs.n == 2u) { fm1_irq_off(); for (;;) { } }
#endif
#ifdef OP_WDTV2
            OP_WD_MK |= WDM_LOOP;
            if (now > 30000u && op_wd.strikes && !(OP_WD_MK & WDM_STRIKES_CLR)) { op_wd.strikes = 0; OP_WD_MK |= WDM_STRIKES_CLR; }
#endif
#ifdef OP_WDTTEST    /* research: one deliberate fault of CPU0 per power-up (w[0] counts the captures). 1: stall with interrupts off, no feeding. 3: stall with interrupts on, no feeding
                      * (v2). 4: a write to the null page, which the bus guard turns into a CPU exception (v2) */
            if (now > 20000u && !safe && op_wx.w[0] == 0u) {
#ifdef OP_WDTV2
                OP_WD_MK |= WDM_TEST; op_wd.cur[26] = OP_WDTTEST;
#endif
#if OP_WDTTEST == 4
                *(volatile uint32_t *)0u = 0xDEAD0004u;
#elif OP_WDTTEST == 3
                for (;;) { }
#else
                fm1_irq_off(); for (;;) { }
#endif
            }
#endif
            if (now - t_diag >= 100u) {
                t_diag = now;
                op_diag.blocks = a_blocks; op_diag.load = a_load; op_diag.peak = a_peak;
                op_diag.nans = a_nan_count; op_diag.c1 = a_c1;
#ifdef OP_WDTV2           /* the progress record: plain stores, every 100 ms */
                op_wd.cur[16] = op_diag.loops; op_wd.cur[17] = a_blocks; op_wd.cur[18] = op_diag.stage; op_wd.cur[19] = FM1_T4_CNT;
                op_wd.cur[20] = fm1_cpu1_mb.complete; op_wd.cur[21] = fm1_cpu1_mb.request; op_wd.cur[24] = fm1_icfg(); op_wd.cur[25] = op_wd.strikes;
#endif
            }
        }
#endif

        /* --- encoder (direction inverted: subtract); fast rotation = steps of 5 --- */
        uint8_t s = (uint8_t)(PC_IN & ENC_MASK);
        if (s != enc_last) {
            accum -= QDEC[(enc_last << 2) | s];
            enc_last = s;
            int dd = 0;
            if (accum >= 4) { accum -= 4; dd = 1; } else if (accum <= -4) { accum += 4; dd = -1; }
            if (dd) {
                int fast = (now - t_knob) < 45u; t_knob = now;
                ui_turn(dd, fast);
            }
        }
        /* --- buttons (pressed = differs from the idle state) --- */
        uint32_t pa = (PA_IN & 0xFFFFu) ^ base_pa, ph = (PH_IN & 0xFFFFu) ^ base_ph;
        /* debounced: what is held. ui_buttons (ui.h) times the gestures: PUSH, HOME and FX act at a short release or after a
         * hold, the others at the press */
        dbn_press(&btn[B_PUSH], (ph & PH_PUSH) != 0);
        dbn_press(&btn[B_FSUP], (pa & PA_FS_UP) != 0);
        dbn_press(&btn[B_FSDN], (pa & PA_FS_DN) != 0);
        dbn_press(&btn[B_FX], (pa & PA_FX) != 0);
        dbn_press(&btn[B_MOD], (ph & PH_MOD) != 0);
        dbn_press(&btn[B_AMP], (ph & PH_AMP) != 0);
        dbn_press(&bhome, (pa & PA_HOME) != 0);

        int32_t mv = -1;
        if (now - adc_tick >= 10u) {     /* analog keypad CAB/DLY/REV + MASTER knob, every 10 ms */
            adc_tick = now;
            {   /* battery: every 2 s (v36) */
                static uint32_t t_bat;
                if (!t_bat || now - t_bat >= 2000u) { t_bat = now ? now : 1u; bat_read(); }
            }
            int k = keys_decode(adc_read2(ADC_CH_KEYS));
            dbn_press(&btn[B_CAB], k == KEY_CAB);
            dbn_press(&btn[B_DLY], k == KEY_DLY);
            dbn_press(&btn[B_REV], k == KEY_REV);
            mv = adc_read2(ADC_CH_MASTER);
        }
#if !AUDIO_PROBE
        ui_buttons(now, (uint32_t)(btn[B_FSUP].stab != 0) << UB_FSUP | (uint32_t)(btn[B_FSDN].stab != 0) << UB_FSDN |
                        (uint32_t)(btn[B_PUSH].stab != 0) << UB_PUSH | (uint32_t)(bhome.stab != 0) << UB_HOME |
                        (uint32_t)(btn[B_FX].stab != 0) << UB_FX | (uint32_t)(btn[B_MOD].stab != 0) << UB_MOD |
                        (uint32_t)(btn[B_AMP].stab != 0) << UB_AMP | (uint32_t)(btn[B_CAB].stab != 0) << UB_CAB |
                        (uint32_t)(btn[B_DLY].stab != 0) << UB_DLY | (uint32_t)(btn[B_REV].stab != 0) << UB_REV);
        a_ubyp = ui_byp;                 /* v48: BYPASS on a footswitch: the dry guitar */
        st_ui = (uint8_t)((st_ui & ~3u) | ui_stomp | (uint32_t)ui_scene_mode << 1);   /* v48: STOMP mode goes into the store with the next save */
#endif
        if (mv >= 0) {
            /* smoothing (x16 moving average, ~160 ms) then hysteresis of 2 on the 0..100 volume */
            master_raw = (master_raw < 0) ? mv * 16 : master_raw + mv - master_raw / 16;
            int32_t avg = master_raw / 16;
            uint32_t nv;
            if (avg <= 12) nv = 0u;
            else if (avg >= 1010) nv = 100u;
            else nv = (uint32_t)(avg - 12) * 100u / (1010u - 12u);
            int32_t dv = (int32_t)nv - (int32_t)master_vol; if (dv < 0) dv = -dv;
            if (dv >= 2 || (nv == 0u && master_vol != 0u) || (nv == 100u && master_vol != 100u)) master_vol = nv;
        }
#if !AUDIO_PROBE
        audio_poll(now, preset_new || ui_scene_recall);     /* the sound follows the UI (preset, settings, volume), before the screen redraws */
        preset_new = ui_scene_recall = 0;
        ui_render();                     /* redraws only what changed */
#endif
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d;
    uint32_t vdc0, sys0, dcdc, rst0, pinr0;
    {   /* v40.1: paint the stacks (interrupts are still off), for their deepest use (ed_stat) */
        volatile uint32_t here;
        for (d = (uint32_t *)(void *)_ustack_lo; (char *)d < (char *)&here - 256; d++) *d = OP_PAINT;
        for (d = (uint32_t *)(void *)_sstack_lo; (char *)d < _sstack_top - 256; d++) *d = OP_PAINT;
    }
    fm1_time_init();
    /* v31, issue #1: the stock firmware's first act is P3_PINR_CON = 0, the long-press reset off (BlackBox_020
     * f_0200698a). Left on, a pin held at its active level resets the chip every 4 s (the SDK offers 4 or 8 s):
     * Megal's BlackBox reset every 4.3 s after a power cycle, never after an install (the always-on P33 kept the
     * stock firmware's 0 across the warm reset). Read first, so the boot screen can show it. */
    rst0 = fm1_p33_read(FM1_P3_RST_SRC);
#ifdef OP_RSTCLR
    op_rs_boot(rst0);
#endif
    pinr0 = fm1_p33_read(0x94u);
    fm1_p33_write(0x94u, 0);
    fm1_wdt_arm(0x0D);
    /* v33: the supplies stay as the boot loader leaves them (VDC14 3, SYSVDD 11, LDO), as up to v29. v30 set them as
     * the stock firmware does (VDC14 7, SYSVDD 15, the 1.3 V supply on the DC-DC): it was not what fixed issue #1
     * (the long-press reset was), and with it a Pocket X ran its DSP ~25 % slower (DOOM SLUDGE 61 % -> 77 %) and
     * crackled. Only read, for the boot screen. */
    vdc0 = fm1_vdc14();
    sys0 = fm1_sysvdd();
    dcdc = 0;
    fm1_wdt_feed();
    if (guard.magic != 0x48575431u || guard.pending > 1u || guard.failed > 1u) {
        guard.magic = 0x48575431u; guard.failed = 0; guard.pending = 0;
    }
    if (guard.pending) guard.failed++;
    guard.pending = 1;
    if (guard.failed >= 2u) { guard.failed = 0; guard.pending = 0; fm1_enter_uboot(); }
    fm1_irq_init();
#ifdef OP_WDTV2
    op_wd_route();
#endif
    for (d = _bss_start; d < _bss_end; d++) *d = 0;
    for (d = _bss_hi_start; d < _bss_hi_end; d++) *d = 0;
    for (d = _pool_tail_start; d < _pool_tail_end; d++) *d = 0;
    for (d = _bss_lo_start; d < _bss_lo_end; d++) *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++) *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++) *d = *s;
    op_pwr.vdc0 = (uint8_t)vdc0; op_pwr.vdc1 = (uint8_t)fm1_vdc14();
    op_pwr.sys0 = (uint8_t)sys0; op_pwr.sys1 = (uint8_t)fm1_sysvdd(); op_pwr.dcdc = (uint8_t)dcdc;
    op_pwr.rst = (uint8_t)rst0; op_pwr.pinr = (uint8_t)pinr0;
    fm1_guard_enable((OP_GUARD_STACK ? FM1_GUARD_STACK : 0) | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    app_main();
    for (;;) ;
}
