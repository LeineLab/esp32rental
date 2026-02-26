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
    // XPT2046 touch is NOT registered with LovyanGFX — it tries to open the flash
    // SPI bus (host 0) by default, which fails.  Touch is handled directly via the
    // ESP-IDF SPI driver in main.cpp after LovyanGFX has initialised VSPI.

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
            cfg.use_lock    = false;  // single-threaded; locking causes deadlock on shared-bus touch reads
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

        setPanel(&_panel);
    }
};

extern LGFX gfx;
