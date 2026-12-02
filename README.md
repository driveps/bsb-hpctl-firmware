# BSB-LAN + hpctl → Home Assistant

Firmware for an ESP32 [BSB-LAN](https://github.com/fredlcore/BSB-LAN) adapter
(Joy-It NodeMCU ESP32) on an Atlantic Extensa Duo heat pump (Siemens RVS21.831F
controller, device family 211, variant 127).

It is stock BSB-LAN (pinned as a submodule in `vendor/BSB-LAN`), with the full
original web interface, plus a little code of ours in BSB-LAN's custom hook files:

- **Curated Home Assistant entities** over MQTT discovery, grouped as one
  "Heat pump" device: heating (climate), hot water (water heater), Bath boost,
  Eco temperature, status sensors. The list is [`src/hp_entities.h`](src/hp_entities.h).
- **Self-update** from this repo's GitHub releases. The board checks every 6 h and
  installs a new release only if its ECDSA signature matches the key built into
  the firmware.

## How a change reaches a board

1. Edit `src/hp_entities.h` (or anything under `src/`, `defs/`) and push to `main`.
2. CI builds, signs and publishes a release `vYYYY.MM.DD.N`.
3. Within 6 h every board running a release build installs it and reboots;
   new entities show up in Home Assistant by themselves. To skip the wait, press
   **Check for firmware update** on the device, then **Install** on the Firmware entity
   (MQTT commands `<prefix>/hpctl/<mac>/check` and `/install`).

Local builds (`scripts/build.sh`, version `dev`) never install updates; they only
report the newest release in the HA "Firmware" update entity.

### Adding a control or sensor

One line in `src/hp_entities.h`, using the parameter number shown on the
BSB-LAN web page:

```c
HP_NUMBER("summer_winter_limit", 730, "Summer/winter changeover", 8, 30, 0.5, "°C"),
```

Macros: `HP_SENSOR`, `HP_VALUE`, `HP_ENUM_SENSOR`, `HP_COUNTER`, `HP_HOURS`,
`HP_NUMBER`, `HP_BUTTON`. Anything else (climate, water_heater, select) is a raw
discovery JSON where `@<param>` stands for that parameter's BSB-LAN topic.
Every referenced parameter is read once a minute, independent of BSB-LAN's
40-entry log list. Writes only work with BSB-LAN write access ≥ 1.

## New board

**Owners: follow the [setup guide](docs/user-guide.md).**

First-boot defaults (set by `scripts/config_defaults.py`; boards with saved settings keep theirs):
WiFi (falls back to the `BSB-LAN` access point), MQTT on with "only log parameters" and Home Assistant units, broker `homeassistant.local:1883`
with empty login, the 40-parameter log list every 60 s, write access 1 (Standard).


1. Flash `hpctl.factory.bin` from the latest release over USB, e.g. with
   `esptool.py write_flash 0x0 hpctl.factory.bin`.
2. Power it on the BSB adapter. Without WiFi it opens the access point
   **`BSB-LAN`** (password `BSB-LPB-PPS-LAN`); open http://192.168.4.1, Settings,
   and enter the home WiFi.
3. In Settings on the home network:
   - MQTT: broker address, username/password (an HA user for the Mosquitto add-on),
     "Send to MQTT broker" + "Only send log parameters to MQTT", units "Home Assistant".
   - Write access: 1 (Standard) if the owner should be able to change settings.
4. Home Assistant (with the MQTT integration) shows the device "Heat pump".

## Building

```sh
scripts/build.sh                 # local build -> build/out/hpctl.bin
scripts/build.sh flash <ip>      # ... and push it to a board via BSB-LAN web OTA (if enabled)
VERSION=x SIGNING_KEY=key.pem scripts/build.sh   # what CI does: also signs + writes manifest.json
```

Toolchain: arduino-cli 1.2.2, `esp32:esp32@4.0.0`, library `Ethernet@2.0.2`,
partition scheme `min_spiffs`, build flag `-DUPDATE_SIGN`.
`defs/BSB_LAN_custom_defs.h` is the parameter table BSB-LAN generated for this controller.

## Signing key

`src/public_key.h` is the public half. The private key is the repository secret
`HPCTL_SIGNING_KEY` and an offline backup kept by the maintainer. Losing it means
boards can no longer be updated over the air (only by USB).

## License

CC BY-NC-SA 4.0, as BSB-LAN. See [LICENSE](LICENSE).
