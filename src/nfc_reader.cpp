#include "nfc_reader.h"
#include "config.h"
#include <Wire.h>
#include <Adafruit_PN532.h>

// IRQ and RESET not used (-1)
static Adafruit_PN532 nfc_dev(-1, -1);

// Single-item queue: latest detected tag
static QueueHandle_t nfc_queue = nullptr;

// ── FreeRTOS polling task ─────────────────────────────────────────────────────

static void nfc_task(void *) {
    while (true) {
        uint8_t uid[NFC_UID_MAX_LEN] = {};
        uint8_t uid_len = 0;

        // 200 ms timeout: blocks but keeps the task sleeping most of the time
        bool found = nfc_dev.readPassiveTargetID(
            PN532_MIFARE_ISO14443A, uid, &uid_len, 200);

        if (found && uid_len > 0) {
            NfcTag tag;
            memset(&tag, 0, sizeof(tag));
            memcpy(tag.uid, uid, uid_len);
            tag.uid_len = uid_len;

            // Convert big-endian byte array → integer
            tag.uid_int = 0;
            for (uint8_t i = 0; i < uid_len; i++) {
                tag.uid_int = (tag.uid_int << 8) | uid[i];
            }

            // Overwrite queue if a previous tag wasn't consumed yet
            xQueueOverwrite(nfc_queue, &tag);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// ── Public API ────────────────────────────────────────────────────────────────

bool nfc_init() {
    // Use custom I2C pins
    Wire.begin(PN532_SDA, PN532_SCL);

    nfc_dev.begin();

    uint32_t versiondata = nfc_dev.getFirmwareVersion();
    if (!versiondata) {
        Serial.println("NFC: PN532 not found");
        return false;
    }
    Serial.printf("NFC: PN532 fw v%d.%d\n",
        (versiondata >> 16) & 0xFF, (versiondata >> 8) & 0xFF);

    nfc_dev.SAMConfig();

    nfc_queue = xQueueCreate(1, sizeof(NfcTag));
    if (!nfc_queue) return false;

    xTaskCreatePinnedToCore(nfc_task, "nfc", 4096, nullptr, 1, nullptr, 0);
    return true;
}

bool nfc_available() {
    if (!nfc_queue) return false;
    NfcTag tmp;
    return (xQueuePeek(nfc_queue, &tmp, 0) == pdTRUE);
}

bool nfc_read(NfcTag &out) {
    if (!nfc_queue) return false;
    return (xQueueReceive(nfc_queue, &out, 0) == pdTRUE);
}
