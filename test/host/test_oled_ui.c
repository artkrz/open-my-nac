/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2026 Ludwig V (ludwig-v)
 *
 * This file is part of open-my-nac.
 * https://github.com/ludwig-v/open-my-nac
 */

#include "oled_ui.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void dump_fb(const char *label, const uint8_t *fb)
{
    printf("=== %s ===\n", label);
    for (int y = 0; y < OLED_H; y++) {
        putchar('|');
        for (int x = 0; x < OLED_W; x++) {
            uint8_t byte = fb[(y >> 3) * OLED_W + x];
            putchar(((byte >> (y & 7)) & 1u) ? '#' : ' ');
        }
        printf("|\n");
    }
}

static void test_headlines(void)
{
    oled_status_t st;
    memset(&st, 0, sizeof st);

    /* IDLE, no car -> WAITING */
    assert(strcmp(oled_ui_headline(&st), "WAITING") == 0);

    /* IDLE, car on AP -> CAR FOUND */
    st.nac_on = true;
    assert(strcmp(oled_ui_headline(&st), "CAR FOUND") == 0);

    /* RUNNING -> INSTALLING (with or without car) */
    st.inst = OLED_INST_RUNNING;
    assert(strcmp(oled_ui_headline(&st), "INSTALLING") == 0);
    st.nac_on = false;
    assert(strcmp(oled_ui_headline(&st), "INSTALLING") == 0);

    /* FAIL -> FAILED (with or without car) */
    st.inst = OLED_INST_FAIL;
    assert(strcmp(oled_ui_headline(&st), "FAILED") == 0);
    st.nac_on = true;
    assert(strcmp(oled_ui_headline(&st), "FAILED") == 0);

    /* DONE, car on AP -> SSH LIVE */
    st.inst = OLED_INST_DONE;
    st.nac_on = true;
    assert(strcmp(oled_ui_headline(&st), "SSH LIVE") == 0);

    /* DONE, car gone -> WAITING */
    st.nac_on = false;
    assert(strcmp(oled_ui_headline(&st), "WAITING") == 0);
}

static void test_guard_bytes(void)
{
    struct {
        uint8_t pre[64];
        uint8_t fb[OLED_FB_SIZE];
        uint8_t post[64];
    } buf;
    memset(buf.pre, 0xA5, sizeof buf.pre);
    memset(buf.post, 0x5A, sizeof buf.post);

    oled_ui_splash(buf.fb, "1.6.0-very-long-firmware-string-overflow");
    for (size_t i = 0; i < sizeof buf.pre; i++) assert(buf.pre[i] == 0xA5);
    for (size_t i = 0; i < sizeof buf.post; i++) assert(buf.post[i] == 0x5A);

    oled_status_t st;
    memset(&st, 0, sizeof st);
    st.ap_on = true;
    st.sta_on = true;
    st.nac_on = true;
    st.inst = OLED_INST_RUNNING;
    memset(st.nac_ip, '9', sizeof st.nac_ip - 1);
    memset(st.step, 'X', sizeof st.step - 1);
    memset(st.fw, 'F', sizeof st.fw - 1);
    memset(st.ssid, 'S', sizeof st.ssid - 1);

    oled_ui_status(buf.fb, &st);
    for (size_t i = 0; i < sizeof buf.pre; i++) assert(buf.pre[i] == 0xA5);
    for (size_t i = 0; i < sizeof buf.post; i++) assert(buf.post[i] == 0x5A);
}

static void test_pins(void)
{
    const int led = 48;
    const int bad[] = { -5, -1, 0, 3, 19, 20, 22, 26, 30, 37, 45, 46, 48, 49, 100 };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        assert(!oled_pin_ok(bad[i], led));
    }

    const int good[] = { 1, 2, 4, 8, 9, 18, 21, 38, 44, 47 };
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
        assert(oled_pin_ok(good[i], led));
    }

    /* LED collision check with custom LED pin */
    assert(!oled_pin_ok(8, 8));
    assert(oled_pin_ok(48, 10));
}

static void test_icons_differ(void)
{
    uint8_t fb_off[OLED_FB_SIZE];
    uint8_t fb_ap[OLED_FB_SIZE];
    uint8_t fb_sta[OLED_FB_SIZE];
    uint8_t fb_car[OLED_FB_SIZE];

    oled_status_t st;
    memset(&st, 0, sizeof st);
    snprintf(st.fw, sizeof st.fw, "1.6.0");
    snprintf(st.ssid, sizeof st.ssid, "OPEN-MY-NAC");

    oled_ui_status(fb_off, &st);

    st.ap_on = true;
    oled_ui_status(fb_ap, &st);
    /* AP badge is in page 0..1, x=0..14 */
    assert(memcmp(fb_off, fb_ap, 15) != 0);

    st.ap_on = false;
    st.sta_on = true;
    oled_ui_status(fb_sta, &st);
    /* STA badge is in page 0..1, x=17..37 */
    assert(memcmp(fb_off + 17, fb_sta + 17, 21) != 0);

    st.sta_on = false;
    st.nac_on = true;
    oled_ui_status(fb_car, &st);
    /* CAR badge is in page 0..1, x=40..60 */
    assert(memcmp(fb_off + 40, fb_car + 40, 21) != 0);
}

static void test_stale_ip_hidden(void)
{
    uint8_t with_ip[OLED_FB_SIZE], without[OLED_FB_SIZE];
    oled_status_t st;
    memset(&st, 0, sizeof st);
    oled_ui_status(without, &st);
    snprintf(st.nac_ip, sizeof st.nac_ip, "192.168.4.2");
    oled_ui_status(with_ip, &st);
    assert(memcmp(with_ip, without, sizeof without) == 0);
    st.nac_on = true;
    oled_ui_status(with_ip, &st);
    assert(memcmp(with_ip + 5 * OLED_W, without + 5 * OLED_W, OLED_W) != 0);
}

int main(int argc, char **argv)
{
    bool dump = (argc > 1 && strcmp(argv[1], "--dump") == 0);

    test_headlines();
    test_guard_bytes();
    test_pins();
    test_icons_differ();
    test_stale_ip_hidden();

    if (dump) {
        uint8_t fb[OLED_FB_SIZE];
        oled_ui_splash(fb, "1.6.0");
        dump_fb("SPLASH", fb);

        oled_status_t st;
        memset(&st, 0, sizeof st);
        st.ap_on = true;
        snprintf(st.fw, sizeof st.fw, "1.6.0");
        snprintf(st.ssid, sizeof st.ssid, "OPEN-MY-NAC");
        snprintf(st.step, sizeof st.step, "idle");
        oled_ui_status(fb, &st);
        dump_fb("WAITING", fb);

        st.sta_on = true;
        st.nac_on = true;
        snprintf(st.nac_ip, sizeof st.nac_ip, "192.168.4.2");
        oled_ui_status(fb, &st);
        dump_fb("CAR FOUND", fb);

        st.inst = OLED_INST_RUNNING;
        snprintf(st.step, sizeof st.step, "upload kit");
        oled_ui_status(fb, &st);
        dump_fb("INSTALLING", fb);

        st.inst = OLED_INST_DONE;
        snprintf(st.step, sizeof st.step, "ssh active");
        oled_ui_status(fb, &st);
        dump_fb("SSH LIVE", fb);

        st.inst = OLED_INST_FAIL;
        snprintf(st.step, sizeof st.step, "no shell");
        oled_ui_status(fb, &st);
        dump_fb("FAILED", fb);
    }

    printf("test_oled_ui: all assertions passed\n");
    return 0;
}
