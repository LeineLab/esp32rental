#include "uhf_reader.h"
#include "config.h"

// Parser state for "\nU{EPC}\r\n"
// The reader always sends this format; EPC may be empty.

static char parse_buf[64];
static int  parse_pos = 0;
static bool in_frame  = false;   // true after "\nU" seen

static char pending_tid[42];    // latest non-empty TID, null-terminated
static bool has_pending = false;

void uhf_init() {
    UHF_SERIAL.begin(UHF_BAUD, SERIAL_8N1, UHF_RX_PIN, UHF_TX_PIN);
    memset(parse_buf, 0, sizeof(parse_buf));
    memset(pending_tid, 0, sizeof(pending_tid));
}

// State machine: look for "\nU" then read until "\r\n"
void uhf_poll() {
    while (UHF_SERIAL.available()) {
        char c = (char)UHF_SERIAL.read();

        if (!in_frame) {
            // Shift a 2-byte window looking for "\nU"
            static char prev = 0;
            if (prev == '\n' && c == 'U') {
                in_frame = true;
                parse_pos = 0;
                memset(parse_buf, 0, sizeof(parse_buf));
            }
            prev = c;
        } else {
            // Inside frame: accumulate until '\r' or overflow
            if (c == '\r') {
                // Frame complete — parse_buf[0..parse_pos-1] is the EPC
                parse_buf[parse_pos] = '\0';
                if (parse_pos > 0) {
                    // Non-empty EPC: store as pending TID
                    strlcpy(pending_tid, parse_buf, sizeof(pending_tid));
                    has_pending = true;
                }
                in_frame = false;
                parse_pos = 0;
            } else if (parse_pos < (int)sizeof(parse_buf) - 1) {
                parse_buf[parse_pos++] = c;
            } else {
                // Overflow: discard frame
                in_frame = false;
                parse_pos = 0;
            }
        }
    }
}

bool uhf_available() {
    return has_pending;
}

bool uhf_read(char *buf, size_t len) {
    if (!has_pending) return false;
    strlcpy(buf, pending_tid, len);
    has_pending = false;
    return true;
}
