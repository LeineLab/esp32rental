#pragma once
#include <Arduino.h>
#include <stdint.h>

// PN532 NFC reader (I2C, no IRQ pin)
// Runs in a FreeRTOS task; detected UID delivered via queue.

// Maximum UID bytes (NFC-A 4–7 bytes)
#define NFC_UID_MAX_LEN 7

struct NfcTag {
    uint8_t  uid[NFC_UID_MAX_LEN];
    uint8_t  uid_len;
    uint64_t uid_int;   // UID as big-endian integer (matches DB storage)
};

// Initialise PN532 and start the polling task.
// Must be called after Wire.begin().
bool nfc_init();

// Peek at the latest tag without consuming it.
// Returns true if a tag has been seen since last consume.
bool nfc_available();

// Consume and return the latest tag.
// Returns false if nothing pending.
bool nfc_read(NfcTag &out);
