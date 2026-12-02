// hpctl: curated Home Assistant entities over MQTT discovery.
// The entity list lives in hp_entities.h; this file is the engine.
// Included by BSB_LAN.ino in global scope (after config and globals, before program code).
//
// What it does, once MQTT is connected:
//  1. Reads every parameter referenced as "@<param>" in hp_entities.h and publishes it
//     to BSB-LAN's normal status topic. Parameters already in the log list are read
//     only once (to learn their category); BSB-LAN's logger publishes them afterwards.
//  2. Publishes one retained HA discovery config per entity, again after every reconnect.
// Writes from HA go to BSB-LAN's own "<topic>/set" handler, which honours write access.

#define HPCTL_POLL_MS 60000UL
#define HPCTL_MAX_PARAMS 40

struct HpEntity {
  const char *component;   // HA platform: sensor, number, climate, ...
  const char *id;          // stable id; part of unique_id and entity_id
  const char *json;        // discovery config with "@<param>" placeholders
};

#include "hp_entities.h"
#include "hpctl_update.h"

static char hpctl_macs[13] = "";   // board MAC, lowercase hex: ids and topics
static float hpctl_param[HPCTL_MAX_PARAMS];
static int16_t hpctl_cat[HPCTL_MAX_PARAMS];
static uint8_t hpctl_nparams = 0;
static bool hpctl_polled_once = false;
static bool hpctl_announced = false;
static bool hpctl_was_connected = false;
static unsigned long hpctl_last_poll = 0;
static char hpctl_buf[2000];

static int hpctl_index(float p) {
  for (int k = 0; k < hpctl_nparams; k++) if (hpctl_param[k] == p) return k;
  return -1;
}

static void hpctl_collect_params() {
  for (size_t e = 0; e < sizeof(HP_ENTITIES) / sizeof(HP_ENTITIES[0]); e++) {
    for (const char *s = HP_ENTITIES[e].json; *s; s++) {
      if (*s != '@') continue;
      char *end;
      float p = strtof(s + 1, &end);
      if (end == s + 1 || hpctl_index(p) >= 0) continue;
      if (hpctl_nparams >= HPCTL_MAX_PARAMS) return;   // extra parameters are ignored
      hpctl_param[hpctl_nparams] = p;
      hpctl_cat[hpctl_nparams] = -1;
      hpctl_nparams++;
    }
  }
}

static bool hpctl_is_logged(float p) {
  for (int i = 0; i < numLogValues; i++) {
    if (log_parameters[i].number == p && log_parameters[i].dest_addr == -1) return true;
  }
  return false;
}

static void hpctl_poll() {
  for (int k = 0; k < hpctl_nparams; k++) {
    float p = hpctl_param[k];
    if (hpctl_polled_once && hpctl_cat[k] >= 0 && (LoggingMode & CF_LOGMODE_MQTT_ONLY_LOG_PARAMS) && hpctl_is_logged(p)) continue;
    query(p);
    hpctl_cat[k] = decodedTelegram.cat;
    if (LoggingMode & CF_LOGMODE_MQTT_ONLY_LOG_PARAMS) {   // otherwise query() has published it already
      parameter prm;
      prm.number = p;
      prm.dest_addr = -1;
      mqtt_sendtoBroker(prm);
    }
  }
  hpctl_polled_once = true;
}

// Closes the JSON object in hpctl_buf (length n, ending in '}') with the fields every
// entity shares: ids, availability and the "Heat pump" device block.
static bool hpctl_append_common(size_t n, const char *component, const char *id) {
  size_t cap = sizeof(hpctl_buf);
  while (n > 0 && hpctl_buf[n - 1] != '}') n--;   // reopen the object
  if (n == 0) return false;
  n--;
  int w = snprintf(hpctl_buf + n, cap - n,
    ",\"unique_id\":\"hp_%s_%s\",\"default_entity_id\":\"%s.heat_pump_%s\","
    "\"availability_topic\":\"%s/status\","
    "\"device\":{\"identifiers\":[\"hp_%s\"],\"name\":\"Heat pump\",\"manufacturer\":\"BSB-LAN\","
    "\"model\":\"hpctl on BSB-LAN %s\",\"sw_version\":\"" HPCTL_FW_VERSION "\"}}",
    hpctl_macs, id, component, id, MQTTTopicPrefix, hpctl_macs, BSB_VERSION);
  return w > 0 && (size_t)w < cap - n;
}

// Copies the entity JSON into hpctl_buf: drops line breaks + indentation,
// expands "@<param>" to "<prefix>/<dest>/<cat>/<param>", appends the common fields.
static bool hpctl_render(const HpEntity &e) {
  size_t n = 0, cap = sizeof(hpctl_buf);
  for (const char *s = e.json; *s && n < cap - 1; ) {
    if (*s == '\n') { s++; while (*s == ' ') s++; continue; }
    if (*s == '@') {
      char *end;
      float p = strtof(s + 1, &end);
      int k = hpctl_index(p);
      if (end == s + 1 || k < 0 || hpctl_cat[k] < 0) return false;
      int w = snprintf(hpctl_buf + n, cap - n, "%s/%d/%d/%g", MQTTTopicPrefix, bus->getBusDest(), hpctl_cat[k], p);
      if (w < 0 || (size_t)w >= cap - n) return false;
      n += w;
      s = end;
      continue;
    }
    hpctl_buf[n++] = *s++;
  }
  hpctl_buf[n] = '\0';
  return hpctl_append_common(n, e.component, e.id);
}

// Firmware `update` entity: shows installed vs latest release; installs happen on the board.
static void hpctl_publish_update_state(bool in_progress) {
  if (MQTTPubSubClient == nullptr || !MQTTPubSubClient->connected() || !hpctl_macs[0]) return;
  char topic[64], js[300];
  snprintf(topic, sizeof(topic), "hpctl/%s/update", hpctl_macs);
  snprintf(js, sizeof(js),
    "{\"installed_version\":\"" HPCTL_FW_VERSION "\",\"latest_version\":\"%s\",\"in_progress\":%s,"
    "\"release_summary\":\"%s\",\"release_url\":\"https://github.com/driveps/bsb-hpctl-firmware/releases\"}",
    hpctl_latest[0] ? hpctl_latest : HPCTL_FW_VERSION, in_progress ? "true" : "false",
    hpctl_upd_note[0] ? hpctl_upd_note : (hpctl_is_dev() ? "local build: updates are not installed" : ""));
  MQTTPubSubClient->publish(topic, js, 1, true);
}

static void hpctl_announce() {
  char topic[128];
  for (size_t e = 0; e < sizeof(HP_ENTITIES) / sizeof(HP_ENTITIES[0]); e++) {
    const HpEntity &ent = HP_ENTITIES[e];
    if (!hpctl_render(ent)) continue;   // unknown parameter or too long: skipped
    snprintf(topic, sizeof(topic), "homeassistant/%s/hp_%s/%s/config", ent.component, hpctl_macs, ent.id);
    MQTTPubSubClient->publish(topic, hpctl_buf, 1, true);
  }
  int n = snprintf(hpctl_buf, sizeof(hpctl_buf),
    "{\"name\":\"Firmware\",\"state_topic\":\"hpctl/%s/update\",\"command_topic\":\"%s/hpctl/%s/install\","
    "\"payload_install\":\"install\",\"device_class\":\"firmware\",\"entity_category\":\"diagnostic\"}",
    hpctl_macs, MQTTTopicPrefix, hpctl_macs);
  if (hpctl_append_common(n, "update", "firmware")) {
    snprintf(topic, sizeof(topic), "homeassistant/update/hp_%s/firmware/config", hpctl_macs);
    MQTTPubSubClient->publish(topic, hpctl_buf, 1, true);
  }
  n = snprintf(hpctl_buf, sizeof(hpctl_buf),
    "{\"name\":\"Check for firmware update\",\"command_topic\":\"%s/hpctl/%s/check\",\"payload_press\":\"check\","
    "\"icon\":\"mdi:update\",\"entity_category\":\"diagnostic\"}",
    MQTTTopicPrefix, hpctl_macs);
  if (hpctl_append_common(n, "button", "firmware_check")) {
    snprintf(topic, sizeof(topic), "homeassistant/button/hp_%s/firmware_check/config", hpctl_macs);
    MQTTPubSubClient->publish(topic, hpctl_buf, 1, true);
  }
  hpctl_publish_update_state(false);
}

// Our commands arrive on <prefix>/hpctl/<mac>/install|check (BSB-LAN subscribes to <prefix>/#);
// everything else goes to BSB-LAN's own handler.
static void hpctl_mqtt_callback(char *topic, uint8_t *payload, size_t len) {
  char ours[96];
  int n = snprintf(ours, sizeof(ours), "%s/hpctl/%s/", MQTTTopicPrefix, hpctl_macs);
  if (hpctl_macs[0] && !strncmp(topic, ours, n)) {
    if (!strcmp(topic + n, "install")) hpctl_upd_request = 2;
    else if (!strcmp(topic + n, "check") && hpctl_upd_request == 0) hpctl_upd_request = 1;
    return;
  }
  mqtt_callback(topic, payload, (unsigned int)len);
}

static void hpctl_loop() {
  if (!hpctl_macs[0]) snprintf(hpctl_macs, sizeof(hpctl_macs), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  hpctl_update_loop();   // runs without MQTT too
  if (!(LoggingMode & CF_LOGMODE_MQTT) || MQTTPubSubClient == nullptr) return;
  if (!MQTTPubSubClient->connected()) { hpctl_was_connected = false; return; }
  if (!hpctl_was_connected) {   // (re)connected: BSB-LAN has just set its own callback
    hpctl_was_connected = true;
    hpctl_announced = false;
    MQTTPubSubClient->setCallback(hpctl_mqtt_callback);
  }
  if (hpctl_nparams == 0) hpctl_collect_params();
  unsigned long now = millis();
  if (!hpctl_polled_once || now - hpctl_last_poll >= HPCTL_POLL_MS) {
    hpctl_last_poll = now;
    hpctl_poll();
  }
  if (!hpctl_announced) {
    hpctl_announce();
    hpctl_announced = true;
  }
}
