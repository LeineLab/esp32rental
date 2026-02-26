#pragma once

// LovyanGFX display configuration for 4.0" ESP32-32E (ST7796S + XPT2046)
// Touch shares the main SPI bus with the LCD.
// https://www.lcdwiki.com/4.0inch_ESP32-32E_Display

#include <LovyanGFX.hpp>
#include "config.h"

class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ST7796   _panel;
    lgfx::Bus_SPI        _bus;
    lgfx::Light_PWM      _light;
    lgfx::Touch_XPT2046  _touch;

public:
    LGFX() {
        // ── SPI bus (shared by LCD and touch) ─────────────────────────────────
        {
            auto cfg = _bus.config();
            cfg.spi_host    = VSPI_HOST;
            cfg.spi_mode    = 0;
            cfg.freq_write  = 40000000;
            cfg.freq_read   = 16000000;
            cfg.spi_3wire   = false;
            cfg.use_lock    = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk    = TFT_CLK;
            cfg.pin_mosi    = TFT_MOSI;
            cfg.pin_miso    = TFT_MISO;
            cfg.pin_dc      = TFT_DC;
            _bus.config(cfg);
            _panel.setBus(&_bus);
        }

        // ── ST7796S panel (native portrait 320×480) ───────────────────────────
        {
            auto cfg = _panel.config();
            cfg.pin_cs           = TFT_CS;
            cfg.pin_rst          = TFT_RST;
            cfg.pin_busy         = -1;
            cfg.panel_width      = 320;   // native portrait width
            cfg.panel_height     = 480;   // native portrait height
            cfg.offset_x         = 0;
            cfg.offset_y         = 0;
            cfg.offset_rotation  = 0;
            cfg.dummy_read_pixel = 8;
            cfg.dummy_read_bits  = 1;
            cfg.readable         = true;
            cfg.invert           = false;
            cfg.rgb_order        = false;
            cfg.dlen_16bit       = false;
            cfg.bus_shared       = true;  // shared with touch
            _panel.config(cfg);
        }

        // ── Backlight ─────────────────────────────────────────────────────────
        {
            auto cfg = _light.config();
            cfg.pin_bl      = TFT_BL;
            cfg.invert      = false;
            cfg.freq        = 44100;
            cfg.pwm_channel = 7;
            _light.config(cfg);
            _panel.setLight(&_light);
        }

        // ── XPT2046 touch (shares VSPI bus with LCD) ──────────────────────────
        // bus_shared=true makes LovyanGFX reuse the panel's SPI bus directly,
        // so there is no separate spi_bus_add_device call and no bus conflicts.
        // spi_host must be set explicitly; the default (host 0) is the flash bus.
        {
            auto cfg = _touch.config();
            cfg.pin_cs          = TOUCH_CS;
            cfg.pin_int         = TOUCH_IRQ;  // GPIO36 is input-only; use polling instead
            cfg.pin_sclk        = TFT_CLK;
            cfg.pin_mosi        = TFT_MOSI;
            cfg.pin_miso        = TFT_MISO;
            cfg.bus_shared      = true;       // open a separate SPI device on VSPI (not shared handle)
            cfg.spi_host        = VSPI_HOST;  // must match display bus — default would be flash SPI (host 0)
            cfg.freq            = 2500000;
            cfg.offset_rotation = 0;
            // With gfx.setRotation(1), LovyanGFX maps:
            //   landscape_x = (panel_height-1) - map(raw_y, y_min, y_max, 0, height-1)
            //   landscape_y = map(raw_x, x_min, x_max, 0, width-1)
            // The original manual code used map(x_raw, X_MAX, X_MIN, ...) — inverted X.
            // Replicate that by swapping x_min ↔ x_max here.
            // If touch axes feel wrong after flashing, try swapping y_min↔y_max or
            // swapping the x and y calibration pairs entirely.
            cfg.x_min           = TOUCH_CAL_X_MIN;  // inverted: 3800
            cfg.x_max           = TOUCH_CAL_X_MAX;  // inverted: 300
            cfg.y_min           = TOUCH_CAL_Y_MAX;  // 300
            cfg.y_max           = TOUCH_CAL_Y_MIN;  // 3800
            _touch.config(cfg);
            _panel.setTouch(&_touch);
        }

        setPanel(&_panel);
    }
};

extern LGFX gfx;
