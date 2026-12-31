/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2026 Ludwig V (ludwig-v)
 *
 * This file is part of open-my-nac.
 * https://github.com/ludwig-v/open-my-nac
 */

#ifndef OPEN_MY_NAC_OLED_UI_H
#define OPEN_MY_NAC_OLED_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OLED_W       128
#define OLED_H       64
#define OLED_PAGES   (OLED_H / 8)
#define OLED_FB_SIZE (OLED_W * OLED_PAGES)

typedef enum {
    OLED_INST_IDLE = 0,
    OLED_INST_RUNNING,
    OLED_INST_DONE,
    OLED_INST_FAIL,
} oled_inst_t;

typedef struct {
    bool        ap_on;
    bool        sta_on;
    bool        nac_on;
    oled_inst_t inst;
    char        nac_ip[46];
    char        step[44];
    char        fw[24];
    char        ssid[33];
} oled_status_t;

void oled_ui_splash(uint8_t *fb, const char *fw);
void oled_ui_status(uint8_t *fb, const oled_status_t *st);
const char *oled_ui_headline(const oled_status_t *st);
bool oled_pin_ok(int pin, int led_pin);

#endif /* OPEN_MY_NAC_OLED_UI_H */
