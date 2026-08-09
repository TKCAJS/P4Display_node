# Sources for guition-jc1060p470-bsp

This library was originally written, sight-unseen, for a Guition
JC1060P470C-I-W-Y that had been ordered but not yet delivered.

**As of 2026-08-09 the display and touch paths are verified on hardware.** What
that covers: the JD9165 init table and DSI/DPI timings (the panel renders), the
backlight, and GT911 touch — pins, addressing, and orientation. The pin group
below marked *unverified* is still exactly that.

## Where the panel numbers come from

The vendor's own Arduino demo for this exact model, mirrored at
<https://github.com/cheops/JC1060P470C_I_W> (path
`1-Demo/Demo_Arduino/1_1_Lvgl_V8/esp32p4_arduino_mipi-dsi_lvgl/`):

| Value | Source file | Notes |
|---|---|---|
| 1024x600, LCD_RST=27, LCD_LED=23, TP SDA=7 SCL=8 RST=22 INT=21 | `pins_config.h` | |
| DSI 2 lanes @ 750 Mbps | `src/lcd/esp_lcd_jd9165.h` — `JD9165_PANEL_BUS_DSI_2CH_CONFIG` | |
| DPI 56 MHz, h 40/160/160, v 10/23/12 | `src/lcd/esp_lcd_jd9165.h` — `JD9165_1024_600_PANEL_60HZ_DPI_CONFIG` | ~62.7 Hz refresh |
| DSI-PHY LDO chan 3 @ 2500 mV | `src/lcd/jd9165_lcd.cpp` | |
| JD9165 init command table | `src/lcd/esp_lcd_jd9165.c` — `vendor_specific_init_default[]` | transcribed verbatim |
| JD9165 reset shape (hi 5ms / lo 10ms / hi 120ms) | `src/lcd/esp_lcd_jd9165.c` — `panel_jd9165_reset()` | |

The overall BSP structure (double-buffered present, dirty-band cache sync,
LEDC-PWM backlight, GT911 probe-both-addresses) is a port of the on-hardware
-proven `guition-jc4880p4-bsp` in this same repo.

## Deliberate departures from the vendor demo

1. **No `esp_lcd_jd9165` vendor component.** The init table is walked manually
   with `esp_lcd_panel_io_tx_param()`, matching how the 4.3" BSP handles the
   ST7701S. MADCTL=0x00 is prepended to the table since there is no vendor
   driver to send it.
2. **The demo's `rx_param(0x04)` panel-ID read is dropped** — diagnostic only,
   and 0x04 is also a page-1 register in the init table.
3. **GT911 `x_max`/`y_max` are 1024/600, not the demo's 600/1024.** The demo has
   them swapped relative to its own panel orientation; with `swap_xy = 0` that
   would clamp x at 600. Confirmed correct on hardware: taps land on target
   across the full width with `swap_xy`/`mirror_x`/`mirror_y` all 0.
4. **Backlight is LEDC PWM, not a plain GPIO**, so `board_p4_set_brightness()`
   works the same as on the 4.3" board.
5. **`num_fbs = 2`, not the demo's 1** — needed for the tear-free present path.
6. **The GT911 reset drives INT to select the I2C address.** Required here and
   absent from the 4.3" BSP, whose INT is not wired to the SoC. The GT911
   latches its address from the INT level as RST is released (low -> 0x5D,
   high -> 0x14), so a floating INT latches an arbitrary one. `driver_data` is
   also passed to `esp_lcd_touch_new_i2c_gt911()` so the vendor driver's own
   reset repeats that selection instead of doing a blind RST toggle — without
   it the chip moved to the other address mid-init and every register read
   NACKed with `ESP_ERR_INVALID_STATE`.

## Unverified guesses

`board_p4_1060_pins.h` carries the SD, C6-SDIO, audio and UART pin groups over
unchanged from the 4.3" JC4880P443, on the assumption that the shared
JC-ESP32P4-M3 module wires them identically. The vendor demo says nothing about
them. Re-check against the schematic before trusting SD logging or pit mode on
this board.

`boards/jc1060p4.json` inherits `chip_variant: esp32p4_es` from the 4.3" board
definition. No longer a worry: this unit boots with the flag set (its ROM
reports `esp32p4-eco2-20240710`), so the "Illegal instruction" failure the flag
guards against does not arise here.
