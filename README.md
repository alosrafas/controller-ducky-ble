# Controller Ducky BLE for Flipper Zero

Turn your Flipper Zero into a **Bluetooth LE Xbox Wireless Controller** and run **Ducky-style controller scripts**. Controller Ducky BLE keeps the Controller Ducky flow, screens, controller layouts and scripting language, but sends input over Bluetooth LE like the built-in **Bluetooth Remote** app instead of USB. It exposes the real Xbox Wireless Controller (Series X|S Bluetooth) HID profile and Microsoft PnP ID, so macOS GameController, Windows XInput, Linux xpad and Steam recognise it as an Xbox controller.

![Controller mode](screenshots/xbox_controller_screen.png)
![Ducky mode](screenshots/run_script.png)

---

## Table of contents

- [Getting started](#getting-started)
- [Xbox BLE controller](#xbox-ble-controller)
- [Features](#features)
  - [Controller mode](#controller-mode)
  - [Ducky mode](#ducky-mode)
- [Ducky scripting language](#ducky-scripting-language)
- [Building the app](#building-the-app)
- [Installing on your Flipper](#installing-on-your-flipper)
- [Credits](#credits)
- [License](#license)
- [Disclaimer](#disclaimer)

---

## Getting started

1. Open **Controller Ducky BLE** from your Flipper's **Apps** menu.
2. **Select Controller**: press **OK** on **Xbox Controller** (it is the only controller option).
3. **Connect to Host**: the Flipper starts advertising as a Bluetooth gamepad named `Xbox Controller`. Pair it from your computer, phone or tablet's Bluetooth settings. The app waits until the host has set the HID gamepad up.

   On macOS, open **System Settings > Bluetooth** and connect **Xbox Controller** under Nearby Devices. If an older `Ducky ...` entry from a previous version is still in the Bluetooth list, remove it first.
4. **Main menu**: choose **Controller Mode** or **Ducky Mode**.

**Leaving a controller.** Pressing **Back** on the main menu or the connect screen returns to the start screen and disconnects the BLE gamepad. Nothing is sent until you connect the Xbox controller again.

**Losing the host.** If the BLE connection goes away for about a second while in the menu, Controller Mode or a script, the app returns to the start screen and shows **Connection lost**. Press **OK** on Xbox Controller to wait for the host again.

**Exiting.** Leaving the app restores the Flipper's normal Bluetooth profile and its normal pairing keys. Controller Ducky BLE keeps its own BLE bonds in its app data folder, separate from the Flipper's other Bluetooth profiles.

**Pairing trouble / resetting bonds.** If a host was forgotten on the host side or pairing gets stuck, delete `/ext/apps_data/controller_ducky_ble/.bt_keys` on the SD card (and remove the controller from the host's Bluetooth list), then open the app and pair again. The Flipper's other Bluetooth profiles use their own key file and are unaffected.

---

## Xbox BLE controller

The app presents your Flipper to the host as a **real Xbox Wireless Controller over Bluetooth LE** (Xbox Series X|S model 1914: USB VID `045E`, PID `0B13`, Microsoft PnP ID, Xbox HID report descriptor and 16-byte input report). PS5/DualSense and Switch Pro options have been removed; only Xbox controller emulation is offered.

### Xbox BLE controller profile

The custom profile advertises HID service `0x1812` with appearance `0x03C4` (gamepad), advertises as `Xbox Controller`, supports Just Works pairing/bonding, and exposes a Microsoft Device Information service (Manufacturer `Microsoft`, PnP ID `045E:0B13` version `0509`, Xbox serial number).

**Input report 1 (16 bytes without Report ID):**

| Bytes | Contents |
|---|---|
| 0–1 | Left stick X: `uint16` little-endian, `0x8000` center, `0xFFFF` right |
| 2–3 | Left stick Y: `uint16` little-endian, `0x8000` center, `0xFFFF` down |
| 4–5 | Right stick X: `uint16` little-endian, `0x8000` center, `0xFFFF` right |
| 6–7 | Right stick Y: `uint16` little-endian, `0x8000` center, `0xFFFF` down |
| 8–9 | Left trigger: 10-bit value `0..1023` (+ 6 pad bits) |
| 10–11 | Right trigger: 10-bit value `0..1023` (+ 6 pad bits) |
| 12 | D-pad hat: 0 neutral, 1 up, 2 up-right, 3 right, 4 down-right, 5 down, 6 down-left, 7 left, 8 up-left |
| 13–14 | Buttons: bit 0 A, 1 B, 3 X, 4 Y, 6 LB, 7 RB, 10 View, 11 Menu, 12 Guide, 13 L3, 14 R3; other bits unused/padding |
| 15 | Share button (bit 0; mapped from Capture/Touchpad) |

Output report 3 (rumble commands from the host) is accepted for protocol compatibility but ignored; rumble is not implemented. The device also exposes the standard Battery service.

Reports are sent when the controller state changes (at most every 8 ms), not continuously.

---

## Features

### Controller mode

Play directly with the Flipper. The screen shows a picture of the controller that lights up as you press buttons, so you can see exactly what is being sent to the host. The name of the active layout is shown in the middle of the picture.

**Layouts: changing what the buttons do**

The Flipper has only six keys, so Controller mode has six layouts that put different controller buttons under them. **Holding OK** cycles through them in order and wraps around.

| Layout | Arrow keys | OK (tap) | Back (tap) |
|---|---|---|---|
| **D-Pad** | D-Pad | A | B |
| **L-Stick** | Left stick | A | B |
| **R-Stick** | Right stick | A | B |
| **Face** | Face buttons (see below) | Menu | View |
| **Shoulder** | Up: LT<br>Down: RT<br>Left: LB<br>Right: RB | Xbox | Share |
| **Home** | Left: View<br>Right: Menu | Xbox | none |

**Face layout:** the arrow keys press the face buttons by position.

| Arrow key | Position | Button |
|---|---|---|
| Up | North | Y |
| Right | East | B |
| Down | South | A |
| Left | West | X |

**Home layout:** the three buttons in a row at the top centre of the controller (View, Xbox, Menu). Hold Left and Right while you tap OK to press all three at once.

**Not reachable from the Flipper's keys:** stick clicks (LS/RS) are only available from Ducky scripts. Triggers (`LT`/`RT`) are digital: fully pressed (trigger value 1023) or released (0). The Share button is available from the Shoulder layout and Ducky scripts.

### Ducky mode

Run scripts from the SD card that press controller buttons automatically, like USB Rubber Ducky payloads but for gamepads. Use them for macros, repetitive grinding, menu navigation, input testing and automation.

1. Choose **Ducky Mode** from the main menu.
2. Pick a `.txt` script from the list (up to 24 scripts, sorted by name).
3. The script runs as soon as the BLE gamepad is ready. The screen shows the script name, line number, state and action being executed.

| While | Back | OK |
|---|---|---|
| Running | Stop the script | |
| Done or stopped | Return to the script list | Run it again |

If a script can't run (wrong `CONTROLLER` header, loop error, file can't be opened), the screen says why. Fix the script and pick it again.

**Script folder on the SD card:**

```
/ext/apps_data/controller_ducky_ble/scripts/
```

The folder is created automatically the first time you open the script list. Example scripts are included in the `scripts/` folder next to the app source; copy them to the SD card folder above.

---

## Ducky scripting language

One command per line. Commands and button names are case-insensitive. Delays and hold times are in milliseconds. Unknown button names are ignored.

### Commands

| Command | Description |
|---|---|
| `CONTROLLER <name>` | Header declaring the controller layout the script is written for (see below) |
| `REM <text>` | Comment |
| `DELAY <ms>` | Wait before the next command |
| `PRESS <button> [button ...]` | Tap one or more buttons together (held about 105 ms) |
| `HOLD <button> [button ...] <ms>` | Hold one or more buttons for the given time, then release them |
| `PUSH <button> [button ...]` | Press and keep held, with no wait |
| `RELEASE <button> [button ...]` | Release held buttons |
| `RELEASE ALL` | Release everything the script is holding |
| `REPEAT <n>` | Run the previous command `n` more times (up to 10000) |
| `REPEAT START [n]` | Begin a loop: run the block `n` times, or forever if `n` is left out (until you press Back) |
| `REPEAT END` | End the innermost open loop |

`PRESS` and `HOLD` take several buttons for chords (`PRESS LB RB`). Use `PUSH` and `RELEASE` when you need to hold one button while doing something else, such as holding LT while tapping A.

### Sticks

The sticks are controlled with direction names, which act like buttons. Opposite directions cancel out, and two directions at once make a diagonal.

| Left stick | Right stick |
|---|---|
| `LS_UP` `LS_DOWN` `LS_LEFT` `LS_RIGHT` | `RS_UP` `RS_DOWN` `RS_LEFT` `RS_RIGHT` |

```
HOLD LS_UP 2000        REM walk forward for 2 seconds
PRESS RS_LEFT          REM flick the camera
PUSH LS_UP LS_RIGHT    REM hold up-right until released
```

### Button names

| Control | Xbox names |
|---|---|
| Face buttons | `A` `B` `X` `Y` |
| D-Pad | `UP` `DOWN` `LEFT` `RIGHT` |
| Shoulders | `LB` `RB` |
| Triggers | `LT` `RT` |
| Stick clicks | `LS` `RS` |
| System | `MENU` `VIEW` `XBOX` `SHARE` |
| Left stick | `LS_UP` `LS_DOWN` `LS_LEFT` `LS_RIGHT` |
| Right stick | `RS_UP` `RS_DOWN` `RS_LEFT` `RS_RIGHT` |

### The CONTROLLER header

Put `CONTROLLER XBOX` before any other command (comments and blank lines may come first). `XINPUT` is also accepted. A script with a different or unknown controller name won't run; the screen asks for `CONTROLLER XBOX`. Scripts without a header run in Xbox mode.

### Loops

`REPEAT START` and `REPEAT END` must pair up, and loops can be nested up to 8 deep. A script with an unpaired `START` or `END`, or loops nested too deeply, won't run: the screen shows the line with the problem.

### Example scripts

**Mash A forever (Back to stop)**

```
CONTROLLER XBOX
REM mash A forever
REPEAT START
PRESS A
DELAY 200
REPEAT END
```

**Nested loops: press A once, then B five times, three times over**

```
CONTROLLER XBOX
REPEAT START 3
PRESS A
REPEAT START 5
PRESS B
DELAY 100
REPEAT END
REPEAT END
```

**Hold a button while tapping another**

```
CONTROLLER XBOX
PUSH LT
PRESS A
DELAY 300
PRESS A
RELEASE LT
```

**Xbox: sprint forward and jump**

```
CONTROLLER XBOX
PUSH LS
HOLD LS_UP 2000
PRESS A
RELEASE ALL
```

**Xbox: open the menu and pick the third item**

```
CONTROLLER XBOX
PRESS MENU
DELAY 500
PRESS DOWN
REPEAT 1
PRESS A
```

---

## Building the app

### 1. Install ufbt

You need Python3 with `pip`. Install the Flipper build tool:

```
python -m pip install --upgrade ufbt
```

### 2. Compile

From the project folder (the one containing `application.fam`):

```
ufbt
```

The first run downloads the Flipper SDK automatically. The compiled app is written to:

```
dist/controller_ducky_ble.fap
```

To build and run it on a connected Flipper in one step, use `ufbt launch`.

> The app id must stay `controller_ducky_ble`: the scripts folder and the generated icon header (`controller_ducky_ble_icons.h`, built from `images/icon.png`) are named after it.

---

## Installing on your Flipper

1. Copy `dist/controller_ducky_ble.fap` to the `apps/Bluetooth` folder on the SD card (`ufbt launch` and `ufbt install` do this for you).
2. Copy your scripts to `/ext/apps_data/controller_ducky_ble/scripts/`.
3. Open **Controller Ducky BLE** from the Flipper's **Apps** menu.

---

## Credits

This project is a Bluetooth LE fork of **Controller Ducky** by **Eric Holub**:

- Original project: https://github.com/eric-m-holub/controller-ducky
- Original author: Eric Holub (`eric-m-holub`)
- Original license: Apache License 2.0 — the original `LICENSE` file and copyright notice are retained unchanged in this repository
- Fork maintained by Alonso Rafael (`alosrafas`): https://github.com/alosrafas/controller-ducky-ble

Changes in this fork:

- Replaced USB HID/XInput transport with Bluetooth LE HOGP (using the same Bluetooth Remote-style BLE lifecycle)
- Added real Xbox Wireless Controller (Xbox Series X|S Bluetooth) emulation, including Microsoft PnP identity and Xbox HID report descriptor
- Removed PS5/DualSense and Switch Pro controller options and converted scripts to Xbox button names
- Added Xbox right-stick test script and updated documentation

Xbox Bluetooth HID report descriptor and protocol details are based on the Xbox Wireless Controller work in:

- ESP32-BLE-Gamepad by lemmingDev: https://github.com/lemmingDev/ESP32-BLE-Gamepad (MIT)
- ESP32-BLE-CompositeHID by Mystfit: https://github.com/Mystfit/ESP32-BLE-CompositeHID (MIT)

BLE profile lifecycle and link-readiness handling drew on the Flipper Zero **BLE Page Turner** app by guidovicino and zuyan9 (MIT).

See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for third-party license notices.

---

## License
This project is licensed under the standard Apache license. See included [License](LICENSE).

## Disclaimer

This project is unofficial and is not affiliated with or endorsed by Nintendo, Sony, Microsoft or Flipper Devices. Use it with hardware you own. Using automation or macros in online games may violate their terms of service; you are responsible for how you use it.
