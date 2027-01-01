# sigDisplay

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
- **On-screen settings** - hold anywhere for theme, night dimming and brightness, screen mode, car display and WiFi details, no Home Assistant needed
- **Change WiFi from the screen** - scan a QR code with your phone and pick the new network, no typing on the display
- **History screens** - Power today, Solar today, Battery today and Last 7 days, plus Car today with an EV charger
- **Dark and light themes**, remembered across restarts
- **EV charger support (beta)** - Sigenergy AC (EVAC) and DC chargers are found automatically and appear on the live screen and in the history, with nothing to configure. See [EV chargers (beta)](#ev-chargers-beta)
- **Off-grid banner** - the top bar turns red with OFF GRID during a power cut
- **Auto-discovery** - finds the Sigenergy system on your network by itself and remembers it
- **Home Assistant integration** - every reading as a sensor, and every on-screen setting as a control
- **Install from your browser** - one click from [the install page](https://pugsley21.github.io/sigDisplay/), with WiFi set up over USB
- **Over-the-air updates** after the first flash
- **3D printed case** - tool-free, with a battery bay and [desk stands](case/) at 15°, 30° and 35°
- **Battery level (optional)** - a battery icon next to the clock if you run the display from its own LiPo, with a small [two-resistor mod](#battery-level-optional-mod)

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

The top bar shows the current screen and the time, **NO LINK** if the display has lost contact with the Sigenergy system, and **OFF GRID** in red during a power cut. With the optional battery mod, the display's own battery level appears next to the clock.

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

### Night dimming

Between **NIGHT FROM** and **NIGHT TO** (22:00 to 06:00 by default), the backlight fades down to the **NIGHT LEVEL**, and back up to the **DAY LEVEL** in the morning. Set NIGHT LEVEL to 0% to turn the screen off overnight, or switch **DIMMING** off to keep the day level all the time. Change them on the [settings page](#settings) (hold anywhere on the screen) or in Home Assistant, where they are called Night dimming, Night starts, Night ends, Day brightness and Night brightness.

While the screen is dimmed, the first tap only wakes it: it goes back to the day level for 30 seconds without changing screens. Taps while it is awake work as normal and keep it awake. If you change the backlight yourself from Home Assistant, your setting stays until the next change between day and night.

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

### 3D printed case

There's a tool-free printable case in the [`case`](case/) folder: no screws and no supports, with room inside for a LiPo battery and desk stands at 15°, 30° and 35°. The STL files are ready to slice, and the [case README](case/README.md) covers printing and assembly.

![sigDisplay case on its stand](case/renders/on-stand-35.png)

### Battery level (optional mod)

The board can run from a single-cell LiPo plugged into the P6 BAT socket, charged over USB-C by the on-board IP5306 chip. That chip can't tell the ESP32 anything, so to show the battery level in the top bar (next to the clock) the battery voltage has to be wired to a spare analog pin. Two resistors do it:

```
battery red lead (BAT+) ---[R1 100k]---+--------+--- IO5 (P2 pin 4)
                                       |        |
                                   [R2 100k]  [C1 100nF, optional]
                                       |        |
                                       +--------+--- GND (P5 or P4 pin 1)
```

- Use two 100 kOhm resistors (1% if you have them). The optional 100 nF ceramic capacitor (marked 104, either way round) steadies the reading.
- The pin numbers are printed on the board next to each connector: on P2, IO5 is the pin furthest from the dot; on P4 and P5, GND is the pin next to the dot.
- Put R1 right at the splice on the battery lead, so a long wire that rubs through can't short the battery. R2 and C1 go at the board end, near the plugs.
- Take BAT+ from the battery's own red lead (a small splice), not from the board. That way unplugging the battery drops the reading to 0 V and the icon hides. On the board side, the charger can hold about 4.2 V on the BAT pad even with no battery fitted, so the display could show a full battery that isn't there.
- A JST 1.25 mm 4-pin lead plugged into P2 and a 4-pin lead into P4 or P5 means nothing has to be soldered to the board itself.
- The divider draws about 20 uA, nothing next to the display's own draw.
- Before turning it on, measure P2 pin 4 against GND with the battery plugged in: it should read about half the battery voltage (roughly 1.9 to 2.1 V on a charged cell).

Then turn it on at the top of `sigdisplay.yaml` and install again:

```yaml
substitutions:
  display_battery: "true"
```

The icon only shows while a battery is connected, and turns red at 15%. The percentage is approximate (it comes from the voltage) and reads high while charging. Home Assistant also gets **Display battery** and **Display battery voltage** sensors (disabled by default, under Diagnostic).

Check the battery plug's polarity with a multimeter before plugging it in: the + pin must land on BAT+ on the board. Many LiPos come with the plug wired the other way round. If yours is, lift each wire's latch tab in the plug with a pin and swap the two wires over.

**Running on battery:** use a single-cell 3.7 V LiPo of 3000 mAh or more (the board charges at about 2 A) with a protection circuit and a JST 1.25 mm 2-pin plug. A short press of the **SW1** button starts the display from the battery, as does plugging in USB. Once running it stays on through unplugging USB, until the battery runs flat; SW1 can't switch it off on this board, so unplug the battery to turn it off.

## Requirements

- A Sigenergy system (SigenStor, Sigen Hybrid or similar) with the **Modbus TCP server enabled**. In the mySigen app: System > System Settings > Modbus TCP Server Settings. If the option is missing, your installer may need to turn it on.
- The display and the Sigenergy system on the **same network / subnet** for auto-discovery. If they are on different VLANs, set `host:` manually (see below).
- 2.4 GHz WiFi.
- For the browser install: Chrome or Edge on a computer, and a USB-C cable that carries data.
- For a manual install: ESPHome 2026.11 or newer (tested on 2026.11.3 and 2026.12.2), for example the ESPHome Builder add-on in Home Assistant.

## Installation

### The easy way: from your browser

Go to **https://pugsley21.github.io/sigDisplay/** in Chrome or Edge on a computer, plug the display in with a USB-C data cable and click **Install stable** (or **Install beta** to help test new features). After flashing it asks for your WiFi over USB, then finds your Sigenergy gateway on its own and shows up in Home Assistant as a new ESPHome device.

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
         text_sensor.py
   ```

   Make sure `__init__.py` keeps its double underscores on both sides. If you copy files from Windows, check they have not picked up a hidden `.txt` extension.

2. **Add your WiFi details** to `secrets.yaml` (see `secrets.yaml.example`).

3. **Set your time zone** in the `time:` section of `sigdisplay.yaml` (it defaults to `Australia/Adelaide`). This matters for the history screens, which roll over at local midnight.

4. **First flash over USB.** Either:
   - Use [the install page](https://pugsley21.github.io/sigDisplay/) to put sigDisplay on it with WiFi set up, then adopt it in ESPHome Builder and install your own `sigdisplay.yaml` wirelessly, or
   - Open https://web.esphome.io, connect the board, click **Prepare for first use**, set up WiFi, then adopt it in ESPHome Builder and install `sigdisplay.yaml` wirelessly, or
   - In ESPHome Builder choose **Install > Manual download > Factory format**, then flash the `.bin` from https://web.esphome.io.

   If the board is not detected, hold **BOOT**, tap **RST**, then release BOOT.

5. After that, all updates go over the air.

**Upgrading from v1.0.0:** replace all of the files (`sigdisplay.yaml`, `sigdisplay_ui.h` and the `components/` folder), because the new screens and the updated component go together. If you changed anything in your old `sigdisplay.yaml` (time zone, for example), make the same change in the new one. Your history carries over. To go back, install the v1.0.0 files again (history from the newer version will start fresh).

### Optional: pull the `sigen` component straight from GitHub

Instead of copying the `components/` folder, you can let ESPHome download the `sigen` component from this repository, pinned to a release. In `sigdisplay.yaml`, replace the `external_components:` block with:

```yaml
external_components:
  - source: github://pugsley21/sigDisplay@v1.1.0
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

**Charger not found?** Set `ac_charger_device_id` (or `dc_charger_device_id`) under `sigen:` to the device ID your installer used. The Sigenergy integration for Home Assistant shows it.

## How it works

- **`components/sigen/`** is a small Modbus TCP client written for ESPHome's ESP-IDF framework. It runs in its own FreeRTOS task, reads the Sigenergy plant registers in a handful of block reads every couple of seconds, and publishes them as ESPHome sensors.
- **`sigdisplay_ui.h`** holds the screen logic: the dark/light palettes, the energy history (integrated from live power readings into hourly buckets, saved to flash), the bar charts and the battery time estimate.
- **`sigdisplay.yaml`** lays out the screens with ESPHome's LVGL integration and wires everything together.
- **`sigdisplay-web.yaml`**, **`web/`** and **`.github/workflows/web-installer.yml`** make the browser installer: on every change to `main` or `beta`, GitHub Actions builds the firmware without any WiFi details and publishes it with the install page to GitHub Pages.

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
