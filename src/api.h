#pragma once
#include <Arduino.h>

// ── Response structures ───────────────────────────────────────────────────────

struct UserInfo {
    uint64_t id;
    char     name[64];
    float    balance;
};

struct ItemStatus {
    char  uhf_tid[42];
    char  item_name[64];   // name of the rental item
    bool  is_rented;
    int   rental_id;          // -1 if not rented
    uint64_t rented_by_id;    // 0 if not rented
    char  rented_by_name[64]; // empty if not rented
};

struct RentalResult {
    bool success;
    int  rental_id;  // ID of the new rental (on success)
    char error[128]; // HTTP detail message on failure
};

// ── API functions ─────────────────────────────────────────────────────────────

// Initialise HTTP client (call once after WiFi connects).
void api_init();

// GET /api/v1/users/nfc/{nfc_id}
// Returns true on success (user found).
bool api_get_user(uint64_t nfc_id, UserInfo &out);

// GET /api/v1/rentals/authorize/{nfc_id}
// Returns true if the user is authorized to rent.
bool api_check_rental_auth(uint64_t nfc_id);

// GET /api/v1/rentals/items/{uhf_tid}/status
// Returns true if the item exists (fills out.is_rented etc.).
bool api_get_item_status(const char *uhf_tid, ItemStatus &out);

// POST /api/v1/rentals  body: {nfc_id, uhf_tid}
// Returns true on success (201). On 409 (already rented) returns false.
RentalResult api_rent_item(uint64_t nfc_id, const char *uhf_tid);

// DELETE /api/v1/rentals/{rental_id}
bool api_return_item(int rental_id);
