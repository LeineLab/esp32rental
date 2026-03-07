#pragma once

// ── Colour palette for the ESP32 rental station UI ────────────────────────────
// All values are 24-bit RGB suitable for lv_color_hex().
// Edit here to retheme the entire UI.

// ── Backgrounds ───────────────────────────────────────────────────────────────
#define CLR_BG              0x1a1a2e   // base screen surface
#define CLR_BG_RAISED       0x16213e   // elevated surface: cards, list bg, overlays
#define CLR_BG_TRACK        0x666666   // progress bar track

// ── Borders ───────────────────────────────────────────────────────────────────
#define CLR_BORDER          0x333366   // subtle border (list container)
#define CLR_ACCENT          0x4a90d9   // accent blue: active borders, highlight text

// ── Text ──────────────────────────────────────────────────────────────────────
#define CLR_TEXT_PRIMARY    0xe0e0e0   // main labels and titles
#define CLR_TEXT_SECONDARY  0xaaaaaa   // hints, secondary info
#define CLR_TEXT_MUTED      0x999999   // very faint placeholder (empty list)
#define CLR_TEXT_BODY       0xcccccc   // modal / dialog body text
#define CLR_TEXT_ITEM       0xddffdd   // available item name in rent list

// ── Status ────────────────────────────────────────────────────────────────────
#define CLR_SUCCESS         0x2ecc71   // green: confirmed, WiFi ok, rent/confirm btns
#define CLR_SUCCESS_BG      0x145214   // success popup background
#define CLR_WARNING         0xff9900   // orange: offline, already-rented item
#define CLR_ERROR           0xff6b6b   // red: error text, not-authorized, error border
#define CLR_ERROR_BG        0x521414   // error popup background
#define CLR_DANGER          0xcc3333   // dark red: destructive action (delete button)
#define CLR_INFO            0x3498db   // blue: secondary action (return button)

// ── Buttons ───────────────────────────────────────────────────────────────────
#define CLR_BTN_SECONDARY   0x555577   // muted: logout, back, cancel buttons
