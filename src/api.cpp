#include "api.h"
#include "config.h"
#include "certs.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <WiFi.h>

static bool g_use_https = false;

// ── Helpers ───────────────────────────────────────────────────────────────────

static void build_url(char *buf, size_t len, const char *path) {
    snprintf(buf, len, "%s%s", API_BASE_URL, path);
}

static void set_headers(HTTPClient &http) {
    http.addHeader("Authorization", "Bearer " API_TOKEN);
    http.addHeader("Content-Type",  "application/json");
    http.setTimeout(HTTP_TIMEOUT_MS);
}

// Begin a request using HTTP or HTTPS depending on API_BASE_URL.
// The caller must keep `secure` alive for the lifetime of `http`.
static bool begin_request(HTTPClient &http, WiFiClientSecure &secure, const char *url) {
    if (g_use_https) {
        secure.setCACert(ISRG_ROOT_X1);
        return http.begin(secure, url);
    }
    return http.begin(url);
}

// ── Public API ────────────────────────────────────────────────────────────────

void api_init() {
    g_use_https = (strncmp(API_BASE_URL, "https://", 8) == 0);
    Serial.printf("API: %s mode — %s\n",
        g_use_https ? "HTTPS" : "HTTP", API_BASE_URL);
}

bool api_get_user(uint64_t nfc_id, UserInfo &out) {
    char url[128];
    char path[64];
    snprintf(path, sizeof(path), "/api/v1/users/nfc/%llu", (unsigned long long)nfc_id);
    build_url(url, sizeof(url), path);

    WiFiClientSecure secure;
    HTTPClient http;
    if (!begin_request(http, secure, url)) return false;
    set_headers(http);
    int code = http.GET();

    if (code != 200) { http.end(); return false; }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) return false;

    out.id = nfc_id;
    strlcpy(out.name, doc["name"] | "", sizeof(out.name));
    if (out.name[0] == '\0')
        snprintf(out.name, sizeof(out.name), "#%llu", (unsigned long long)nfc_id);
    out.balance = doc["balance"] | 0.0f;
    return true;
}

bool api_check_rental_auth(uint64_t nfc_id) {
    char url[128];
    char path[64];
    snprintf(path, sizeof(path), "/api/v1/rentals/authorize/%llu", (unsigned long long)nfc_id);
    build_url(url, sizeof(url), path);

    WiFiClientSecure secure;
    HTTPClient http;
    if (!begin_request(http, secure, url)) return false;
    set_headers(http);
    int code = http.GET();

    if (code != 200) { http.end(); return false; }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) return false;

    return doc["authorized"] | false;
}

bool api_get_item_status(const char *uhf_tid, ItemStatus &out) {
    char url[160];
    char path[80];
    snprintf(path, sizeof(path), "/api/v1/rentals/items/%s/status", uhf_tid);
    build_url(url, sizeof(url), path);

    WiFiClientSecure secure;
    HTTPClient http;
    if (!begin_request(http, secure, url)) return false;
    set_headers(http);
    int code = http.GET();

    if (code != 200) { http.end(); return false; }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) return false;

    strlcpy(out.uhf_tid,   doc["uhf_tid"]   | uhf_tid, sizeof(out.uhf_tid));
    strlcpy(out.item_name, doc["item_name"] | "",       sizeof(out.item_name));
    if (out.item_name[0] == '\0')
        strlcpy(out.item_name, uhf_tid, sizeof(out.item_name));
    out.is_rented        = doc["is_rented"] | false;
    out.rental_id        = out.is_rented ? (int)(doc["rental_id"] | 0) : -1;
    out.rented_by_id     = out.is_rented ? (uint64_t)(long long)(doc["rented_by_user_id"] | 0) : 0;
    strlcpy(out.rented_by_name, doc["rented_by_name"] | "", sizeof(out.rented_by_name));
    return true;
}

RentalResult api_rent_item(uint64_t nfc_id, const char *uhf_tid) {
    RentalResult result = {false, -1, ""};

    char url[128];
    build_url(url, sizeof(url), "/api/v1/rentals");

    JsonDocument body_doc;
    body_doc["nfc_id"]  = (uint64_t)nfc_id;
    body_doc["uhf_tid"] = uhf_tid;
    String body;
    serializeJson(body_doc, body);

    WiFiClientSecure secure;
    HTTPClient http;
    if (!begin_request(http, secure, url)) {
        strlcpy(result.error, "connection failed", sizeof(result.error));
        return result;
    }
    set_headers(http);
    int code = http.POST(body);

    if (code == 201) {
        JsonDocument resp;
        deserializeJson(resp, http.getString());
        result.success   = true;
        result.rental_id = resp["id"] | -1;
    } else {
        JsonDocument resp;
        deserializeJson(resp, http.getString());
        strlcpy(result.error, resp["detail"] | "HTTP error", sizeof(result.error));
    }
    http.end();
    return result;
}

bool api_return_item(int rental_id) {
    char url[128];
    char path[40];
    snprintf(path, sizeof(path), "/api/v1/rentals/%d", rental_id);
    build_url(url, sizeof(url), path);

    WiFiClientSecure secure;
    HTTPClient http;
    if (!begin_request(http, secure, url)) return false;
    set_headers(http);
    int code = http.sendRequest("DELETE");
    http.end();
    return (code == 200 || code == 204);
}
