# Heat pump adapter: setup guide

This small board connects your heat pump to Home Assistant. Once it is set up you
get a **Heat pump** device in Home Assistant with:

- **Heating**: on/off, Schedule / Comfort / Eco, and the comfort temperature
- **Hot water**: on/off and its temperature
- **Bath boost**: heats the hot water tank once, right now (same as BOOST on the
  heat pump's panel)
- **Eco temperature**, and status: outdoor, flow and return temperatures,
  compressor, hot water

It also has its own web page with every setting of the heat pump.

Setup takes about 20 minutes. You need a phone and your Home Assistant.

## 1. Connect the board

Ask the person who gave you the board to show you where it connects. In short:
**switch the heat pump off**, connect the two wires from the board to the
heat pump controller's BSB terminals (polarity matters), switch the heat pump
on again. The board is powered from there or from a USB phone charger.

## 2. Put the board on your WiFi

1. On your phone, open the WiFi settings and join the network **`BSB-LAN`**.
   Password: **`BSB-LPB-PPS-LAN`**.
2. Open the browser and go to **http://192.168.4.1**.
3. Click **Settings**. Under the network/WiFi part, enter your home WiFi name and
   password. Leave everything else as it is.
4. Click **Save** at the bottom. The board restarts and joins your WiFi. The
   `BSB-LAN` network disappears; your phone returns to your normal WiFi.

If you typed the WiFi password wrong, the `BSB-LAN` network comes back after a
minute. Start again at step 1.

## 3. Prepare Home Assistant (one time)

1. **Install the MQTT broker.** Settings → Add-ons → Add-on store → search
   **Mosquitto broker** → Install → Start. Turn on "Start on boot".
2. **Turn on the MQTT integration.** Settings → Devices & services. An **MQTT**
   box shows up under "Discovered". Click **Add** / **Configure** and **Submit**.
3. **Create a login for the board.** Settings → People → **Users** tab → Add user
   (if you don't see the Users tab: your profile → turn on "Advanced mode").
   - Name: `bsb-lan`, username: `bsb-lan`
   - Choose a password and write it down
   - Turn on "Can only log in from the local network"; leave "Administrator" off

## 4. Connect the board to Home Assistant

1. Find the board's web page: in your router's device list it is called
   **BSB-LAN**, or try **http://bsb-lan.local** on a computer.
2. Click **Settings**, find the **MQTT** part:
   - **Username**: `bsb-lan`
   - **Password**: the password from step 3
   - Leave the broker as `homeassistant.local:1883`.
3. Click **Save**. The board restarts.

Within 2–3 minutes Home Assistant shows a new device **Heat pump**
(Settings → Devices & services → MQTT → devices). Add it to your dashboard.

## What if…

| Problem | What to do |
|---|---|
| No "Heat pump" device after 5 minutes | In the board's Settings, replace `homeassistant.local` in the MQTT broker with your Home Assistant's IP address (Settings → System → Network in Home Assistant), e.g. `192.168.1.10:1883`. Save. |
| Still nothing | Check the username/password in the board's MQTT settings match the `bsb-lan` user exactly. Check the Mosquitto add-on is running. |
| Values say "unknown" or "---" | The board has WiFi but no connection to the heat pump. Check the two wires. |
| I want to see or change another setting | Open the board's web page → **Heater functions**. Every setting has a number (e.g. *730 Summer/winter changeover*). Tell the number to the person who maintains the board; a new control appears in Home Assistant with the next update. |
| Updates | Automatic. The board checks for new versions every 6 hours and installs them by itself. To get one right away: on the **Heat pump** device press **Check for firmware update**, then **Install** on the **Firmware** entity. The board restarts in about a minute. |

**Careful in the web page:** you can change heat pump settings there. If you are not
sure what a setting does, leave it. Factory-level settings are locked.
