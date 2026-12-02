// hpctl self-update: installs signed releases published on GitHub.
// Included from BSB_LAN_custom_global.h.
//
//  - 3 min after boot, then every 6 h: GET <base>/manifest.json -> {"version":"...","file":"..."}
//  - version differs from ours -> download <base>/<file> over TLS (built-in Mozilla CA bundle),
//    stream it into the OTA partition; Update verifies the ECDSA-P256 signature appended by
//    CI (bin_signing.py) before the new image may boot; then reboot.
//  - Local builds (HPCTL_FW_VERSION "dev") only report the newer version, never install.
//  - State goes to HA as an `update` entity (topic hpctl/<mac>/update).
// Requires the build flag -DUPDATE_SIGN (scripts/build.sh sets it).

// BSB-LAN #defines MAJOR/MINOR/PATCH (bsb-version.h); HTTPClient has a PATCH() method.
#pragma push_macro("MAJOR")
#pragma push_macro("MINOR")
#pragma push_macro("PATCH")
#undef MAJOR
#undef MINOR
#undef PATCH
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#pragma pop_macro("PATCH")
#pragma pop_macro("MINOR")
#pragma pop_macro("MAJOR")
#include "public_key.h"

#if __has_include("hpctl_version.h")
#include "hpctl_version.h"
#endif
#ifndef HPCTL_FW_VERSION
#define HPCTL_FW_VERSION "dev"
#endif
#define HPCTL_UPDATE_BASE "https://github.com/driveps/bsb-hpctl-firmware/releases/latest/download/"
#define HPCTL_UPDATE_FIRST_MS (3UL * 60 * 1000)
#define HPCTL_UPDATE_EVERY_MS (6UL * 3600 * 1000)

static unsigned long hpctl_upd_last = 0;
static bool hpctl_upd_checked = false;
static char hpctl_latest[40] = "";
static char hpctl_upd_note[64] = "";

static bool hpctl_is_dev() { return strcmp(HPCTL_FW_VERSION, "dev") == 0; }

// GET a small text resource (manifest). Follows GitHub's redirect to its asset host.
static bool hpctl_get_text(const char *url, String &out) {
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = code == 200;
  if (ok) out = http.getString();
  else snprintf(hpctl_upd_note, sizeof(hpctl_upd_note), "manifest HTTP %d", code);
  http.end();
  return ok;
}

// Pulls "key":"value" out of a flat JSON object.
static bool hpctl_json_str(const String &js, const char *key, char *dst, size_t n) {
  String k = String("\"") + key + "\"";
  int i = js.indexOf(k);
  if (i < 0) return false;
  i = js.indexOf('"', js.indexOf(':', i + k.length()) + 1);
  int j = js.indexOf('"', i + 1);
  if (i < 0 || j < 0 || (size_t)(j - i - 1) >= n) return false;
  js.substring(i + 1, j).toCharArray(dst, n);
  return true;
}

static void hpctl_publish_update_state(bool in_progress);

// Downloads, verifies and installs; reboots on success. Returns only on failure.
static void hpctl_install(const char *file) {
  char url[200];
  snprintf(url, sizeof(url), HPCTL_UPDATE_BASE "%s", file);
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);
  if (!http.begin(client, url)) { strcpy(hpctl_upd_note, "download: begin failed"); return; }
  int code = http.GET();
  int len = http.getSize();
  if (code != 200 || len <= 0) {
    snprintf(hpctl_upd_note, sizeof(hpctl_upd_note), "download HTTP %d len %d", code, len);
    http.end();
    return;
  }
  hpctl_publish_update_state(true);
  UpdaterECDSAVerifier sign(PUBLIC_KEY, PUBLIC_KEY_LEN, HASH_SHA256);
  if (!Update.installSignature(&sign) || !Update.begin(len)) {
    snprintf(hpctl_upd_note, sizeof(hpctl_upd_note), "begin: %s", Update.errorString());
    http.end();
    return;
  }
  size_t written = Update.writeStream(*http.getStreamPtr());
  http.end();
  if (written != (size_t)len) {
    Update.abort();
    snprintf(hpctl_upd_note, sizeof(hpctl_upd_note), "short download %u/%d", (unsigned)written, len);
    return;
  }
  if (!Update.end()) {   // signature or image check failed: old firmware stays
    snprintf(hpctl_upd_note, sizeof(hpctl_upd_note), "rejected: %s", Update.errorString());
    return;
  }
  if (MQTTPubSubClient && MQTTPubSubClient->connected()) {
    strcpy(hpctl_upd_note, "installed, rebooting");
    hpctl_publish_update_state(true);
    MQTTPubSubClient->loop();
  }
  delay(500);
  ESP.restart();
}

// install=false: only refresh the latest version (HA "Check for update" button).
static void hpctl_update_check(bool install = true) {
  String js;
  char base[200];
  snprintf(base, sizeof(base), HPCTL_UPDATE_BASE "manifest.json");
  if (!hpctl_get_text(base, js)) return;
  char file[64];
  if (!hpctl_json_str(js, "version", hpctl_latest, sizeof(hpctl_latest)) ||
      !hpctl_json_str(js, "file", file, sizeof(file))) {
    strcpy(hpctl_upd_note, "manifest unreadable");
    return;
  }
  hpctl_upd_note[0] = '\0';
  if (!install || strcmp(hpctl_latest, HPCTL_FW_VERSION) == 0 || hpctl_is_dev()) return;
  hpctl_install(file);
}

// Set from MQTT (HA buttons), handled in the loop: never download inside the MQTT callback.
static volatile uint8_t hpctl_upd_request = 0;   // 1 = check only, 2 = check and install

static void hpctl_update_loop() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (hpctl_upd_request) {
    bool install = hpctl_upd_request == 2;
    hpctl_upd_request = 0;
    hpctl_upd_checked = true;
    hpctl_upd_last = millis();
    hpctl_update_check(install);   // reboots on a successful install
    hpctl_publish_update_state(false);
    return;
  }
  unsigned long now = millis();
  if (!hpctl_upd_checked ? now < HPCTL_UPDATE_FIRST_MS : now - hpctl_upd_last < HPCTL_UPDATE_EVERY_MS) return;
  hpctl_upd_checked = true;
  hpctl_upd_last = now;
  hpctl_update_check();
  hpctl_publish_update_state(false);
}
