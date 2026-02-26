#pragma once
#include <Arduino.h>

// Fonkan UHF RFID reader — Serial protocol
// The reader continuously sends:
//   "\nU{EPC}\r\n"   — tag in field (EPC is hex string, used as TID)
//   "\nU\r\n"        — no tag
//
// This module parses the stream and exposes the latest non-empty EPC.

// Initialise Serial2 for the UHF reader.
void uhf_init();

// Call frequently in the main loop.
// Parses any incoming bytes from the UHF reader.
void uhf_poll();

// Returns true if a (new) non-empty EPC/TID was detected since last consume.
bool uhf_available();

// Consume and copy the latest TID into buf (null-terminated, max len bytes).
// Returns false if nothing pending.
bool uhf_read(char *buf, size_t len);
