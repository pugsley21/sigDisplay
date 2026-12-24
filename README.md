# sigDisplay

> **You are looking at the `beta` branch (v1.1.0-beta).** It adds EV charger support with a Car today screen, battery and inverter temperatures, night dimming, an on-screen settings page and WiFi changes by QR code, and has not been tested on every system yet. For the stable version, use the [latest release](https://github.com/pugsley21/sigDisplay/releases/latest) or the [`main` branch](https://github.com/pugsley21/sigDisplay/tree/main).

A live solar, battery, grid and home energy display for **Sigenergy** systems, built with [ESPHome](https://esphome.io) on a cheap 4.3" ESP32-S3 touchscreen.

It talks to the Sigenergy system directly over **Modbus TCP** on your local network. No cloud, no app, no account, and it keeps working when the internet is down. Home Assistant is optional: the display runs standalone, and if you do have HA, every reading and setting also shows up there.

**[Install it from your browser](https://pugsley21.github.io/sigDisplay/)** - plug the display in by USB, click Install, enter your WiFi. No ESPHome setup needed (Chrome or Edge on a computer).

![sigDisplay live screen](images/preview.png)

*Live screen (rendered preview with sample values). The dots animate along each line in the direction energy is flowing.*

## Features

- **Live power flow diagram** - solar, grid, home and battery around a central junction, with animated dots showing which way energy is moving (faster dots = more power)
- **Import / export and charge / discharge** shown at a glance
- **Battery time remaining** while discharging, and **time to full** while charging
- **Battery and inverter temperatures** on the live screen, turning orange if they run hot
- **Night dimming** - the screen dims (or turns off) overnight, and a tap brings it back for 30 seconds
- **On-screen settings** - hold anywhere for theme, night dimming, screen mode and WiFi details, no Home Assistant needed
- **Change WiFi from the screen** - scan a QR code with your phone and pick the new network, no typing on the display
- **Four history screens** - Power today, Solar today, Battery today and Last 7 days
- **Dark and light themes**, remembered across restarts
- **EV charger support (beta)** - Sigenergy AC (EVAC) and DC chargers are found automatically and appear on the live screen and in the history, with nothing to configure. See [EV chargers (beta)](#ev-chargers-beta)
- **Off-grid banner** - the top bar turns red with OFF GRID during a power cut
- **Auto-discovery** - finds the Sigenergy system on your network by itself and remembers it
- **Home Assistant integration** - around 30 sensors plus settings for theme, screen mode and cycle interval
- **Over-the-air updates** after the first flash

## Screens

| Screen | What it shows |
|---|---|
| **LIVE** | Power flow diagram, battery charge level and time left / time to full, battery (BAT) and inverter (INV) temperatures top right. With an EV charger, a car node appears top left |
| **POWER TODAY** | Hour by hour: where energy came from (solar, battery, grid - above the line) and where it went (home, battery charging, export and EV - below the line), with totals for the day |
| **SOLAR TODAY** | Solar by hour, with yesterday shown as grey bars behind it, and today's total compared with yesterday at the same time of day |
| **BATTERY TODAY** | Charge level by hour, the day's low point and when the battery reached full (or its peak), and energy in and out |
| **CAR TODAY** | Only with an EV charger. Hour by hour charging, split by where the energy came from (solar, battery, grid), with the kWh charged today and the solar share |
| **LAST 7 DAYS** | Solar generated against energy used (home plus EV) for each of the last 7 days, the best solar day, and self-supply (the share of your use not bought from the grid) |

![Power today screen](images/power-today.png)

*Power today (rendered preview with sample values).*

## Using the display

- **Tap** anywhere to go to the next screen: LIVE, POWER TODAY, SOLAR TODAY, BATTERY TODAY, CAR TODAY (only with an EV charger), LAST 7 DAYS, then back to LIVE.
- **Long press** (hold for about a second) to open **Settings**. It opens **when you let go**, not while you are still holding. Hold again, or tap DONE, to close it. It also closes by itself after a minute without a touch.

### Settings

![Settings page](images/settings.png)

| Setting | What it does |
|---|---|
| THEME | Dark or light |
| DIMMING | Night dimming on or off |
| NIGHT FROM / NIGHT TO | When night dimming applies, in 30 minute steps |
| DAY LEVEL / NIGHT LEVEL | Backlight brightness for day and night. NIGHT LEVEL 0% turns the screen off overnight |
| SCREENS | BY TAP, CYCLE (change screens automatically) or LIVE ONLY |
| CYCLE | How long each screen shows in CYCLE mode |
| CAR | ALWAYS shows the car on the live screen when a charger is found; PLUGGED IN shows it only while a car is connected |
| WIFI / ADDRESS / SIGNAL | The network the display is on, its IP address and signal strength |

Every setting is also in Home Assistant, and the two stay in step.

### Changing WiFi

![WiFi setup page](images/wifi-setup.png)

1. Hold to open Settings and tap **CHANGE WIFI**.
2. The display starts its own setup hotspot, **sigDisplay Setup**, with a new random password each time, and shows a QR code.
3. Scan the code with your phone camera to join the hotspot. A page opens listing nearby networks (if it does not, go to 192.168.4.1).
4. Pick your network and enter its password on your phone. The display connects and restarts on the new network.

The display keeps its current connection while you do this. If nothing happens within 10 minutes, or you tap CANCEL, it restarts on the network it had before. Because the password changes every time and only appears on the screen, someone has to be standing at the display to change its WiFi.

If the display cannot find its WiFi at all (for example after moving house), it starts a setup hotspot named after the device by itself after a minute, as ESPHome devices always do.

The top bar shows the current screen, the time, and **NO LINK** if the display has lost contact with the Sigenergy system.

### Night dimming

Between **Night starts** and **Night ends** (22:00 to 06:00 unless you change them in Home Assistant), the backlight fades down to the **Night brightness** level. Set it to 0% to turn the screen off overnight.

While the screen is dimmed, the first tap only wakes it: it goes back to full brightness for 30 seconds without changing screens. Taps while it is awake work as normal and keep it awake. If you change the backlight yourself from Home Assistant, your setting stays until the next change between day and night.

### Temperatures

The top right of the live screen shows the battery temperature (average cell temperature) and the inverter's internal temperature. They turn orange from 45°C for the battery and 75°C for the inverter. These are only a heads-up: the Sigenergy system protects itself and raises its own alarms well before anything is unsafe. A line that never appears means your system does not report that temperature over Modbus.

### History

The history screens are built from the display's own readings, so they start empty when you first install sigDisplay:

- Hourly bars fill in from the moment it starts running.
- The comparison with yesterday starts working on the second day.
- LAST 7 DAYS gains one day at each midnight.

History is saved to the display's flash every 15 minutes and at midnight, so a power cut loses at most 15 minutes. Whole days with the display switched off show as `--`.

### Home Assistant controls

| Entity | Purpose |
|---|---|
| Dark mode | Switch between dark and light themes (stays in sync with the settings page) |
| Screen mode | **By tap** (default), **Cycle** (change screens automatically), or **Live only** (stay on the live screen; taps do nothing, long press still opens settings) |
| Car on live screen | **Always** (default) or **When plugged in** |
| Cycle interval | 10, 20, 30 or 60 seconds between screens in Cycle mode |
| Reset display history | Clears all stored history |
| Search for Sigenergy again | Forces a new network search (for example after replacing the inverter) |
| Sigenergy address | The address the display is currently using |
| Night dimming | Turns night dimming on or off |
| Night starts / Night ends | When the night brightness applies (default 22:00 to 06:00) |
| Day brightness / Night brightness | Backlight levels. Night brightness 0% turns the screen off overnight |
| EV demo | Shows made-up EV charging on the screen, to see the EV layout without a charger. Display only: Home Assistant sensors and history stay real. Turns itself off after a restart |

## Hardware

**Guition JC4827W543C** - ESP32-S3 (4 MB flash, 8 MB PSRAM) with a 4.3" 480x272 IPS display and GT911 capacitive touch, powered over USB-C.

Buy it from the GUITION Official Store on AliExpress: https://www.aliexpress.com/item/1005006729377800.html

The board comes in three versions. Choose the **C** (capacitive touch) option. The R version has resistive touch and needs a different touch config; the N version has no touch.

### Battery level (optional mod)

The board can run from a single-cell LiPo plugged into the P6 BAT socket, charged over USB-C by the on-board IP5306 chip. That chip can't tell the ESP32 anything, so to show the battery level in the top bar (next to the clock) the battery voltage has to be wired to a spare analog pin. Two resistors do it:

```
battery red lead (BAT+) ---[100k]---+--- IO5 (on the P2 connector)
                                    |
                                  [100k]
                                    |
                               GND (on P4 or P5)
```

- Use two 100 kOhm resistors (1% if you have them). An optional 100 nF capacitor from IO5 to GND steadies the reading.
- Take BAT+ from the battery's own red lead (a small splice), not from the board. That way unplugging the battery drops the reading to 0 V and the icon hides. On the board side, the charger holds about 4.2 V on the BAT pad even with no battery fitted, so the display would show a full battery that isn't there.
- A JST 1.25 mm 4-pin lead plugged into P2 and a 4-pin lead into P4 or P5 means nothing has to be soldered to the board itself.
- The divider draws about 20 uA, nothing next to the display's own draw.

Then turn it on at the top of `sigdisplay.yaml` and install again:

```yaml
substitutions:
  display_battery: "true"
```

The icon only shows while a battery is connected, and turns red at 15%. The percentage is approximate (it comes from the voltage) and reads high while charging. Home Assistant also gets **Display battery** and **Display battery voltage** sensors (disabled by default, under Diagnostic).

Check the battery plug's polarity with a multimeter before plugging it in: the + pin must land on BAT+ on the board. Many LiPos come with the plug wired the other way round.

## Requirements

- A Sigenergy system (SigenStor, Sigen Hybrid or similar) with the **Modbus TCP server enabled**. In the mySigen app: System > System Settings > Modbus TCP Server Settings. If the option is missing, your installer may need to turn it on.
- The display and the Sigenergy system on the **same network / subnet** for auto-discovery. If they are on different VLANs, set `host:` manually (see below).
- 2.4 GHz WiFi.
- ESPHome 2026.11 or newer (tested on 2026.11.3), for example the ESPHome Builder add-on in Home Assistant.

## Installation

### The easy way: from your browser

Go to **https://pugsley21.github.io/sigDisplay/** in Chrome or Edge on a computer, plug the display in with a USB-C data cable and click **Install** (stable or beta). After flashing it asks for your WiFi over USB, then finds your Sigenergy gateway on its own and shows up in Home Assistant as a new ESPHome device.

The browser firmware has no WiFi details or other settings baked in (it is built from `sigdisplay-web.yaml`), and each board gets a unique name like `sigdisplay-a1b2c3`. Optional extras that need hardware changes, such as the battery level mod, are off in it. To turn those on or change anything else, use the manual install below.

### Manual install with the ESPHome add-on

Use a [release](https://github.com/pugsley21/sigDisplay/releases) rather than the latest `main` branch: releases are tested on real hardware, while `main` may contain work in progress.

1. **Copy the files** from the release into your ESPHome config folder (the folder that holds your other device YAML files, `/config/esphome/` on Home Assistant OS):

   ```
   esphome/
     sigdisplay.yaml
     sigdisplay_ui.h          <- next to the YAML, not inside components/
     components/
       sigen/
         __init__.py
         binary_sensor.py
         sensor.py
         sigen.cpp
         sigen.h
   ```

   Make sure `__init__.py` keeps its double underscores on both sides. If you copy files from Windows, check they have not picked up a hidden `.txt` extension.

2. **Add your WiFi details** to `secrets.yaml` (see `secrets.yaml.example`).

3. **Set your time zone** in the `time:` section of `sigdisplay.yaml` (it defaults to `Australia/Adelaide`). This matters for the history screens, which roll over at local midnight.

4. **First flash over USB.** Either:
   - Open https://web.esphome.io, connect the board, click **Prepare for first use**, set up WiFi, then adopt it in ESPHome Builder and install `sigdisplay.yaml` wirelessly, or
   - In ESPHome Builder choose **Install > Manual download > Factory format**, then flash the `.bin` from https://web.esphome.io.

   If the board is not detected, hold **BOOT**, tap **RST**, then release BOOT.

5. After that, all updates go over the air.

### Optional: pull the `sigen` component straight from GitHub

Instead of copying the `components/` folder, you can let ESPHome download the `sigen` component from this repository, pinned to a release. In `sigdisplay.yaml`, replace the `external_components:` block with:

```yaml
external_components:
  - source: github://pugsley21/sigDisplay@v1.0.0
    components: [sigen]
```

You still need `sigdisplay.yaml` and `sigdisplay_ui.h` in your ESPHome folder. To upgrade later, change the version tag and install again; your build only changes when you change the tag.

## Configuration

```yaml
sigen:
  id: sigen_hub
  # host: 192.168.1.50   # optional - leave out to auto-discover
  port: 502
  unit_id: 247          # Sigenergy plant address
  update_interval: 2s   # minimum 1s
  register_type: input  # change to "holding" if your system rejects input register reads
```

### EV chargers

```yaml
sigen:
  # ...
  ev_charger: true            # default - set to false to stop looking for chargers
  ac_charger_device_id: 2     # optional - skip the search and use these Modbus device IDs
  dc_charger_device_id: 1
```

### Auto-discovery

With no `host:` set, the display scans its own subnet for anything listening on port 502, then confirms it is a Sigenergy plant by reading the running-state register at unit ID 247. The address it finds is saved, so later boots connect straight away. If that address stops answering three times in a row, it searches again. The first search takes about 20-30 seconds.

## Troubleshooting

Check the device logs for lines starting with `[sigen]`.

| Log message | Meaning |
|---|---|
| `No Sigenergy system found on this subnet` | Modbus TCP is off, or the system is on another network. Enable it in mySigen, or set `host:`. |
| `Cannot connect to ... - is Modbus TCP enabled?` | The address is right but nothing is answering on port 502. |
| `answered with Modbus exception 0x01` | Found the system, but it wants holding registers. Set `register_type: holding`. |
| `Registers ... not supported by this system, skipping them` | Older Sigenergy firmware without that register block. Everything else keeps working. |
| `No EV charger found` | Normal without a charger. If you do have one, see [EV chargers (beta)](#ev-chargers-beta). |
| `EV charger not answering, trying again in 60s` | The charger stopped answering. Solar, battery and grid keep updating; the car shows OFFLINE until it is back. |

**The screen still shows the old version after an install.** Check the device log for `OTA rollback detected`. That means the new firmware crashed during startup and the ESP32 automatically went back to the previous version. Connect the board by USB, open the logs at https://web.esphome.io and install again to capture the crash message.

**Text is upside down:** change `rotation: 180` to `0` under `lvgl:`. **Touches land in the mirror-image position:** set both `mirror_x` and `mirror_y` to `false` under `touchscreen:`.

**Screen changes feel slow:** change both `animation: MOVE_LEFT` lines to `animation: NONE`.

## EV chargers (beta)

sigDisplay supports Sigenergy's own chargers: the **AC charger (EVAC)** and the **DC charger** module. Other brands (Tesla Wall Connector and so on) are not supported yet.

![Live screen with an EV charging](images/live-ev.png)

*Live screen while a car charges (rendered preview with sample values). The car's battery percentage under the icon only appears with a DC charger, because AC chargers cannot read it.*

![Power today with EV charging](images/power-today-ev.png)

*Power today with an evening charge. The EV row and purple bars only appear on systems with a charger.*

![Car today](images/car-today.png)

*Car today: each hour's charging split by source. The split uses the same mix as everything else using power at that moment, so if the house and car share 6 kW of solar and 2 kW from the grid, the car's share is three quarters solar. Charging recorded by v1.1.0-beta.1, before the split existed, shows as grid.*

**What you get with a charger:**

- A car node on the live screen with charging power and status (CHARGING, PLUGGED IN, UNPLUGGED, TO HOME, FAULT, OFFLINE), with animated dots running to the car or, for vehicle-to-home on a DC charger, from it
- EV energy on Power today and Last 7 days
- Home Assistant entities: EV charging power, EV status, EV plugged in, EV session energy and EV battery (DC only), EV total energy, EV charger found and EV charger type
- HOME shows the house on its own, with the car's power taken out, so the car is not counted twice

**How chargers are found:** after connecting, the display checks Modbus device IDs from 1 upwards, the same way the Sigenergy Modbus integration for Home Assistant does: inverters (some with a DC charger) come first, then AC chargers. This takes a few seconds and runs again after a lost connection or when you press **Search for Sigenergy again**. If you add a charger later, press that button. Systems without a charger look exactly as they did before.

**Beta status:** the charger code was written from the Sigenergy register map and tested against a simulated Sigenergy system, but not yet against a real charger. If you have one, please try it and [open an issue](https://github.com/pugsley21/sigDisplay/issues) with:

1. The `[sigen]` lines from the device log just after startup (they show which device IDs were found).
2. While the car is charging, the `EV check:` line that appears once a minute. It shows the raw total load, general load, charger power, solar and grid figures, which confirm whether the home figure is right.
3. A photo of the live screen at the same time, and what the mySigen app shows for home and car.

**Trying the beta:** download the files from the [latest pre-release](https://github.com/pugsley21/sigDisplay/releases) and replace all of them (`sigdisplay.yaml`, `sigdisplay_ui.h` and `components/`), because the new screens and the new component go together. Your history carries over. To go back, install the v1.0.0 files again (history from the beta will start fresh).

**Charger not found?** Set `ac_charger_device_id` (or `dc_charger_device_id`) under `sigen:` to the device ID your installer used. The Sigenergy integration for Home Assistant shows it.

## How it works

- **`components/sigen/`** is a small Modbus TCP client written for ESPHome's ESP-IDF framework. It runs in its own FreeRTOS task, reads the Sigenergy plant registers in a handful of block reads every couple of seconds, and publishes them as ESPHome sensors.
- **`sigdisplay_ui.h`** holds the screen logic: the dark/light palettes, the energy history (integrated from live power readings into hourly buckets, saved to flash), the bar charts and the battery time estimate.
- **`sigdisplay.yaml`** lays out the screens with ESPHome's LVGL integration and wires everything together.

Battery power is calculated as solar + grid - total load (minus any DC charger, which draws from the inverter's DC side), rather than read from the raw ESS power register, because the raw figure includes the system's own consumption and reads higher than the mySigen app. Battery time remaining is energy left above the discharge cut-off divided by the average home draw over the last five minutes; time to full uses the average charge rate.

Register addresses come from the Sigenergy Modbus Protocol (V2.9).

## Roadmap

- EV chargers from other brands (Smart Port, Tesla Wall Connector)
- Plain-language alert cards for system faults

## Credits

Created by [pugsley21](https://github.com/pugsley21).

Inspired by [SigBuddy](https://sigbuddy.com/). This project is not affiliated with or endorsed by Sigenergy or SigBuddy.

## License

Released under the [MIT License](LICENSE). You are free to use, modify and share sigDisplay, including in your own projects, as long as you keep the copyright notice crediting the original author.
