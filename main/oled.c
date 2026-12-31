/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2026 Ludwig V (ludwig-v)
 *
 * This file is part of open-my-nac.
 * https://github.com/ludwig-v/open-my-nac
 */

#include "oled.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#define TAG "nac"

/* Uncomment for SH1106 panels (picture shifted by 2 px / garbage at the edge) */
/* #define OLED_SH1106 */

#define OLED_DEF_SDA      8
#define OLED_DEF_SCL      9
#define OLED_I2C_HZ       400000
#define OLED_I2C_TMO_MS   100      /* a full frame takes ~25 ms */

static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;

static uint8_t  s_addr = 0;
static int      s_sda  = OLED_DEF_SDA;
static int      s_scl  = OLED_DEF_SCL;

static volatile bool s_want_on      = true;
static volatile bool s_task_running = false;
static volatile bool s_dead         = false;
static bool          s_probed       = false;

static uint8_t s_fb[OLED_FB_SIZE];
static uint8_t s_tx[1 + OLED_FB_SIZE];

static esp_err_t oled_tx_cmds(const uint8_t *cmds, size_t n)
{
    uint8_t buf[32];
    if (n + 1 > sizeof buf) return ESP_ERR_INVALID_SIZE;
    buf[0] = 0x00;
    memcpy(buf + 1, cmds, n);
    return i2c_master_transmit(s_dev, buf, n + 1, OLED_I2C_TMO_MS);
}

static esp_err_t oled_tx_data(const uint8_t *data, size_t n)
{
    if (n > OLED_FB_SIZE) return ESP_ERR_INVALID_SIZE;
    s_tx[0] = 0x40;
    memcpy(s_tx + 1, data, n);
    return i2c_master_transmit(s_dev, s_tx, n + 1, OLED_I2C_TMO_MS);
}

static esp_err_t oled_hw_init(void)
{
    static const uint8_t init_cmds[] = {
        0xAE,       /* display off */
        0xD5, 0x80, /* display clock divide */
        0xA8, 0x3F, /* multiplex ratio 64 */
        0xD3, 0x00, /* display offset 0 */
        0x40,       /* start line 0 */
        0x8D, 0x14, /* enable charge pump */
#ifdef OLED_SH1106
        0x20, 0x02, /* page addressing mode */
#else
        0x20, 0x00, /* horizontal addressing mode */
#endif
        0xA1,       /* segment remap */
        0xC8,       /* COM output scan direction */
        0xDA, 0x12, /* COM pins hardware config */
        0x81, 0xCF, /* contrast */
        0xD9, 0xF1, /* pre-charge period */
        0xDB, 0x40, /* VCOMH deselect level */
        0xA4,       /* entire display on (resume from RAM) */
        0xA6,       /* normal (non-inverted) display */
        0x2E,       /* deactivate scroll */
        0xAF,       /* display on */
    };
    return oled_tx_cmds(init_cmds, sizeof init_cmds);
}

static esp_err_t oled_flush(void)
{
#ifdef OLED_SH1106
    for (uint8_t page = 0; page < OLED_PAGES; page++) {
        uint8_t cmds[3] = { (uint8_t) (0xB0u | page), 0x02, 0x10 };
        esp_err_t e = oled_tx_cmds(cmds, sizeof cmds);
        if (e != ESP_OK) return e;
        e = oled_tx_data(&s_fb[page * OLED_W], OLED_W);
        if (e != ESP_OK) return e;
    }
    return ESP_OK;
#else
    static const uint8_t cmds[] = {
        0x21, 0, OLED_W - 1,     /* column address 0..127 */
        0x22, 0, OLED_PAGES - 1, /* page address 0..7 */
    };
    esp_err_t e = oled_tx_cmds(cmds, sizeof cmds);
    if (e != ESP_OK) return e;
    return oled_tx_data(s_fb, OLED_FB_SIZE);
#endif
}

static void oled_cleanup_i2c(void)
{
    if (s_dev) {
        i2c_master_bus_rm_device(s_dev);
        s_dev = NULL;
    }
    if (s_bus) {
        i2c_del_master_bus(s_bus);
        s_bus = NULL;
    }
}

static void oled_fail_stop(esp_err_t err)
{
    ESP_LOGI(TAG, "oled: i2c error (%s), stopping", esp_err_to_name(err));
    s_dead = true;
    s_task_running = false;
    oled_cleanup_i2c();
    vTaskDelete(NULL);
}

static void oled_task(void *arg)
{
    (void) arg;
    esp_err_t e = oled_hw_init();
    if (e != ESP_OK) {
        oled_fail_stop(e);
        return;
    }

    bool panel_on = true;
    oled_status_t st;
    oled_status_t prev_st;
    bool have_prev = false;

    oled_get_status(&st);
    oled_ui_splash(s_fb, st.fw);
    e = oled_flush();
    if (e != ESP_OK) {
        oled_fail_stop(e);
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(1500));

    for (;;) {
        bool want = s_want_on;
        if (!want && panel_on) {
            uint8_t cmd = 0xAE;
            e = oled_tx_cmds(&cmd, 1);
            if (e != ESP_OK) {
                oled_fail_stop(e);
                return;
            }
            panel_on = false;
        } else if (want && !panel_on) {
            uint8_t cmd = 0xAF;
            e = oled_tx_cmds(&cmd, 1);
            if (e != ESP_OK) {
                oled_fail_stop(e);
                return;
            }
            panel_on = true;
            have_prev = false;
        }

        if (panel_on) {
            oled_get_status(&st);
            if (!have_prev || memcmp(&st, &prev_st, sizeof st) != 0) {
                oled_ui_status(s_fb, &st);
                e = oled_flush();
                if (e != ESP_OK) {
                    oled_fail_stop(e);
                    return;
                }
                prev_st = st;
                have_prev = true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(333));
    }
}

void oled_init(void)
{
    int led_pin = oled_led_gpio();
    bool on = true;
    int sda = OLED_DEF_SDA;
    int scl = OLED_DEF_SCL;

    nvs_handle_t h;
    if (nvs_open("openmy", NVS_READONLY, &h) == ESP_OK) {
        uint8_t u8 = 1;
        uint16_t u16 = 0;
        if (nvs_get_u8(h, "oledon", &u8) == ESP_OK) on = (u8 != 0);
        if (nvs_get_u16(h, "oledsda", &u16) == ESP_OK) sda = (int) u16;
        if (nvs_get_u16(h, "oledscl", &u16) == ESP_OK) scl = (int) u16;
        nvs_close(h);
    }

    if (!oled_pin_ok(sda, led_pin) || !oled_pin_ok(scl, led_pin) || sda == scl) {
        sda = OLED_DEF_SDA;
        scl = OLED_DEF_SCL;
    }

    s_want_on = on;
    s_sda = sda;
    s_scl = scl;

    if (!on) return;

    if (!oled_pin_ok(sda, led_pin) || !oled_pin_ok(scl, led_pin) || sda == scl) {
        ESP_LOGI(TAG, "oled: pins %d/%d collide with led gpio %d, skipping",
                 sda, scl, led_pin);
        return;
    }

    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = -1,              /* auto: any free port */
        .sda_io_num = sda,
        .scl_io_num = scl,
        .glitch_ignore_cnt = 7,
        .flags = { .enable_internal_pullup = true },
    };
    esp_err_t e = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (e != ESP_OK) {
        ESP_LOGI(TAG, "oled: i2c bus init failed (%s)", esp_err_to_name(e));
        s_bus = NULL;
        return;
    }

    static const uint8_t addrs[2] = { 0x3C, 0x3D };
    s_probed = true;
    uint8_t found = 0;
    for (size_t i = 0; i < 2; i++) {
        if (i2c_master_probe(s_bus, addrs[i], OLED_I2C_TMO_MS) == ESP_OK) {
            found = addrs[i];
            break;
        }
    }
    if (!found) {
        oled_cleanup_i2c();
        ESP_LOGI(TAG, "oled: no panel");
        return;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = found,
        .scl_speed_hz = OLED_I2C_HZ,
    };
    e = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (e != ESP_OK) {
        ESP_LOGI(TAG, "oled: i2c add device failed (%s)", esp_err_to_name(e));
        oled_cleanup_i2c();
        return;
    }

    s_addr = found;
    s_task_running = true;
    if (xTaskCreate(oled_task, "oled", 4096, NULL, 3, NULL) != pdPASS) {
        s_task_running = false;
        oled_cleanup_i2c();
        s_addr = 0;
        ESP_LOGI(TAG, "oled: task create failed");
        return;
    }

    ESP_LOGI(TAG, "oled: 0x%02x on sda=%d scl=%d", (unsigned) s_addr, s_sda, s_scl);
}

static esp_err_t nvs_save_on(bool on)
{
    nvs_handle_t h;
    esp_err_t e = nvs_open("openmy", NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    e = nvs_set_u8(h, "oledon", on ? 1 : 0);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e;
}

static esp_err_t nvs_save_pins(int sda, int scl)
{
    nvs_handle_t h;
    esp_err_t e = nvs_open("openmy", NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    e = nvs_set_u16(h, "oledsda", (uint16_t) sda);
    if (e == ESP_OK) e = nvs_set_u16(h, "oledscl", (uint16_t) scl);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e;
}

static bool parse_two_ints(const char *s, int *a, int *b)
{
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return false;

    char *end = NULL;
    errno = 0;
    long v1 = strtol(s, &end, 10);
    if (errno != 0 || end == s || (*end != ' ' && *end != '\t')) return false;

    const char *p = end;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return false;

    errno = 0;
    long v2 = strtol(p, &end, 10);
    if (errno != 0 || end == p) return false;

    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return false;

    if (v1 < -1000 || v1 > 1000 || v2 < -1000 || v2 > 1000) return false;
    *a = (int) v1;
    *b = (int) v2;
    return true;
}

void oled_cmd(const char *args, char *out, size_t outsz)
{
    if (!args) args = "";
    while (*args == ' ' || *args == '\t') args++;

    if (!args[0]) {
        const char *pstate;
        char addr_buf[16];
        if (s_dead) {
            pstate = "dead";
        } else if (s_addr) {
            snprintf(addr_buf, sizeof addr_buf, "0x%02x", (unsigned) s_addr);
            pstate = addr_buf;
        } else {
            pstate = s_probed ? "absent" : "not probed";
        }
        snprintf(out, outsz,
                 "oled: %s  sda=%d scl=%d  panel=%s\n"
                 "  oled on|off\n"
                 "  oled pins <sda> <scl>",
                 s_want_on ? "on" : "off", s_sda, s_scl, pstate);
        return;
    }

    if (!strcmp(args, "on")) {
        esp_err_t e = nvs_save_on(true);
        if (e != ESP_OK) {
            snprintf(out, outsz, "oled: nvs save failed: %s", esp_err_to_name(e));
            return;
        }
        s_want_on = true;
        if (!s_task_running) {
            snprintf(out, outsz, "oled: on (reboot needed)");
        } else {
            snprintf(out, outsz, "oled: on");
        }
        return;
    }

    if (!strcmp(args, "off")) {
        esp_err_t e = nvs_save_on(false);
        if (e != ESP_OK) {
            snprintf(out, outsz, "oled: nvs save failed: %s", esp_err_to_name(e));
            return;
        }
        s_want_on = false;
        snprintf(out, outsz, "oled: off");
        return;
    }

    if (!strncmp(args, "pins", 4) && (args[4] == ' ' || args[4] == '\t' || args[4] == '\0')) {
        int sda = -1, scl = -1;
        if (!parse_two_ints(args + 4, &sda, &scl)) {
            snprintf(out, outsz, "oled: usage: oled pins <sda> <scl>");
            return;
        }
        int led_pin = oled_led_gpio();
        if (!oled_pin_ok(sda, led_pin) || !oled_pin_ok(scl, led_pin) || sda == scl) {
            snprintf(out, outsz, "oled: invalid pins (avoid 0,3,19,20,22-37,45,46,led=%d,equal)",
                     led_pin);
            return;
        }
        esp_err_t e = nvs_save_pins(sda, scl);
        if (e != ESP_OK) {
            snprintf(out, outsz, "oled: nvs save failed: %s", esp_err_to_name(e));
            return;
        }
        s_sda = sda;
        s_scl = scl;
        snprintf(out, outsz, "oled: pins sda=%d scl=%d (reboot to apply)", sda, scl);
        return;
    }

    snprintf(out, outsz, "oled: <on|off|pins <sda> <scl>>");
}
