# OLED status display — design

**Date:** 2026-12-31
**Branch:** `oled-status-display`
**Status:** approved, revised after plan review

## Intent and why

Add a small 128×64 monochrome (yellow) I2C OLED to the ESP32-S3 board so the
operator can see what the firmware is doing — boot splash, then a live
readiness dashboard (Wi-Fi up, car/NAC connected, install progress) — without
opening the web page or decoding the single status LED.

Today the only local signal is one LED whose colour/blink encodes the whole
mission state (off / green-pulse / orange-blink / solid-green / solid-red). The
OLED is a richer version of that same signal: the same state, spelled out, with
an icon bar in the style of a media-player status strip.

This is intended as a **shipped firmware feature** (built into the prebuilt
images), not a bench-only hack, and is meant to be offered upstream. It must
therefore be optional and invisible on boards with no screen attached.

## Goals

- Boot splash on power-up (project name + fw version), briefly.
- Live status screen that reflects the existing firmware state in near-real-time
  (~3 Hz): SoftAP up, STA link, NAC/"vehicle" connected (+ its IP), install
  state and current step, fw version.
- Top icon bar that flips indicators on as each condition becomes true, in the
  spirit of the reference player screen the user shared.
- Graceful absence: a board with no OLED behaves exactly as today — no errors,
  no log spam, no measurable overhead.
- Runtime control that mirrors the existing `led` command: enable/disable,
  set pins, persisted in NVS.
- Self-contained: no new third-party/managed component; no bloat to the
  security-sensitive image.

## Non-goals

- No graphics beyond text + a few small 1-bit icons/bitmaps (no animations like
  the reference's VU meter; a minimal splash is fine).
- No touch, no buttons, no menu/interaction — display only.
- No SPI OLEDs, no other resolutions, no colour panels. SSD1306 128×64 I2C only.
- No new web-UI surface; the OLED mirrors existing state, it does not add state.
- Not changing the exploit, install, Wi-Fi, or LED behaviour.

## Anti-goals (would make this a failure even if it "works")

- Breaking or slowing boards without a screen.
- Dragging in a heavy dependency or raising the image's risk/footprint in a way
  that gets it rejected upstream.
- Blocking any firmware task: the OLED must never stall the install, USB, or
  Wi-Fi paths (I2C errors must be swallowed, draw must be off the hot paths).

## Constraints

- ESP32-S3 DevKitC-1 N16R8 class board; native USB-OTG is used by the exploit —
  do not touch GPIO19/20. Avoid strapping pins (0/3/45/46), the LED (GPIO48),
  and octal flash/PSRAM pins (26–37 on R8).
- Chosen default pins: **SDA = GPIO8, SCL = GPIO9** (free, exposed, adjacent on
  the S3 DevKitC-1). Overridable at runtime.
- OLED VDD goes to **3V3, never 5V**: module pull-ups may tie SDA/SCK to VDD and
  the S3 pins are not 5 V tolerant.
- Panel: generic 0.96"/1.3" 128×64 I2C module, 4-pin GND/VDD/SCK/SDA, 3–5 V,
  SSD1306 controller at I2C address **0x3C** (0x3D fallback). (If a unit turns
  out to be SH1106, that is a 2-byte column-offset tweak — note, not a redesign.)
- Build: ESP-IDF. Manifest currently `idf: ">=5.0"`.

## Approaches considered

- **A. Self-contained minimal driver, wired parallel to the LED (CHOSEN).**
  New `main/oled.c`/`oled.h`: a small SSD1306 driver over the IDF `i2c_master`
  API, a 1 KB framebuffer, a 6×8 ASCII font, a few icon bitmaps, and an
  `oled_task` that reads existing globals and redraws. NVS-backed `oled` console
  command mirroring `led`. Probe at init; absent screen → task never starts.
  Trade-off: ~200 lines + font table to own, but zero deps, predictable
  footprint, full control of the mono-yellow layout, best upstream fit.
- **B. Managed SSD1306 component.** Less code, but a third-party dep in a lean
  security firmware (churn, footprint, upstream resistance). Rejected.
- **C. Text-only mirror.** Simplest, but drops the splash + icon bar the user
  explicitly asked for. Rejected.

## Decided design (how)

### Files / wiring
- New `main/oled.c` + `main/oled.h`. Add `oled.c` to `main/CMakeLists.txt` SRCS.
- `app_main` calls `oled_init()` immediately after `led_init()` (main.c:1870).
- The state variables are `static` in main.c, so main.c fills an `oled_status_t`
  snapshot through `oled_get_status()`; oled.c never touches them directly.
- `main/CMakeLists.txt` has an explicit REQUIRES list: add `driver`.

### Driver (SSD1306)
- IDF **new `i2c_master` API** (`driver/i2c_master.h`), 400 kHz, internal
  pull-ups enabled (breadboard-safe; module pull-ups are additive and fine).
  This API requires IDF ≥ 5.2 — a deliberate call, noted for upstream; if a true
  5.0 floor is required later, the same driver can fall back to legacy
  `driver/i2c.h`. `idf_component.yml` is raised to `>=5.2`.
- Standard SSD1306 init sequence; 128×64; horizontal addressing mode; full
  framebuffer (128×64/8 = 1024 B) pushed each refresh (simple, fast enough at
  3 Hz; dirty-row optimisation optional, not required).
- 6×8 font covering printable ASCII (space..~). A handful of 1-bit icons for the
  bar (Wi-Fi/AP, STA link, car). Font/icons as `static const` tables in `oled.c`.
- All I2C calls check return and fail soft: on error, mark the panel dead and
  stop drawing (no retry storm, no logs beyond one line).

### Presence / graceful absence
- At `oled_init`: if disabled in NVS → return. Else create the I2C bus and
  `i2c_master_probe(0x3C)` (then 0x3D). No ACK → tear down the bus, do **not**
  start the task, log one `oled: no panel` line. Board behaves exactly as today.

### Task
- One `oled_task` (priority ~3, like the LED task; ~4 KB stack), 3 Hz loop.
- Boot: show splash (name + `v<NAC_FW_VERSION>`) for ~1.5 s, then the status
  screen.
- Redraw on change (compare a small rendered-state hash) to avoid pointless I2C
  traffic, same spirit as the LED's write-on-change.

### Console command (`oled`), NVS-backed, mirrors `led`
- `oled`           → show state (on/off, pins, panel present/addr).
- `oled on|off`    → enable/disable; off also blanks/sleeps the panel.
- `oled pins <sda> <scl>` → set pins (applied after reboot; reject equal pins,
  0, 3, 19, 20, 22-37, 45, 46, >48 and the current LED pin). `on` also needs a
  reboot when no panel was found at boot.
- Persist in the existing `openmy` NVS namespace: `oledon` (u8), `oledsda`,
  `oledscl` (u16). Defaults: on, SDA=8, SCL=9.
- Register alongside the existing command table in main.c and add a `help` line.

### Screen layout (21 x 8 characters of 6x8 px)
```
[AP] [STA] [CAR]      1.6.0     <- icons + fw (cut to fit)
-----------------------------
      INSTALLING                <- headline, double size, max 10 chars
AP OPEN-MY-NAC
car 192.168.4.2
-----------------------------
upload kit                      <- install step (cut to 21 chars)
```
Headline: `INSTALLING` (running), `FAILED` (failed), `SSH LIVE` (done and car
still on the AP), `CAR FOUND` (car on the AP), otherwise `WAITING`.

## Left to the builder

- Exact font/icon bitmaps and pixel positions within the layout above.
- Whether to add a dirty-row refresh optimisation (optional).
- SH1106 column-offset handling if the user's panel turns out to be SH1106
  (detectable/worst-case a 2-px horizontal shift; leave a `#define` for it).

## Verification

- Build: `idf.py build` clean (no new warnings beyond unavoidable).
- With panel on GPIO8/9: splash shows on boot; status screen tracks reality —
  join STA, watch STA icon; bring up a NAC (or fake a station join), watch CAR +
  IP + headline; run an install, watch INSTALLING… → SSH LIVE / FAILED with the
  step line.
- Without panel: boot is identical to current firmware, one `oled: no panel`
  log line, no errors, install/USB/Wi-Fi unaffected.
- `oled off` blanks the panel and survives reboot; `oled pins` persists.
