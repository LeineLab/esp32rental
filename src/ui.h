#pragma once
#include <lvgl.h>
#include "i18n.h"
#include "api.h"

// App states
enum class AppState {
    LOGGED_OUT,
    NOT_AUTHORIZED,
    LOGGED_IN,
    RETURNING,
    RENTING,
};

// Max items in the rent list
#define MAX_SCANNED_ITEMS 16

struct ScannedItem {
    char      tid[42];
    char      name[64];
    int       rental_id;        // -1 = free
    uint64_t  rented_by_id;     // 0 = free
    char      rented_by[64];    // empty = free
    lv_obj_t *row_obj;          // LVGL row container (for deletion)
};

// ── Initialise all LVGL screens ───────────────────────────────────────────────
void ui_init(lv_disp_t *disp);

// ── Transition functions ──────────────────────────────────────────────────────
void ui_show_logged_out();
void ui_show_not_authorized();
void ui_show_logged_in(const char *name);
void ui_show_returning();
void ui_show_renting();

// ── Events from hardware / API ────────────────────────────────────────────────

// Called when NFC card scanned on logged-out screen.
// Triggers API check; transitions to LOGGED_IN or NOT_AUTHORIZED.
void ui_on_nfc_scanned(uint64_t nfc_id);

// Called when UHF tag detected in RETURNING mode.
void ui_on_uhf_return(const char *tid);

// Called when UHF tag detected in RENTING mode.
void ui_on_uhf_rent(const char *tid);

// ── OTA progress screen ───────────────────────────────────────────────────────
// Call from ArduinoOTA callbacks.  percent 0–100.
// Also drives lv_timer_handler() so the display updates during the transfer.
void ui_show_ota(int percent);

// ── Periodic update (call from main loop) ─────────────────────────────────────
void ui_tick();

// Current state
AppState ui_get_state();

// Backlight control (0–255)
void ui_set_brightness(uint8_t value);
