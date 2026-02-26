#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <lvgl.h>
#include <driver/spi_master.h>

#include "config.h"
#include "display.h"
#include "i18n.h"
#include "api.h"
#include "nfc_reader.h"
#include "uhf_reader.h"
#include "ui.h"
#include "led.h"

// ── Global display instance ───────────────────────────────────────────────────
LGFX gfx;

// Global language pointer (defined in i18n.h as extern)
const Lang *g_lang = &LANG_EN;

// ── LVGL display buffer ───────────────────────────────────────────────────────
static const int LVGL_BUF_LINES = 20;
static lv_color_t buf1[DISP_WIDTH * LVGL_BUF_LINES];
static lv_color_t buf2[DISP_WIDTH * LVGL_BUF_LINES];
static lv_disp_draw_buf_t draw_buf;
static lv_disp_drv_t      disp_drv;
static lv_indev_drv_t     touch_drv;

// ── LVGL callbacks ────────────────────────────────────────────────────────────

static void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    uint32_t w = area->x2 - area->x1 + 1;
    uint32_t h = area->y2 - area->y1 + 1;
    gfx.startWrite();
    gfx.setAddrWindow(area->x1, area->y1, w, h);
    gfx.writePixels((lgfx::rgb565_t *)color_p, w * h);
    gfx.endWrite();
    lv_disp_flush_ready(drv);
}

#if TOUCH_ENABLED
// ── XPT2046 touch via direct ESP-IDF SPI ─────────────────────────────────────
// LovyanGFX's built-in XPT2046 driver defaults spi_host=0 (flash bus) and fails
// to initialise.  We add the touch chip as a second device on the already-open
// VSPI bus (host 2) after gfx.init(), then read it ourselves before each
// lv_timer_handler() call so we never overlap with display flushes.

static spi_device_handle_t g_touch_spi = nullptr;
static lv_indev_data_t     g_touch_buf = {};

static bool touch_spi_init() {
    pinMode(TOUCH_CS,  OUTPUT);
    digitalWrite(TOUCH_CS, HIGH);
    pinMode(TOUCH_IRQ, INPUT);

    spi_device_interface_config_t cfg = {};
    cfg.clock_speed_hz = 2000000;   // XPT2046 max 2.5 MHz
    cfg.mode           = 0;
    cfg.spics_io_num   = TOUCH_CS;
    cfg.queue_size     = 1;
    cfg.flags          = SPI_DEVICE_NO_DUMMY;

    esp_err_t r = spi_bus_add_device(VSPI_HOST, &cfg, &g_touch_spi);
    if (r != ESP_OK) {
        Serial.printf("Touch SPI add_device failed: %d\n", r);
        return false;
    }
    Serial.println("Touch: XPT2046 on VSPI OK");
    return true;
}

// Send one XPT2046 command and return the 12-bit ADC result.
static int xpt2046_read_raw(uint8_t cmd) {
    uint8_t tx[3] = { cmd, 0, 0 };
    uint8_t rx[3] = { 0,   0, 0 };
    spi_transaction_t t = {};
    t.length    = 24;
    t.tx_buffer = tx;
    t.rx_buffer = rx;
    spi_device_polling_transmit(g_touch_spi, &t);
    // Response: 1 null bit + 12 data bits packed into bytes 1–2
    return (((int)rx[1] << 8) | rx[2]) >> 3;
}

static void touch_update() {
    if (!g_touch_spi || digitalRead(TOUCH_IRQ) == HIGH) {
        g_touch_buf.state = LV_INDEV_STATE_RELEASED;
        return;
    }

    // Average a few samples to reduce noise
    int x_sum = 0, y_sum = 0;
    for (int i = 0; i < 4; i++) {
        x_sum += xpt2046_read_raw(0xD0);  // X position
        y_sum += xpt2046_read_raw(0x90);  // Y position
    }
    int x_raw = x_sum / 4;
    int y_raw = y_sum / 4;

    // Landscape rotation 1 (90° CW from portrait): swap X/Y axes and invert X.
    // Adjust TOUCH_CAL values in config.h if the mapping feels wrong or mirrored.
    int sx = map(y_raw, TOUCH_CAL_Y_MIN, TOUCH_CAL_Y_MAX, DISP_WIDTH  - 1, 0);
    int sy = map(x_raw, TOUCH_CAL_X_MAX, TOUCH_CAL_X_MIN, 0, DISP_HEIGHT - 1);
    sx = constrain(sx, 0, DISP_WIDTH  - 1);
    sy = constrain(sy, 0, DISP_HEIGHT - 1);

    g_touch_buf.state   = LV_INDEV_STATE_PRESSED;
    g_touch_buf.point.x = sx;
    g_touch_buf.point.y = sy;
}

static void lvgl_touch_cb(lv_indev_drv_t *, lv_indev_data_t *data) {
    *data = g_touch_buf;   // serve buffered data — no SPI inside this callback
}
#endif

// ── WiFi ──────────────────────────────────────────────────────────────────────

static void wifi_connect() {
    Serial.print("Connecting to WiFi");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 30) {
        delay(500);
        Serial.print('.');
        attempts++;
    }
    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\nWiFi OK — IP: %s\n", WiFi.localIP().toString().c_str());
    } else {
        Serial.println("\nWiFi FAILED — continuing without network");
    }
}

// ── Setup ─────────────────────────────────────────────────────────────────────

void setup() {
    // Serial0 is shared with the UHF reader — init at the same baud rate.
    // USB serial monitor should also be set to UHF_BAUD (38400).
    Serial.begin(UHF_BAUD);
    Serial.println("ESP32 Rental Station booting...");

    // ── Display ────────────────────────────────────────────────────────────────
    gfx.init();
    gfx.setRotation(1);   // landscape
    gfx.setBrightness(BRIGHTNESS_FULL);
    gfx.fillScreen(TFT_BLACK);

#if TOUCH_ENABLED
    // ── Touch (XPT2046 on VSPI, added after LovyanGFX has opened the bus) ─────
    touch_spi_init();
#endif

    // ── LVGL ──────────────────────────────────────────────────────────────────
    lv_init();

    lv_disp_draw_buf_init(&draw_buf, buf1, buf2, DISP_WIDTH * LVGL_BUF_LINES);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = DISP_WIDTH;
    disp_drv.ver_res  = DISP_HEIGHT;
    disp_drv.flush_cb = lvgl_flush_cb;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_t *disp = lv_disp_drv_register(&disp_drv);

#if TOUCH_ENABLED
    lv_indev_drv_init(&touch_drv);
    touch_drv.type    = LV_INDEV_TYPE_POINTER;
    touch_drv.read_cb = lvgl_touch_cb;
    lv_indev_drv_register(&touch_drv);
#endif

    // ── WiFi ──────────────────────────────────────────────────────────────────
    wifi_connect();

    // ── OTA ───────────────────────────────────────────────────────────────────
    ArduinoOTA.setHostname(OTA_HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASSWORD);

    ArduinoOTA.onStart([]() {
        led_blue();
        ui_show_ota(0);
    });

    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        ui_show_ota((int)((progress * 100u) / total));
    });

    ArduinoOTA.onEnd([]() {
        ui_show_ota(100);
        led_green();
        delay(400);
    });

    ArduinoOTA.onError([](ota_error_t error) {
        led_red();
        Serial.printf("OTA error [%u]\n", error);
    });

    ArduinoOTA.begin();
    Serial.printf("OTA ready — hostname: %s\n", OTA_HOSTNAME);

    // ── API ───────────────────────────────────────────────────────────────────
    api_init();

    // ── LED ───────────────────────────────────────────────────────────────────
    led_init();
    led_blue();   // blue = booting

    // ── NFC ───────────────────────────────────────────────────────────────────
    if (!nfc_init()) {
        Serial.println("WARNING: NFC reader not found — check wiring");
    }

    // ── UHF RFID ──────────────────────────────────────────────────────────────
    uhf_init();

    // ── UI ────────────────────────────────────────────────────────────────────
    ui_init(disp);

    led_off();    // boot done
    Serial.println("Boot complete.");
}

// ── Loop ──────────────────────────────────────────────────────────────────────

void loop() {
    // Handle OTA requests (non-blocking when idle)
    ArduinoOTA.handle();

#if TOUCH_ENABLED
    // Sample touch while SPI bus is idle — must happen BEFORE lv_timer_handler()
    // so the callback just serves buffered data without touching the SPI bus.
    touch_update();
#endif

    // Drive LVGL
    lv_timer_handler();

    // Parse UHF serial stream
    uhf_poll();

    // Process NFC tags
    if (nfc_available()) {
        NfcTag tag;
        if (nfc_read(tag)) {
            AppState state = ui_get_state();
            if (state == AppState::LOGGED_OUT) {
                ui_on_nfc_scanned(tag.uid_int);
            }
            // NFC not used in returning/renting (UHF is used there)
        }
    }

    // Process UHF tags
    if (uhf_available()) {
        char tid[42];
        if (uhf_read(tid, sizeof(tid))) {
            AppState state = ui_get_state();
            if (state == AppState::RETURNING) {
                ui_on_uhf_return(tid);
            } else if (state == AppState::RENTING) {
                ui_on_uhf_rent(tid);
            }
        }
    }

    // Periodic state machine updates (timeouts, dimming, login)
    ui_tick();

    delay(5);
}
