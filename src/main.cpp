#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <lvgl.h>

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
// ── XPT2046 touch via LovyanGFX built-in driver ───────────────────────────────
// Touch is registered in display.h (lgfx::Touch_XPT2046, bus_shared=false,
// spi_host=VSPI_HOST).  LovyanGFX adds a separate SPI device for touch on the
// same VSPI bus and coordinates reads with display flushes via its bus lock.
// gfx.getTouch() is safe to call from within lv_timer_handler() because LVGL
// reads input devices before issuing display flushes in the same tick.

static void lvgl_touch_cb(lv_indev_drv_t *, lv_indev_data_t *data) {
    uint16_t x, y;
    if (gfx.getTouch(&x, &y)) {
        data->state   = LV_INDEV_STATE_PRESSED;
        data->point.x = x;
        data->point.y = y;
        // Serial.print(x);
        // Serial.write('\t');
        // Serial.println(y);
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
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
