#!/usr/bin/env python3
"""Set first-boot defaults in the build copy of the BSB-LAN sketch.

These values only apply to a board whose settings storage is empty (new board or
after an erase). Boards with saved settings keep them. Usage: config_defaults.py <sketch dir>
"""
import re
import sys
from pathlib import Path

sk = Path(sys.argv[1])

# The parameters logged once a minute and published to MQTT (BSB-LAN allows 40).
LOG_PARAMS = [8000, 8003, 8006, 8022, 8400, 8413, 8450, 8451, 8454, 8455, 8456, 8457,
              8842, 8843, 8410, 8411, 8412, 8425, 8744, 8700, 8703, 8704, 8830, 8831,
              3113, 3124, 3125, 8741, 8742, 8749, 8820, 8840, 8841, 9031, 9032, 9033,
              8050, 8051, 710, 712]
assert len(LOG_PARAMS) <= 40


def sub(text, pattern, repl, what):
    new, n = re.subn(pattern, repl, text, count=1, flags=re.S | re.M)
    if n != 1:
        sys.exit(f"config_defaults: could not set {what} (BSB-LAN changed?)")
    return new


cfg = sk / "BSB_LAN_config.h"
c = cfg.read_text()
c = sub(c, r"^uint8_t network_type = \w+;", "uint8_t network_type = WLAN;", "network type")   # the NodeMCU has no Ethernet
c = sub(c, r"^unsigned long log_interval = \d+;", "unsigned long log_interval = 60;", "log_interval")
c = sub(c, r"^parameter log_parameters\[40\] = \{.*?\n\};",
        "parameter log_parameters[40] = {\n" + "".join(f"  {{{p}, -1}},\n" for p in LOG_PARAMS) + "};",
        "log_parameters")
c = sub(c, r'^char mqtt_broker_addr\[65\] = "[^"]*";', 'char mqtt_broker_addr[65] = "homeassistant.local:1883";', "MQTT broker")
c = sub(c, r'^char MQTTUsername\[65\] = "[^"]*";', 'char MQTTUsername[65] = "";', "MQTT user")
c = sub(c, r'^char MQTTPassword\[65\] = "[^"]*";', 'char MQTTPassword[65] = "";', "MQTT password")
c = sub(c, r"^byte mqtt_unit_set = \w+;", "byte mqtt_unit_set = CF_MQTT_UNIT_HOMEASSISTANT;", "MQTT units")
c = sub(c, r"^byte LoggingMode = \d+;", "byte LoggingMode = CF_LOGMODE_MQTT | CF_LOGMODE_MQTT_ONLY_LOG_PARAMS;", "logging mode")
cfg.write_text(c)

ino = sk / "BSB_LAN.ino"
s = ino.read_text()
s = sub(s, r"^byte programWriteMode = 0;", "byte programWriteMode = 1;", "write access")   # 1 = standard: OEM params stay locked
ino.write_text(s)
print("config_defaults: first-boot defaults set")
