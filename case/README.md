# sigDisplay case

Tool-free 3D printable case for the Guition JC4827W543C (4.3" ESP32-S3, capacitive touch), with room inside for a LiPo battery and a choice of desk stands at 15°, 30° or 35°. No screws, no supports.

Outside size: 125.6 x 84.8 x 31.3 mm.

![front](renders/front.png)
![exploded](renders/exploded.png)
![on the 35 degree stand](renders/on-stand-35.png)

## Parts

| File | Qty | Notes |
|---|---|---|
| `fit_test.stl` | optional | Just the front frame and pins (about 30 min). Print it first if you want to check your board fits before printing the rest |
| `front_shell.stl` | 1 | The main case. Prints screen side down |
| `retainer.stl` | 1 | Clip-in plate that holds the board down, with a notch over the battery socket for the plug |
| `back_cover.stl` | 1 | Slides in from the bottom edge and clicks shut |
| `button.stl` | 1 | Plunger for the board's SW1 button |
| `stand.stl` | optional | 15° desk stand |
| `stand_30.stl` | optional | 30° desk stand |
| `stand_35.stl` | optional | 35° desk stand |

Every STL is already turned the right way for printing. None of them need supports, so leave supports off: they would fill the screen window and the slots.

The stands work with the case either way up, and leave the middle open so the button and battery lead are never blocked. The steeper stands have longer bases so they stay steady when you tap the screen.

## Printing

- **Material:** PETG if you can, as it copes better than PLA with the warmth of a charging battery. PLA works too.
- **Settings:** 0.2 mm layers, 3 walls, 20% infill, supports off.
- **Clean pins:** the four locating pins in the front shell are small. Turn on your slicer's minimum layer time (Bambu Studio: "Slow printing down for better layer cooling", on by default), keep part cooling on, and turn on "avoid crossing walls" to stop strings between the posts.
- **Stronger clips (optional):** a 100% infill modifier over the retainer's four side clips and the back cover's latch tab makes them last longer.

All the parts fit on a 256 x 256 mm bed (Bambu P1/P2/X1 and similar), over one or two plates.

## Assembly

1. **Button:** from inside the front shell, push the button out through the square hole in the top edge. Its flange stays inside.
2. **Board:** lay the display in, screen down, with its corner holes over the four pins. The SW1 edge goes towards the button and the USB-C socket lines up with the side opening.
3. **Battery lead:** plug the battery into P6 on the board (check polarity first, see below).
4. **Clip-in plate:** lay it over the back of the board with its big cut-out over the ESP32 module (keeps plastic off the WiFi antenna) and press it down evenly until the four side clips click into the wall grooves.
5. **Battery:** stick it to the plate with double-sided foam tape, towards the USB-C side, and tuck the lead along the top edge through the notch.
6. **Back cover:** lettering out, vents at the top. Start it into the grooves at the bottom edge and slide it up until the tab clicks in.

To open it, push the ribbed tab at the bottom edge in and slide the back cover out. To remove the clip-in plate, press each side clip inwards and lift.

## Battery

The board has its own charger chip (IP5306), so a LiPo plugged into P6 charges over USB-C and runs the display when USB is unplugged.

- **Battery:** single-cell 3.7 V LiPo pouch with a protection circuit and a JST 1.25 mm 2-pin plug, **3000 mAh or more** (the board charges at about 2 A, too much for small cells). Up to 92 x 62 x 11 mm fits; a 105080 (10.5 x 50 x 80 mm, 5000 mAh) is a good fit.
- **Polarity:** plug wiring on these batteries is often the opposite way to the board. Measure the plug with a multimeter and make sure its + pin lands on BAT+ before plugging in. If it's backwards, lift each wire's latch tab in the plug with a pin and swap the two wires. Reversed polarity will kill the charger.
- **Power:** a short press of SW1 (through the button) starts the display from the battery, as does plugging in USB. It then keeps running until the battery runs flat; SW1 can't switch it off on this board, so unplug the battery to turn it off.
- **Runtime:** roughly 2 hours per 1000 mAh of real capacity at full brightness.

The battery level can also show on screen with a small two-resistor mod, see [Battery level](../README.md#battery-level-optional-mod) in the main README.

## Editing the design

The `step` folder has every part for editing in your own CAD program. The case is also fully parametric: every dimension is at the top of `src/sigdisplay_case.py`. To rebuild it you need Python 3.10 or newer and build123d:

```
pip install build123d
cd src
python3 sigdisplay_case.py   # writes ../stl and ../step
python3 check_fit.py         # checks every part against models of the board and battery
```

Made a change that should be in here, or found something that doesn't fit? Please [open an issue](https://github.com/pugsley21/sigDisplay/issues).

## Credits

Case by pugsley21. Board dimensions from the manufacturer's JC4827W543 specification drawings.
