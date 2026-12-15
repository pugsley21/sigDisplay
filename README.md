# sigDisplay

A live solar, battery, grid and home energy display for **Sigenergy** systems, built with [ESPHome](https://esphome.io) on a cheap 4.3" ESP32-S3 touchscreen.

It talks to the Sigenergy system directly over **Modbus TCP** on your local network. No cloud, no app, no account, and it keeps working when the internet is down. Home Assistant is optional: the display runs standalone, and if you do have HA, every reading also shows up there as a sensor.

![sigDisplay preview](images/preview.png)

*Rendered preview of the main screen with sample values. The dots animate along each line in the direction energy is flowing.*

## Features

- **Live power flow diagram** - solar, grid, home and battery around a central junction
- **Animated flow** - dots travel in the direction energy is moving and speed up with power
- **Import / export and charge / discharge** shown at a glance
- **Battery state of charge**
- **Off-grid banner** - the top bar turns red with OFF GRID during a power cut
- **Auto-discovery** - finds the Sigenergy system on your network by itself and remembers it
- **Home Assistant sensors** - around 30 entities including lifetime energy counters, alarms, SOH and cut-off SOCs
- **Over-the-air updates** after the first flash

## Hardware

**Guition JC4827W543C** - ESP32-S3 (4 MB flash, 8 MB PSRAM) with a 4.3" 480x272 IPS display and GT911 capacitive touch, powered over USB-C.

Buy it from the GUITION Official Store on AliExpress: https://www.aliexpress.com/item/1005006729377800.html

The board comes in three versions. Choose the **C** (capacitive touch) option. The R version has resistive touch and needs a different touch config; the N version has no touch.

## Requirements

- A Sigenergy system (SigenStor, Sigen Hybrid or similar) with the **Modbus TCP server enabled**. In the mySigen app: System > System Settings > Modbus TCP Server Settings. If the option is missing, your installer may need to turn it on.
- The display and the Sigenergy system on the **same network / subnet** for auto-discovery. If they are on different VLANs, set `host:` manually (see below).
- 2.4 GHz WiFi.
- ESPHome 2026.11 or newer (tested on 2026.11.3), for example the ESPHome Builder add-on in Home Assistant.

## Installation

1. **Copy the files** into your ESPHome config folder (the folder that holds your other device YAML files, `/config/esphome/` on Home Assistant OS):

   ```
   esphome/
     sigdisplay.yaml
     components/
       sigen/
         __init__.py
         binary_sensor.py
         sensor.py
         sigen.cpp
         sigen.h
   ```

   Make sure `__init__.py` keeps its double underscores on both sides.

2. **Add your WiFi details** to `secrets.yaml` (see `secrets.yaml.example`).

3. **Set your time zone** in the `time:` section of `sigdisplay.yaml` (it defaults to `Australia/Adelaide`).

4. **First flash over USB.** Either:
   - Open https://web.esphome.io, connect the board, click **Prepare for first use**, set up WiFi, then adopt it in ESPHome Builder and install `sigdisplay.yaml` wirelessly, or
   - In ESPHome Builder choose **Install > Manual download > Factory format**, then flash the `.bin` from https://web.esphome.io.

   If the board is not detected, hold **BOOT**, tap **RST**, then release BOOT.

5. After that, all updates go over the air.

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

### Auto-discovery

With no `host:` set, the display scans its own subnet for anything listening on port 502, then confirms it is a Sigenergy plant by reading the running-state register at unit ID 247. The address it finds is saved, so later boots connect straight away. If that address stops answering three times in a row, it searches again. The first search takes about 20-30 seconds.

In Home Assistant you also get:

- **Search for Sigenergy again** - a button that forces a new search (useful after replacing the inverter)
- **Sigenergy address** - the address currently in use

## Troubleshooting

Check the device logs for lines starting with `[sigen]`.

| Log message | Meaning |
|---|---|
| `No Sigenergy system found on this subnet` | Modbus TCP is off, or the system is on another network. Enable it in mySigen, or set `host:`. |
| `Cannot connect to ... - is Modbus TCP enabled?` | The address is right but nothing is answering on port 502. |
| `answered with Modbus exception 0x01` | Found the system, but it wants holding registers. Set `register_type: holding`. |
| `Registers ... not supported by this system, skipping them` | Older Sigenergy firmware without that register block. Everything else keeps working. |

On screen, **NO LINK** in the top bar means the display has lost contact with the Sigenergy system.

If text is upside down, change `rotation: 180` to `0` under `lvgl:`. If touches land in the mirror-image position, set both `mirror_x` and `mirror_y` to `false` under `touchscreen:`.

## How it works

The `sigen` external component (in `components/sigen/`) is a small Modbus TCP client written for ESPHome's ESP-IDF framework. It runs in its own FreeRTOS task, reads the Sigenergy plant registers in a handful of block reads every couple of seconds, and publishes them as ESPHome sensors. The display is built with ESPHome's LVGL integration.

Battery power is calculated as solar + grid - home, rather than read from the raw ESS power register, because the raw figure includes the system's own consumption and reads higher than the mySigen app.

Register addresses come from the Sigenergy Modbus Protocol (V2.9).

## Roadmap

- Today's history (hourly chart) and last 7 days
- Battery time remaining / time to full
- EV charger support (Sigenergy AC/DC, Smart Port, Tesla Wall Connector)
- Plain-language alert cards for system faults
- Night dimming and screen cycling

## Credits

Inspired by [SigBuddy](https://sigbuddy.com/). This project is not affiliated with or endorsed by Sigenergy or SigBuddy.
