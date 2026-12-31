/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2026 Ludwig V (ludwig-v)
 *
 * This file is part of open-my-nac.
 * https://github.com/ludwig-v/open-my-nac
 */

#ifndef OPEN_MY_NAC_OLED_H
#define OPEN_MY_NAC_OLED_H

#include <stddef.h>
#include "oled_ui.h"

void oled_init(void);
void oled_cmd(const char *args, char *out, size_t outsz);

/* Implemented in main.c */
void oled_get_status(oled_status_t *st);
int  oled_led_gpio(void);

#endif /* OPEN_MY_NAC_OLED_H */
