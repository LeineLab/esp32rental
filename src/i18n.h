#pragma once

struct Lang {
    // Logged-out screen
    const char *waiting;          // "Scan NFC card"
    const char *lang_name;        // "English" / "Deutsch"

    // Not-authorized screen
    const char *not_authorized;   // "Not authorized for rental"
    const char *contact_manager;  // "Contact manager"

    // Logged-in screen
    const char *hello;            // "Hello, %s!"
    const char *btn_rent;         // "Rent"
    const char *btn_return;       // "Return"
    const char *btn_logout;       // "Logout"

    // Return mode
    const char *return_title;     // "Return Mode"
    const char *scan_to_return;   // "Scan item to return"
    const char *returned_fmt;     // "%s returned"
    const char *not_your_rental;  // "Item not rented by you"
    const char *item_not_found;   // "Item not found"

    // Rent mode
    const char *rent_title;       // "Rent Items"
    const char *scan_to_rent;     // "Scan items to add to list"
    const char *btn_confirm;      // "Confirm Rental"
    const char *btn_back;         // "Back"

    // Takeover popup
    const char *takeover_title;   // "Items already rented"
    const char *takeover_msg;     // "One or more items are still rented by someone else. Take over the rental?"
    const char *btn_yes;          // "Yes, take over"
    const char *btn_cancel;       // "Cancel"

    // NFC errors
    const char *card_unknown;     // "Card not registered"

    // General
    const char *loading;             // "Loading..."
    const char *error_api;           // "API error, try again"
    const char *no_connection;       // "No connection"
    const char *rental_confirmed;    // "Rental confirmed!"

    // Delete item confirm dialog
    const char *remove_title;        // "Remove item?"
    const char *btn_remove;          // "Remove"
};

static const Lang LANG_EN = {
    .waiting          = "Scan NFC card",
    .lang_name        = "Deutsch",    // button shows opposite language

    .not_authorized   = "Not authorized for rental",
    .contact_manager  = "Contact manager",

    .hello            = "Hello, %s!",
    .btn_rent         = "Rent",
    .btn_return       = "Return",
    .btn_logout       = "Logout",

    .return_title     = "Return Mode",
    .scan_to_return   = "Scan item to return",
    .returned_fmt     = "%s returned",
    .not_your_rental  = "Item not rented by you",
    .item_not_found   = "Item not found",

    .rent_title       = "Rent Items",
    .scan_to_rent     = "Scan items to add",
    .btn_confirm      = "Confirm Rental",
    .btn_back         = "Back",

    .takeover_title   = "Items already rented",
    .takeover_msg     = "One or more items are currently rented by someone else.\nTake over the rental?",
    .btn_yes          = "Yes, take over",
    .btn_cancel       = "Cancel",

    .card_unknown     = "Card not registered",

    .loading          = "Loading...",
    .error_api        = "API error, try again",
    .no_connection    = "No connection",
    .rental_confirmed = "Rental confirmed!",

    .remove_title     = "Remove item?",
    .btn_remove       = "Remove",
};

static const Lang LANG_DE = {
    .waiting          = "NFC-Karte scannen",
    .lang_name        = "English",    // button shows opposite language

    .not_authorized   = "Keine Berechtigung zum Ausleihen",
    .contact_manager  = "Verwalter kontaktieren",

    .hello            = "Hallo, %s!",
    .btn_rent         = "Ausleihen",
    .btn_return       = "Zurückgeben",
    .btn_logout       = "Abmelden",

    .return_title     = "Rückgabe",
    .scan_to_return   = "Gegenstand scannen",
    .returned_fmt     = "%s zurückgegeben",
    .not_your_rental  = "Gegenstand nicht von dir ausgeliehen",
    .item_not_found   = "Gegenstand nicht gefunden",

    .rent_title       = "Ausleihen",
    .scan_to_rent     = "Gegenstände scannen",
    .btn_confirm      = "Ausleihen bestätigen",
    .btn_back         = "Zurück",

    .takeover_title   = "Gegenstände bereits ausgeliehen",
    .takeover_msg     = "Einer oder mehrere Gegenstände sind noch ausgeliehen.\nAusleihe übernehmen?",
    .btn_yes          = "Ja, übernehmen",
    .btn_cancel       = "Abbrechen",

    .card_unknown     = "Karte nicht registriert",

    .loading          = "Lädt...",
    .error_api        = "API-Fehler, erneut versuchen",
    .no_connection    = "Keine Verbindung",
    .rental_confirmed = "Ausleihe bestätigt!",

    .remove_title     = "Gegenstand entfernen?",
    .btn_remove       = "Entfernen",
};

// Active language — set at runtime
extern const Lang *g_lang;
