#include "ui.h"
#include "config.h"
#include "colors.h"
#include "display.h"
#include "led.h"
#include <Arduino.h>
#include <WiFi.h>
#include <set>
#include <string>
#include <vector>

// ── Font aliases ───────────────────────────────────────────────────────────────
// When LVGL_EXT_FONTS is defined (see platformio.ini), custom font files in
// src/fonts/ are used — these cover ASCII + Latin Extended (umlauts etc.).
// Without the flag the built-in LVGL Montserrat fonts are used (ASCII only).
// Run scripts/gen_fonts.sh to generate the custom font files, then uncomment
// -DLVGL_EXT_FONTS in platformio.ini.
#ifdef LVGL_EXT_FONTS
  #define MY_FONT_14 (&montserrat_ext_14)
  #define MY_FONT_20 (&montserrat_ext_20)
  #define MY_FONT_24 (&montserrat_ext_24)
  #define MY_FONT_28 (&montserrat_ext_28)
#else
  #define MY_FONT_14 (&lv_font_montserrat_14)
  #define MY_FONT_20 (&lv_font_montserrat_20)
  #define MY_FONT_24 (&lv_font_montserrat_24)
  #define MY_FONT_28 (&lv_font_montserrat_28)
#endif

// ── Globals ───────────────────────────────────────────────────────────────────

static AppState      g_state        = AppState::LOGGED_OUT;
static uint64_t      g_nfc_id       = 0;
static char          g_user_name[64] = {};
static unsigned long g_state_enter   = 0;
static lv_disp_t    *g_disp         = nullptr;

// Screens
static lv_obj_t *scr_logout  = nullptr;
static lv_obj_t *scr_noauth  = nullptr;
static lv_obj_t *scr_home    = nullptr;
static lv_obj_t *scr_return  = nullptr;
static lv_obj_t *scr_rent    = nullptr;

// Dynamic labels that need text updates
static lv_obj_t *lbl_lang_btn    = nullptr;   // on logged-out screen
static lv_obj_t *lbl_wifi_status = nullptr;   // on logged-out screen
static lv_obj_t *lbl_hello       = nullptr;   // on home screen
static lv_obj_t *lbl_ret_status  = nullptr;   // on return screen

// Home screen — button labels for language switching
static lv_obj_t *lbl_btn_rent    = nullptr;
static lv_obj_t *lbl_btn_return  = nullptr;
static lv_obj_t *lbl_btn_logout  = nullptr;

// Return screen — labels for language switching
static lv_obj_t *lbl_return_title   = nullptr;
static lv_obj_t *lbl_ret_back_btn   = nullptr;

// Rent screen — labels for language switching
static lv_obj_t *lbl_rent_title     = nullptr;
static lv_obj_t *lbl_rent_back_btn  = nullptr;

// Rent list container (scrollable)
static lv_obj_t *rent_list_cont = nullptr;
static lv_obj_t *lbl_rent_hint  = nullptr;
static lv_obj_t *btn_confirm    = nullptr;
static lv_obj_t *lbl_confirm    = nullptr;

// Scanned items for rent mode
static std::vector<ScannedItem> g_items;

// Per-session deduplication: TIDs processed in the current RETURNING/RENTING session
static std::set<std::string> g_scanned_tids;

// Pending NFC ID for async login flow
static uint64_t      g_pending_nfc      = 0;
static bool          g_login_pending    = false;
// Cooldown after an unknown-card scan so the same card doesn't retrigger immediately
static unsigned long g_nfc_cooldown_until = 0;

// Please wait overlays
static lv_timer_t *g_popup_timer  = nullptr;
static lv_obj_t   *g_popup_obj    = nullptr;
static lv_obj_t   *g_loading_obj  = nullptr;  // "please wait" overlay during blocking API calls
static bool        g_confirm_pending = false;  // deferred confirm from button callback
static int         g_delete_pending_idx = -1;  // item index pending delete confirmation

// Function Prototypes
static void show_popup(const char *msg, bool success);
static void hide_loading();
static void cb_delete_item(lv_event_t *e);  // forward-declared for do_delete_item

// ── Helpers ───────────────────────────────────────────────────────────────────

static void set_state(AppState s) {
    g_state = s;
    g_state_enter = millis();
}

static lv_obj_t *make_screen() {
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(CLR_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    return scr;
}

static lv_obj_t *make_btn(lv_obj_t *parent, const char *text,
                           lv_color_t bg, lv_event_cb_t cb, void *user_data = nullptr) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_style_bg_color(btn, bg, 0);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(lbl, MY_FONT_20, 0);
    lv_obj_center(lbl);
    return btn;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
                              const lv_font_t *font, lv_color_t color) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, color, 0);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl, 440);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    return lbl;
}

// ── Screen: Logged Out ────────────────────────────────────────────────────────

static void cb_lang(lv_event_t *e) {
    g_lang = (g_lang == &LANG_EN) ? &LANG_DE : &LANG_EN;

    // Logged-out screen
    lv_label_set_text(lbl_lang_btn, g_lang->lang_name);
    lv_obj_t *lbl_wait = (lv_obj_t *)lv_event_get_user_data(e);
    if (lbl_wait) lv_label_set_text(lbl_wait, g_lang->waiting);

    // Home screen
    if (lbl_btn_rent)   lv_label_set_text(lbl_btn_rent,   g_lang->btn_rent);
    if (lbl_btn_return) lv_label_set_text(lbl_btn_return, g_lang->btn_return);
    if (lbl_btn_logout) lv_label_set_text(lbl_btn_logout, g_lang->btn_logout);

    // Return screen
    if (lbl_return_title) lv_label_set_text(lbl_return_title, g_lang->return_title);
    if (lbl_ret_back_btn) lv_label_set_text(lbl_ret_back_btn, g_lang->btn_back);
    if (lbl_ret_status)   lv_label_set_text(lbl_ret_status,   g_lang->scan_to_return);

    // Rent screen
    if (lbl_rent_title)    lv_label_set_text(lbl_rent_title,    g_lang->rent_title);
    if (lbl_rent_back_btn) lv_label_set_text(lbl_rent_back_btn, g_lang->btn_back);
    if (lbl_confirm)       lv_label_set_text(lbl_confirm,       g_lang->btn_confirm);
    if (lbl_rent_hint)     lv_label_set_text(lbl_rent_hint,     g_lang->scan_to_rent);
}

static void build_screen_logout() {
    scr_logout = make_screen();

    // Language toggle button — top right
    lv_obj_t *btn_lang = lv_btn_create(scr_logout);
    lv_obj_set_size(btn_lang, 90, 36);
    lv_obj_align(btn_lang, LV_ALIGN_TOP_RIGHT, -10, 10);
    lv_obj_set_style_bg_color(btn_lang, lv_color_hex(CLR_BG_RAISED), 0);
    lv_obj_set_style_border_color(btn_lang, lv_color_hex(CLR_ACCENT), 0);
    lv_obj_set_style_border_width(btn_lang, 1, 0);
    lv_obj_set_style_radius(btn_lang, 6, 0);
    lv_obj_set_style_shadow_width(btn_lang, 0, 0);

    lbl_lang_btn = lv_label_create(btn_lang);
    lv_label_set_text(lbl_lang_btn, g_lang->lang_name);
    lv_obj_set_style_text_color(lbl_lang_btn, lv_color_hex(CLR_ACCENT), 0);
    lv_obj_set_style_text_font(lbl_lang_btn, MY_FONT_14, 0);
    lv_obj_center(lbl_lang_btn);

    // Waiting label — centred
    lv_obj_t *lbl_wait = make_label(scr_logout, g_lang->waiting,
                                     MY_FONT_24, lv_color_hex(CLR_TEXT_PRIMARY));
    lv_obj_center(lbl_wait);
    lv_obj_set_y(lbl_wait, -10);

    // WiFi status indicator — bottom left
    lbl_wifi_status = lv_label_create(scr_logout);
    lv_obj_set_style_text_font(lbl_wifi_status, MY_FONT_14, 0);
    lv_obj_align(lbl_wifi_status, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    bool wifi_ok = (WiFi.status() == WL_CONNECTED);
    lv_label_set_text(lbl_wifi_status,
        wifi_ok ? LV_SYMBOL_WIFI " Connected" : LV_SYMBOL_WARNING " Offline");
    lv_obj_set_style_text_color(lbl_wifi_status,
        wifi_ok ? lv_color_hex(CLR_SUCCESS) : lv_color_hex(CLR_WARNING), 0);

    // Pass lbl_wait as user_data so cb_lang can update it without a global pointer.
    lv_obj_add_event_cb(btn_lang, cb_lang, LV_EVENT_CLICKED, (void *)lbl_wait);
}

// ── Screen: Not Authorized ────────────────────────────────────────────────────

static void build_screen_noauth() {
    scr_noauth = make_screen();

    lv_obj_t *lbl1 = make_label(scr_noauth, g_lang->not_authorized,
                                  MY_FONT_20, lv_color_hex(CLR_ERROR));
    lv_obj_align(lbl1, LV_ALIGN_CENTER, 0, -20);

    lv_obj_t *lbl2 = make_label(scr_noauth, g_lang->contact_manager,
                                  MY_FONT_14, lv_color_hex(CLR_TEXT_SECONDARY));
    lv_obj_align(lbl2, LV_ALIGN_CENTER, 0, 20);
}

// ── Screen: Logged In (Home) ──────────────────────────────────────────────────

static void cb_rent(lv_event_t *) {
    ui_show_renting();
}
static void cb_return(lv_event_t *) {
    ui_show_returning();
}
static void cb_logout(lv_event_t *) {
    ui_show_logged_out();
}

static void build_screen_home() {
    scr_home = make_screen();

    // Hello label — top area
    lbl_hello = make_label(scr_home, "Hello!", MY_FONT_28, lv_color_hex(CLR_TEXT_PRIMARY));
    lv_obj_align(lbl_hello, LV_ALIGN_TOP_MID, 0, 28);

    // Rent / Return buttons — large, side by side
    lv_obj_t *btn_rent = make_btn(scr_home, g_lang->btn_rent,
                                   lv_color_hex(CLR_SUCCESS), cb_rent);
    lv_obj_set_size(btn_rent, 160, 80);
    lv_obj_align(btn_rent, LV_ALIGN_CENTER, -90, 16);
    lbl_btn_rent = lv_obj_get_child(btn_rent, 0);

    lv_obj_t *btn_ret = make_btn(scr_home, g_lang->btn_return,
                                  lv_color_hex(CLR_INFO), cb_return);
    lv_obj_set_size(btn_ret, 160, 80);
    lv_obj_align(btn_ret, LV_ALIGN_CENTER, 90, 16);
    lbl_btn_return = lv_obj_get_child(btn_ret, 0);

    // Logout button — bottom right, small
    lv_obj_t *btn_lo = make_btn(scr_home, g_lang->btn_logout,
                                 lv_color_hex(CLR_BTN_SECONDARY), cb_logout);
    lv_obj_set_size(btn_lo, 90, 32);
    lv_obj_align(btn_lo, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
    lbl_btn_logout = lv_obj_get_child(btn_lo, 0);
    lv_obj_set_style_text_font(lbl_btn_logout, MY_FONT_14, 0);
}

// ── Screen: Return Mode ───────────────────────────────────────────────────────

static void cb_ret_back(lv_event_t *) {
    ui_show_logged_in(g_user_name);
}

static void build_screen_return() {
    scr_return = make_screen();

    // Title
    lbl_return_title = make_label(scr_return, g_lang->return_title,
                                   MY_FONT_20, lv_color_hex(CLR_TEXT_PRIMARY));
    lv_obj_align(lbl_return_title, LV_ALIGN_TOP_MID, 0, 14);

    // Back button
    lv_obj_t *btn_back = make_btn(scr_return, g_lang->btn_back,
                                   lv_color_hex(CLR_BTN_SECONDARY), cb_ret_back);
    lv_obj_set_size(btn_back, 80, 32);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    lbl_ret_back_btn = lv_obj_get_child(btn_back, 0);
    lv_obj_set_style_text_font(lbl_ret_back_btn, MY_FONT_14, 0);

    // Status label — centre
    lbl_ret_status = make_label(scr_return, g_lang->scan_to_return,
                                 MY_FONT_20, lv_color_hex(CLR_TEXT_SECONDARY));
    lv_obj_center(lbl_ret_status);
}

// ── Screen: Rent Mode ─────────────────────────────────────────────────────────

static void cb_rent_back(lv_event_t *) {
    ui_show_logged_in(g_user_name);
}

static void do_delete_item(int idx) {
    if (idx < 0 || idx >= (int)g_items.size()) return;

    lv_obj_del(g_items[idx].row_obj);
    g_items.erase(g_items.begin() + idx);

    // Re-index the delete-button user_data for all remaining rows
    for (int i = 0; i < (int)g_items.size(); i++) {
        lv_obj_t *row    = g_items[i].row_obj;
        lv_obj_t *del_btn = lv_obj_get_child(row, lv_obj_get_child_cnt(row) - 1);
        lv_obj_remove_event_cb(del_btn, cb_delete_item);
        lv_obj_add_event_cb(del_btn, cb_delete_item, LV_EVENT_CLICKED,
                            (void *)(intptr_t)i);
    }

    if (g_items.empty() && lbl_rent_hint) {
        lv_obj_clear_flag(lbl_rent_hint, LV_OBJ_FLAG_HIDDEN);
    }
}

static void cb_delete_cancel(lv_event_t *e) {
    lv_obj_t *mbox = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_del(mbox);
    g_delete_pending_idx = -1;
}

static void cb_delete_confirm(lv_event_t *e) {
    lv_obj_t *mbox = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_del(mbox);
    do_delete_item(g_delete_pending_idx);
    g_delete_pending_idx = -1;
}

static void cb_delete_item(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= (int)g_items.size()) return;

    g_delete_pending_idx = idx;

    lv_obj_t *mbox = lv_obj_create(lv_layer_top());
    lv_obj_set_size(mbox, 320, 140);
    lv_obj_center(mbox);
    lv_obj_clear_flag(mbox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(mbox, lv_color_hex(CLR_BG), 0);
    lv_obj_set_style_border_color(mbox, lv_color_hex(CLR_DANGER), 0);
    lv_obj_set_style_border_width(mbox, 2, 0);
    lv_obj_set_style_radius(mbox, 10, 0);
    lv_obj_set_style_pad_all(mbox, 0, 0);

    lv_obj_t *lbl_title = lv_label_create(mbox);
    lv_label_set_text(lbl_title, g_lang->remove_title);
    lv_obj_set_style_text_font(lbl_title, MY_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(CLR_ERROR), 0);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, 14);

    lv_obj_t *lbl_name = lv_label_create(mbox);
    lv_label_set_text(lbl_name, g_items[idx].name);
    lv_obj_set_style_text_font(lbl_name, MY_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_name, lv_color_hex(CLR_TEXT_SECONDARY), 0);
    lv_label_set_long_mode(lbl_name, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_name, 280);
    lv_obj_set_style_text_align(lbl_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(lbl_name, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t *btn_cancel = make_btn(mbox, g_lang->btn_cancel,
                                     lv_color_hex(CLR_BTN_SECONDARY), cb_delete_cancel, mbox);
    lv_obj_set_size(btn_cancel, 120, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 16, -12);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_cancel, 0), MY_FONT_14, 0);

    lv_obj_t *btn_remove = make_btn(mbox, g_lang->btn_remove,
                                     lv_color_hex(CLR_DANGER), cb_delete_confirm, mbox);
    lv_obj_set_size(btn_remove, 120, 36);
    lv_obj_align(btn_remove, LV_ALIGN_BOTTOM_RIGHT, -16, -12);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_remove, 0), MY_FONT_14, 0);
}

// Forward declaration
static void cb_confirm_rental(lv_event_t *e);

static void build_screen_rent() {
    scr_rent = make_screen();

    // Title
    lbl_rent_title = make_label(scr_rent, g_lang->rent_title,
                                 MY_FONT_20, lv_color_hex(CLR_TEXT_PRIMARY));
    lv_obj_align(lbl_rent_title, LV_ALIGN_TOP_MID, 0, 14);

    // Back button
    lv_obj_t *btn_back = make_btn(scr_rent, g_lang->btn_back,
                                   lv_color_hex(CLR_BTN_SECONDARY), cb_rent_back);
    lv_obj_set_size(btn_back, 80, 32);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    lbl_rent_back_btn = lv_obj_get_child(btn_back, 0);
    lv_obj_set_style_text_font(lbl_rent_back_btn, MY_FONT_14, 0);

    // Confirm button
    btn_confirm = make_btn(scr_rent, g_lang->btn_confirm,
                            lv_color_hex(CLR_SUCCESS), cb_confirm_rental);
    lv_obj_set_size(btn_confirm, 180, 36);
    lv_obj_align(btn_confirm, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
    lbl_confirm = lv_obj_get_child(btn_confirm, 0);
    lv_obj_set_style_text_font(lbl_confirm, MY_FONT_14, 0);

    // Scrollable list container
    rent_list_cont = lv_obj_create(scr_rent);
    lv_obj_set_size(rent_list_cont, 464, 200);
    lv_obj_align(rent_list_cont, LV_ALIGN_TOP_MID, 0, 48);
    lv_obj_set_flex_flow(rent_list_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(rent_list_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(rent_list_cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(rent_list_cont, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(rent_list_cont, lv_color_hex(CLR_BG_RAISED), 0);
    lv_obj_set_style_border_color(rent_list_cont, lv_color_hex(CLR_BORDER), 0);
    lv_obj_set_style_border_width(rent_list_cont, 1, 0);
    lv_obj_set_style_pad_all(rent_list_cont, 4, 0);
    lv_obj_set_style_pad_row(rent_list_cont, 4, 0);

    // Hint label when list is empty
    lbl_rent_hint = lv_label_create(rent_list_cont);
    lv_label_set_text(lbl_rent_hint, g_lang->scan_to_rent);
    lv_obj_set_style_text_color(lbl_rent_hint, lv_color_hex(CLR_TEXT_MUTED), 0);
    lv_obj_set_style_text_font(lbl_rent_hint, MY_FONT_14, 0);
    lv_obj_center(lbl_rent_hint);
}

// ── Add an item row to the rent list ─────────────────────────────────────────

static void add_rent_row(int idx) {
    ScannedItem &item = g_items[idx];

    // Hide hint
    if (lbl_rent_hint) lv_obj_add_flag(lbl_rent_hint, LV_OBJ_FLAG_HIDDEN);

    // Row container
    lv_obj_t *row = lv_obj_create(rent_list_cont);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(row, 4, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    // Item name label
    lv_obj_t *lbl = lv_label_create(row);
    lv_label_set_text(lbl, item.name);
    lv_obj_set_flex_grow(lbl, 1);
    lv_obj_set_style_text_color(lbl,
        item.rented_by_id != 0 ? lv_color_hex(CLR_WARNING) : lv_color_hex(CLR_TEXT_ITEM), 0);
    lv_obj_set_style_text_font(lbl, MY_FONT_14, 0);

    // X delete button
    lv_obj_t *del = lv_btn_create(row);
    lv_obj_set_size(del, 28, 28);
    lv_obj_set_style_bg_color(del, lv_color_hex(CLR_DANGER), 0);
    lv_obj_set_style_radius(del, 4, 0);
    lv_obj_set_style_shadow_width(del, 0, 0);
    lv_obj_add_event_cb(del, cb_delete_item, LV_EVENT_CLICKED, (void *)(intptr_t)idx);

    lv_obj_t *del_lbl = lv_label_create(del);
    lv_label_set_text(del_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(del_lbl, lv_color_white(), 0);
    lv_obj_center(del_lbl);

    item.row_obj = row;
}

// ── Confirm rental callback + takeover popup ──────────────────────────────────

static void do_confirm_all_rentals();

static void cb_takeover_yes(lv_event_t *e) {
    lv_obj_t *mbox = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_del(mbox);
    g_confirm_pending = true;  // defer to ui_tick so loading overlay can flush first
}

static void cb_takeover_cancel(lv_event_t *e) {
    lv_obj_t *mbox = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_del(mbox);
}

static void do_confirm_all_rentals() {
    bool all_ok = true;
    for (auto &item : g_items) {
        // If occupied by someone else, return first
        if (item.rented_by_id != 0 && item.rented_by_id != g_nfc_id) {
            api_return_item(item.rental_id);
        }
        RentalResult res = api_rent_item(g_nfc_id, item.tid);
        if (!res.success) {
            all_ok = false;
        }
    }
    hide_loading();
    // Show confirmation popup, then log out after it closes
    show_popup(all_ok ? g_lang->rental_confirmed : g_lang->error_api, all_ok);
    lv_timer_t *t = lv_timer_create(
        [](lv_timer_t *) { ui_show_logged_out(); },
        2600, nullptr);
    lv_timer_set_repeat_count(t, 1);
}

static void cb_confirm_rental(lv_event_t *) {
    if (g_items.empty()) return;

    // Check for items rented by other users
    bool has_conflict = false;
    for (auto &item : g_items) {
        if (item.rented_by_id != 0 && item.rented_by_id != g_nfc_id) {
            has_conflict = true;
            break;
        }
    }

    if (has_conflict) {
        lv_obj_t *mbox = lv_obj_create(lv_layer_top());
        lv_obj_set_size(mbox, 380, 165);
        lv_obj_center(mbox);
        lv_obj_clear_flag(mbox, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(mbox, lv_color_hex(CLR_BG), 0);
        lv_obj_set_style_border_color(mbox, lv_color_hex(CLR_ACCENT), 0);
        lv_obj_set_style_border_width(mbox, 2, 0);
        lv_obj_set_style_radius(mbox, 10, 0);
        lv_obj_set_style_pad_all(mbox, 0, 0);

        lv_obj_t *lbl_title = lv_label_create(mbox);
        lv_label_set_text(lbl_title, g_lang->takeover_title);
        lv_obj_set_style_text_font(lbl_title, MY_FONT_14, 0);
        lv_obj_set_style_text_color(lbl_title, lv_color_hex(CLR_WARNING), 0);
        lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, 12);

        lv_obj_t *lbl_msg = lv_label_create(mbox);
        lv_label_set_text(lbl_msg, g_lang->takeover_msg);
        lv_obj_set_style_text_font(lbl_msg, MY_FONT_14, 0);
        lv_obj_set_style_text_color(lbl_msg, lv_color_hex(CLR_TEXT_BODY), 0);
        lv_label_set_long_mode(lbl_msg, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(lbl_msg, 340);
        lv_obj_align(lbl_msg, LV_ALIGN_TOP_MID, 0, 40);

        lv_obj_t *btn_cancel = make_btn(mbox, g_lang->btn_cancel,
                                         lv_color_hex(CLR_BTN_SECONDARY), cb_takeover_cancel, mbox);
        lv_obj_set_size(btn_cancel, 120, 36);
        lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 16, -12);
        lv_obj_set_style_text_font(lv_obj_get_child(btn_cancel, 0), MY_FONT_14, 0);

        lv_obj_t *btn_yes = make_btn(mbox, g_lang->btn_yes,
                                      lv_color_hex(CLR_SUCCESS), cb_takeover_yes, mbox);
        lv_obj_set_size(btn_yes, 120, 36);
        lv_obj_align(btn_yes, LV_ALIGN_BOTTOM_RIGHT, -16, -12);
        lv_obj_set_style_text_font(lv_obj_get_child(btn_yes, 0), MY_FONT_14, 0);

    } else {
        g_confirm_pending = true;  // defer to ui_tick so loading overlay can flush first
    }
}

// ── Show a brief popup overlay ────────────────────────────────────────────────

static void popup_close_cb(lv_timer_t *t) {
    lv_obj_t *popup = (lv_obj_t *)t->user_data;
    if (popup) lv_obj_del(popup);
    lv_timer_del(t);
    g_popup_timer = nullptr;
    g_popup_obj   = nullptr;
}

static void show_popup(const char *msg, bool success) {
    if (g_popup_timer) {
        lv_timer_del(g_popup_timer);
        g_popup_timer = nullptr;
    }
    if (g_popup_obj) {
        lv_obj_del(g_popup_obj);
        g_popup_obj = nullptr;
    }

    lv_obj_t *popup = lv_obj_create(lv_layer_top());
    lv_obj_set_size(popup, 360, 72);
    lv_obj_center(popup);
    lv_obj_set_style_bg_color(popup,
        success ? lv_color_hex(CLR_SUCCESS_BG) : lv_color_hex(CLR_ERROR_BG), 0);
    lv_obj_set_style_border_color(popup,
        success ? lv_color_hex(CLR_SUCCESS) : lv_color_hex(CLR_ERROR), 0);
    lv_obj_set_style_border_width(popup, 2, 0);
    lv_obj_set_style_radius(popup, 8, 0);

    lv_obj_t *lbl = lv_label_create(popup);
    lv_label_set_text(lbl, msg);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(lbl, MY_FONT_14, 0);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl, 240);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(lbl);

    g_popup_obj   = popup;
    g_popup_timer = lv_timer_create(popup_close_cb, 2500, popup);
    lv_timer_set_repeat_count(g_popup_timer, 1);
}

// ── Loading overlay (shown during blocking API calls) ─────────────────────────

static void show_loading() {
    if (g_loading_obj) return;

    g_loading_obj = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_loading_obj, 260, 56);
    lv_obj_center(g_loading_obj);
    lv_obj_set_style_bg_color(g_loading_obj, lv_color_hex(CLR_BG), 0);
    lv_obj_set_style_border_color(g_loading_obj, lv_color_hex(CLR_ACCENT), 0);
    lv_obj_set_style_border_width(g_loading_obj, 1, 0);
    lv_obj_set_style_radius(g_loading_obj, 8, 0);
    lv_obj_set_style_shadow_width(g_loading_obj, 0, 0);
    lv_obj_clear_flag(g_loading_obj, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl = lv_label_create(g_loading_obj);
    lv_label_set_text(lbl, g_lang->loading);
    lv_obj_set_style_text_color(lbl, lv_color_hex(CLR_ACCENT), 0);
    lv_obj_set_style_text_font(lbl, MY_FONT_20, 0);
    lv_obj_center(lbl);

    lv_timer_handler();  // flush frame to display before the blocking API call
}

static void hide_loading() {
    if (!g_loading_obj) return;
    lv_obj_del(g_loading_obj);
    g_loading_obj = nullptr;
}

// ── OTA progress screen ───────────────────────────────────────────────────────

static lv_obj_t *scr_ota          = nullptr;
static lv_obj_t *bar_ota          = nullptr;
static lv_obj_t *lbl_ota_percent  = nullptr;

void ui_show_ota(int percent) {
    // Build the screen once on first call
    if (!scr_ota) {
        scr_ota = make_screen();

        lv_obj_t *lbl_title = lv_label_create(scr_ota);
        lv_label_set_text(lbl_title, "Firmware update in progress");
        lv_obj_set_style_text_color(lbl_title, lv_color_hex(CLR_TEXT_PRIMARY), 0);
        lv_obj_set_style_text_font(lbl_title, MY_FONT_20, 0);
        lv_obj_align(lbl_title, LV_ALIGN_CENTER, 0, -50);

        bar_ota = lv_bar_create(scr_ota);
        lv_obj_set_size(bar_ota, 400, 28);
        lv_bar_set_range(bar_ota, 0, 100);
        lv_obj_set_style_bg_color(bar_ota, lv_color_hex(CLR_BG_TRACK), 0);
        lv_obj_set_style_bg_color(bar_ota, lv_color_hex(CLR_ACCENT), LV_PART_INDICATOR);
        lv_obj_align(bar_ota, LV_ALIGN_CENTER, 0, 0);

        lbl_ota_percent = lv_label_create(scr_ota);
        lv_obj_set_style_text_color(lbl_ota_percent, lv_color_hex(CLR_TEXT_SECONDARY), 0);
        lv_obj_set_style_text_font(lbl_ota_percent, MY_FONT_20, 0);
        lv_obj_align(lbl_ota_percent, LV_ALIGN_CENTER, 0, 46);

        lv_scr_load(scr_ota);
        ui_set_brightness(BRIGHTNESS_FULL);
    }

    lv_bar_set_value(bar_ota, percent, LV_ANIM_OFF);

    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", percent);
    lv_label_set_text(lbl_ota_percent, buf);

    lv_timer_handler();   // push the frame to the display during the transfer
}

// ── Public: build all screens ─────────────────────────────────────────────────

void ui_init(lv_disp_t *disp) {
    g_disp = disp;
    g_lang = &LANG_EN;

    build_screen_logout();
    build_screen_noauth();
    build_screen_home();
    build_screen_return();
    build_screen_rent();

    ui_show_logged_out();
}

// ── Transitions ───────────────────────────────────────────────────────────────

void ui_show_logged_out() {
    hide_loading();
    set_state(AppState::LOGGED_OUT);
    g_nfc_id = 0;
    memset(g_user_name, 0, sizeof(g_user_name));
    lv_scr_load(scr_logout);
    ui_set_brightness(BRIGHTNESS_FULL);
    led_off();
}

void ui_show_not_authorized() {
    hide_loading();
    set_state(AppState::NOT_AUTHORIZED);
    // Rebuild labels with current language
    lv_obj_clean(scr_noauth);
    build_screen_noauth();
    lv_scr_load(scr_noauth);
    led_red();
}

void ui_show_logged_in(const char *name) {
    hide_loading();
    set_state(AppState::LOGGED_IN);
    strlcpy(g_user_name, name, sizeof(g_user_name));

    // Update hello label
    char buf[80];
    snprintf(buf, sizeof(buf), g_lang->hello, name);
    lv_label_set_text(lbl_hello, buf);

    lv_scr_load(scr_home);
    ui_set_brightness(BRIGHTNESS_FULL);
    led_green();
}

void ui_show_returning() {
    set_state(AppState::RETURNING);
    g_scanned_tids.clear();
    // Reset status label
    if (lbl_ret_status) lv_label_set_text(lbl_ret_status, g_lang->scan_to_return);
    lv_scr_load(scr_return);
}

void ui_show_renting() {
    set_state(AppState::RENTING);
    g_scanned_tids.clear();

    // Clear previous items
    g_items.clear();
    // Remove all children from list container except the hint label
    lv_obj_clean(rent_list_cont);

    // Re-add hint label
    lbl_rent_hint = lv_label_create(rent_list_cont);
    lv_label_set_text(lbl_rent_hint, g_lang->scan_to_rent);
    lv_obj_set_style_text_color(lbl_rent_hint, lv_color_hex(CLR_TEXT_MUTED), 0);
    lv_obj_set_style_text_font(lbl_rent_hint, MY_FONT_14, 0);
    lv_obj_center(lbl_rent_hint);

    lv_scr_load(scr_rent);
}

// ── Hardware event handlers ───────────────────────────────────────────────────

void ui_on_nfc_scanned(uint64_t nfc_id) {
    if (g_state != AppState::LOGGED_OUT) return;
    if (millis() < g_nfc_cooldown_until) return;  // still cooling down after unknown card

    g_login_pending = true;
    g_pending_nfc   = nfc_id;
    // Actual API call done in ui_tick to avoid blocking inside the NFC task context
}

void ui_on_uhf_return(const char *tid) {
    if (g_state != AppState::RETURNING) return;

    // Deduplicate: ignore tags already processed in this session
    if (g_scanned_tids.count(tid)) return;
    g_scanned_tids.insert(tid);
    g_state_enter = millis();  // reset inactivity timer on each new scan

    // Fetch item status
    show_loading();
    ItemStatus status;
    if (!api_get_item_status(tid, status)) {
        hide_loading();
        show_popup(g_lang->item_not_found, false);
        return;
    }

    if (!status.is_rented || status.rented_by_id != g_nfc_id) {
        hide_loading();
        show_popup(g_lang->not_your_rental, false);
        return;
    }

    // Return the item
    bool ok = api_return_item(status.rental_id);
    hide_loading();
    char msg[96];
    if (ok) {
        snprintf(msg, sizeof(msg), g_lang->returned_fmt, status.item_name);
        show_popup(msg, true);
        // Reset status label so the user knows to scan the next item
        if (lbl_ret_status) lv_label_set_text(lbl_ret_status, g_lang->scan_to_return);
    } else {
        show_popup(g_lang->error_api, false);
    }
}

void ui_on_uhf_rent(const char *tid) {
    if (g_state != AppState::RENTING) return;

    // Fast dedup: ignore tags already seen in this session (before any API call)
    if (g_scanned_tids.count(tid)) return;
    g_scanned_tids.insert(tid);
    g_state_enter = millis();  // reset inactivity timer on each new scan

    // Also skip if already added to the list
    for (auto &item : g_items) {
        if (strcmp(item.tid, tid) == 0) return;
    }
    if ((int)g_items.size() >= MAX_SCANNED_ITEMS) return;

    // Fetch status
    show_loading();
    ItemStatus status;
    if (!api_get_item_status(tid, status)) {
        hide_loading();
        show_popup(g_lang->item_not_found, false);
        return;
    }
    hide_loading();

    ScannedItem item;
    strlcpy(item.tid,  tid,             sizeof(item.tid));
    strlcpy(item.name, status.item_name, sizeof(item.name));
    item.rental_id    = status.rental_id;
    item.rented_by_id = status.rented_by_id;
    strlcpy(item.rented_by, status.rented_by_name, sizeof(item.rented_by));
    item.row_obj = nullptr;

    int idx = (int)g_items.size();
    g_items.push_back(item);
    add_rent_row(idx);
}

// ── Periodic logic (call from main loop) ─────────────────────────────────────

void ui_tick() {
    unsigned long now = millis();

    // Deferred confirm rental (button callback sets flag; we handle it here so
    // show_loading() can call lv_timer_handler() safely from outside an LVGL callback)
    if (g_confirm_pending) {
        g_confirm_pending = false;
        show_loading();
        do_confirm_all_rentals();
        return;
    }

    // Handle pending login (async API call after NFC scan)
    if (g_login_pending) {
        g_login_pending = false;

        if (WiFi.status() != WL_CONNECTED) {
            show_popup(g_lang->no_connection, false);
            g_nfc_cooldown_until = millis() + 3000;
            return;
        }

        show_loading();
        UserInfo user;
        if (!api_get_user(g_pending_nfc, user)) {
            // Card UID is not in the system at all — brief popup, stay on logged-out screen
            hide_loading();
            show_popup(g_lang->card_unknown, false);
            g_nfc_cooldown_until = millis() + 3000;  // suppress re-scan for 3 s
            return;
        }
        if (!api_check_rental_auth(g_pending_nfc)) {
            // Card is known but user has no rental permission — full error screen
            ui_show_not_authorized();  // calls hide_loading() internally
            return;
        }
        g_nfc_id = g_pending_nfc;
        ui_show_logged_in(user.name);  // calls hide_loading() internally
        return;
    }

    switch (g_state) {
        case AppState::LOGGED_OUT: {
            // Update WiFi status indicator when connection state changes
            static bool s_last_wifi = false;
            bool wifi_now = (WiFi.status() == WL_CONNECTED);
            if (wifi_now != s_last_wifi && lbl_wifi_status) {
                s_last_wifi = wifi_now;
                lv_label_set_text(lbl_wifi_status,
                    wifi_now ? LV_SYMBOL_WIFI " Connected" : LV_SYMBOL_WARNING " Offline");
                lv_obj_set_style_text_color(lbl_wifi_status,
                    wifi_now ? lv_color_hex(CLR_SUCCESS) : lv_color_hex(CLR_WARNING), 0);
            }
            // Dim display after TIMEOUT_DIM_MS
            if (now - g_state_enter > TIMEOUT_DIM_MS) {
                ui_set_brightness(BRIGHTNESS_DIM);
            }
            break;
        }

        case AppState::NOT_AUTHORIZED:
            // Auto-return to logged-out
            if (now - g_state_enter > TIMEOUT_ERROR_MS) {
                ui_show_logged_out();
            }
            break;

        case AppState::LOGGED_IN:
            // Auto-logout after short idle on home screen
            if (now - g_state_enter > TIMEOUT_LOGOUT_MS) {
                ui_show_logged_out();
            }
            break;

        case AppState::RETURNING:
        case AppState::RENTING:
            // Auto-logout after 5 min; each new UHF scan resets g_state_enter
            if (now - g_state_enter > TIMEOUT_MODE_MS) {
                ui_show_logged_out();
            }
            break;
    }
}

// ── Brightness ────────────────────────────────────────────────────────────────

void ui_set_brightness(uint8_t value) {
    gfx.setBrightness(value);
}

AppState ui_get_state() {
    return g_state;
}
