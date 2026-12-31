/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2026 Ludwig V (ludwig-v)
 *
 * This file is part of open-my-nac.
 * https://github.com/ludwig-v/open-my-nac
 */

#include "oled_ui.h"

#include <stdio.h>
#include <string.h>

/* 5x7 column-major font for printable ASCII 32..126 (bit 0 = top row). */
static const uint8_t s_font5x7[95][5] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00 }, /* ' ' */
    { 0x00, 0x00, 0x5f, 0x00, 0x00 }, /* '!' */
    { 0x00, 0x07, 0x00, 0x07, 0x00 }, /* '"' */
    { 0x14, 0x7f, 0x14, 0x7f, 0x14 }, /* '#' */
    { 0x24, 0x2a, 0x7f, 0x2a, 0x12 }, /* '$' */
    { 0x23, 0x13, 0x08, 0x64, 0x62 }, /* '%' */
    { 0x36, 0x49, 0x55, 0x22, 0x50 }, /* '&' */
    { 0x00, 0x05, 0x03, 0x00, 0x00 }, /* ''' */
    { 0x00, 0x1c, 0x22, 0x41, 0x00 }, /* '(' */
    { 0x00, 0x41, 0x22, 0x1c, 0x00 }, /* ')' */
    { 0x14, 0x08, 0x3e, 0x08, 0x14 }, /* '*' */
    { 0x08, 0x08, 0x3e, 0x08, 0x08 }, /* '+' */
    { 0x00, 0x50, 0x30, 0x00, 0x00 }, /* ',' */
    { 0x08, 0x08, 0x08, 0x08, 0x08 }, /* '-' */
    { 0x00, 0x60, 0x60, 0x00, 0x00 }, /* '.' */
    { 0x20, 0x10, 0x08, 0x04, 0x02 }, /* '/' */
    { 0x3e, 0x51, 0x49, 0x45, 0x3e }, /* '0' */
    { 0x00, 0x42, 0x7f, 0x40, 0x00 }, /* '1' */
    { 0x42, 0x61, 0x51, 0x49, 0x46 }, /* '2' */
    { 0x21, 0x41, 0x45, 0x4b, 0x31 }, /* '3' */
    { 0x18, 0x14, 0x12, 0x7f, 0x10 }, /* '4' */
    { 0x27, 0x45, 0x45, 0x45, 0x39 }, /* '5' */
    { 0x3c, 0x4a, 0x49, 0x49, 0x30 }, /* '6' */
    { 0x01, 0x71, 0x09, 0x05, 0x03 }, /* '7' */
    { 0x36, 0x49, 0x49, 0x49, 0x36 }, /* '8' */
    { 0x06, 0x49, 0x49, 0x29, 0x1e }, /* '9' */
    { 0x00, 0x36, 0x36, 0x00, 0x00 }, /* ':' */
    { 0x00, 0x56, 0x36, 0x00, 0x00 }, /* ';' */
    { 0x08, 0x14, 0x22, 0x41, 0x00 }, /* '<' */
    { 0x14, 0x14, 0x14, 0x14, 0x14 }, /* '=' */
    { 0x00, 0x41, 0x22, 0x14, 0x08 }, /* '>' */
    { 0x02, 0x01, 0x51, 0x09, 0x06 }, /* '?' */
    { 0x32, 0x49, 0x79, 0x41, 0x3e }, /* '@' */
    { 0x7e, 0x11, 0x11, 0x11, 0x7e }, /* 'A' */
    { 0x7f, 0x49, 0x49, 0x49, 0x36 }, /* 'B' */
    { 0x3e, 0x41, 0x41, 0x41, 0x22 }, /* 'C' */
    { 0x7f, 0x41, 0x41, 0x22, 0x1c }, /* 'D' */
    { 0x7f, 0x49, 0x49, 0x49, 0x41 }, /* 'E' */
    { 0x7f, 0x09, 0x09, 0x09, 0x01 }, /* 'F' */
    { 0x3e, 0x41, 0x49, 0x49, 0x7a }, /* 'G' */
    { 0x7f, 0x08, 0x08, 0x08, 0x7f }, /* 'H' */
    { 0x00, 0x41, 0x7f, 0x41, 0x00 }, /* 'I' */
    { 0x20, 0x40, 0x41, 0x3f, 0x01 }, /* 'J' */
    { 0x7f, 0x08, 0x14, 0x22, 0x41 }, /* 'K' */
    { 0x7f, 0x40, 0x40, 0x40, 0x40 }, /* 'L' */
    { 0x7f, 0x02, 0x0c, 0x02, 0x7f }, /* 'M' */
    { 0x7f, 0x04, 0x08, 0x10, 0x7f }, /* 'N' */
    { 0x3e, 0x41, 0x41, 0x41, 0x3e }, /* 'O' */
    { 0x7f, 0x09, 0x09, 0x09, 0x06 }, /* 'P' */
    { 0x3e, 0x41, 0x51, 0x21, 0x5e }, /* 'Q' */
    { 0x7f, 0x09, 0x19, 0x29, 0x46 }, /* 'R' */
    { 0x46, 0x49, 0x49, 0x49, 0x31 }, /* 'S' */
    { 0x01, 0x01, 0x7f, 0x01, 0x01 }, /* 'T' */
    { 0x3f, 0x40, 0x40, 0x40, 0x3f }, /* 'U' */
    { 0x1f, 0x20, 0x40, 0x20, 0x1f }, /* 'V' */
    { 0x3f, 0x40, 0x38, 0x40, 0x3f }, /* 'W' */
    { 0x63, 0x14, 0x08, 0x14, 0x63 }, /* 'X' */
    { 0x07, 0x08, 0x70, 0x08, 0x07 }, /* 'Y' */
    { 0x61, 0x51, 0x49, 0x45, 0x43 }, /* 'Z' */
    { 0x00, 0x7f, 0x41, 0x41, 0x00 }, /* '[' */
    { 0x02, 0x04, 0x08, 0x10, 0x20 }, /* '\' */
    { 0x00, 0x41, 0x41, 0x7f, 0x00 }, /* ']' */
    { 0x04, 0x02, 0x01, 0x02, 0x04 }, /* '^' */
    { 0x40, 0x40, 0x40, 0x40, 0x40 }, /* '_' */
    { 0x00, 0x01, 0x02, 0x04, 0x00 }, /* '`' */
    { 0x20, 0x54, 0x54, 0x54, 0x78 }, /* 'a' */
    { 0x7f, 0x48, 0x44, 0x44, 0x38 }, /* 'b' */
    { 0x38, 0x44, 0x44, 0x44, 0x20 }, /* 'c' */
    { 0x38, 0x44, 0x44, 0x48, 0x7f }, /* 'd' */
    { 0x38, 0x54, 0x54, 0x54, 0x18 }, /* 'e' */
    { 0x08, 0x7e, 0x09, 0x01, 0x02 }, /* 'f' */
    { 0x0c, 0x52, 0x52, 0x52, 0x3e }, /* 'g' */
    { 0x7f, 0x08, 0x04, 0x04, 0x78 }, /* 'h' */
    { 0x00, 0x44, 0x7d, 0x40, 0x00 }, /* 'i' */
    { 0x20, 0x40, 0x44, 0x3d, 0x00 }, /* 'j' */
    { 0x7f, 0x10, 0x28, 0x44, 0x00 }, /* 'k' */
    { 0x00, 0x41, 0x7f, 0x40, 0x00 }, /* 'l' */
    { 0x7c, 0x04, 0x18, 0x04, 0x78 }, /* 'm' */
    { 0x7c, 0x08, 0x04, 0x04, 0x78 }, /* 'n' */
    { 0x38, 0x44, 0x44, 0x44, 0x38 }, /* 'o' */
    { 0x7c, 0x14, 0x14, 0x14, 0x08 }, /* 'p' */
    { 0x08, 0x14, 0x14, 0x18, 0x7c }, /* 'q' */
    { 0x7c, 0x08, 0x04, 0x04, 0x08 }, /* 'r' */
    { 0x48, 0x54, 0x54, 0x54, 0x20 }, /* 's' */
    { 0x04, 0x3f, 0x44, 0x40, 0x20 }, /* 't' */
    { 0x3c, 0x40, 0x40, 0x20, 0x7c }, /* 'u' */
    { 0x1c, 0x20, 0x40, 0x20, 0x1c }, /* 'v' */
    { 0x3c, 0x40, 0x30, 0x40, 0x3c }, /* 'w' */
    { 0x44, 0x28, 0x10, 0x28, 0x44 }, /* 'x' */
    { 0x0c, 0x50, 0x50, 0x50, 0x3c }, /* 'y' */
    { 0x44, 0x64, 0x54, 0x4c, 0x44 }, /* 'z' */
    { 0x00, 0x08, 0x36, 0x41, 0x00 }, /* '{' */
    { 0x00, 0x00, 0x7f, 0x00, 0x00 }, /* '|' */
    { 0x00, 0x41, 0x36, 0x08, 0x00 }, /* '}' */
    { 0x10, 0x08, 0x08, 0x10, 0x08 }, /* '~' */
};

static inline void set_px(uint8_t *fb, int x, int y, bool on)
{
    if ((unsigned) x >= OLED_W || (unsigned) y >= OLED_H) return;
    uint8_t *cell = &fb[(y >> 3) * OLED_W + x];
    uint8_t mask = (uint8_t) (1u << (y & 7));
    if (on) *cell |= mask;
    else    *cell &= (uint8_t) ~mask;
}

static void draw_hline(uint8_t *fb, int y)
{
    for (int x = 0; x < OLED_W; x++) set_px(fb, x, y, true);
}

static void draw_char(uint8_t *fb, int x, int y, char c, int scale, bool on)
{
    unsigned char uc = (unsigned char) c;
    if (uc < 32 || uc > 126) uc = ' ';
    const uint8_t *glyph = s_font5x7[uc - 32];
    if (scale < 1) scale = 1;

    for (int col = 0; col < 5; col++) {
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (!((bits >> row) & 1u)) continue;
            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    set_px(fb, x + col * scale + sx, y + row * scale + sy, on);
                }
            }
        }
    }
}

static void draw_text(uint8_t *fb, int x, int y, const char *s, int scale,
                      int max_chars, bool on)
{
    if (!s) return;
    int adv = 6 * scale;
    for (int i = 0; s[i] && (max_chars <= 0 || i < max_chars); i++) {
        draw_char(fb, x + i * adv, y, s[i], scale, on);
    }
}

/* Draw a status badge: solid pill with cutout label when active,
 * plain label in a 1px outline when inactive. */
static void draw_badge(uint8_t *fb, int x, int y, const char *label, bool active)
{
    int len = (int) strlen(label);
    int w = len * 6 + 3; /* 2px left pad + 5*len + 1*(len-1) + 2px right pad */
    int h = 9;           /* y=0..8 */

    if (active) {
        for (int dy = 0; dy < h; dy++) {
            for (int dx = 0; dx < w; dx++) {
                set_px(fb, x + dx, y + dy, true);
            }
        }
        draw_text(fb, x + 2, y + 1, label, 1, len, false);
    } else {
        for (int dx = 0; dx < w; dx++) {
            set_px(fb, x + dx, y, true);
            set_px(fb, x + dx, y + h - 1, true);
        }
        for (int dy = 0; dy < h; dy++) {
            set_px(fb, x, y + dy, true);
            set_px(fb, x + w - 1, y + dy, true);
        }
        draw_text(fb, x + 2, y + 1, label, 1, len, true);
    }
}

const char *oled_ui_headline(const oled_status_t *st)
{
    if (!st) return "WAITING";
    if (st->inst == OLED_INST_RUNNING) return "INSTALLING";
    if (st->inst == OLED_INST_FAIL)    return "FAILED";
    if (st->inst == OLED_INST_DONE && st->nac_on) return "SSH LIVE";
    if (st->nac_on) return "CAR FOUND";
    return "WAITING";
}

void oled_ui_splash(uint8_t *fb, const char *fw)
{
    if (!fb) return;
    memset(fb, 0, OLED_FB_SIZE);

    draw_hline(fb, 6);
    draw_hline(fb, 57);

    const char *title = "open-my-nac";
    int tx = (OLED_W - (int) strlen(title) * 6) / 2;
    draw_text(fb, tx, 20, title, 1, 21, true);

    if (fw && fw[0]) {
        char vbuf[22];
        snprintf(vbuf, sizeof vbuf, "v%.20s", fw);
        int vx = (OLED_W - (int) strlen(vbuf) * 6) / 2;
        draw_text(fb, vx, 36, vbuf, 1, 21, true);
    }
}

void oled_ui_status(uint8_t *fb, const oled_status_t *st)
{
    if (!fb || !st) return;
    memset(fb, 0, OLED_FB_SIZE);

    /* Top bar: [AP] [STA] [CAR] badges + fw right-aligned */
    draw_badge(fb, 0,  0, "AP",  st->ap_on);
    draw_badge(fb, 17, 0, "STA", st->sta_on);
    draw_badge(fb, 40, 0, "CAR", st->nac_on);

    if (st->fw[0]) {
        int fw_len = (int) strlen(st->fw);
        if (fw_len > 10) fw_len = 10; /* 10 * 6 = 60px -> x >= 68 */
        draw_text(fb, OLED_W - fw_len * 6, 1, st->fw, 1, fw_len, true);
    }

    draw_hline(fb, 10);

    /* Centred double-size headline (max 10 chars) */
    const char *hl = oled_ui_headline(st);
    int hlen = (int) strlen(hl);
    if (hlen > 10) hlen = 10;
    int hx = (OLED_W - hlen * 12) / 2;
    draw_text(fb, hx, 14, hl, 2, 10, true);

    /* AP + car IP lines (cut to 21 chars) */
    char line[22];
    if (st->ap_on) {
        snprintf(line, sizeof line, "AP %.18s", st->ssid[0] ? st->ssid : "OPEN-MY-NAC");
    } else {
        snprintf(line, sizeof line, "AP off");
    }
    draw_text(fb, 0, 32, line, 1, 21, true);

    if (st->nac_on && st->nac_ip[0]) {   /* main.c keeps the last IP after the car leaves */
        snprintf(line, sizeof line, "car %.17s", st->nac_ip);
    } else {
        snprintf(line, sizeof line, "car -");
    }
    draw_text(fb, 0, 42, line, 1, 21, true);

    draw_hline(fb, 52);

    /* Bottom step line (cut to 21 chars) */
    draw_text(fb, 0, 55, st->step[0] ? st->step : "idle", 1, 21, true);
}

bool oled_pin_ok(int pin, int led_pin)
{
    if (pin < 0 || pin > 48) return false;
    if (pin == 0 || pin == 3 || pin == 19 || pin == 20 || pin == 45 || pin == 46) {
        return false;
    }
    if (pin >= 22 && pin <= 37) return false;
    if (pin == led_pin) return false;
    return true;
}
