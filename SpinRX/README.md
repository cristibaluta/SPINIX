# SpinRX

Handlebar display for SpinTX: ESP32-C3 + 1.54" 200x200 e-paper (SSD1681).

## Hardware
| Part | What for | Bus |
|---|---|---|
| ESP32-C3 board (ESP32-C3-DevKitM-1 layout: BOOT button on GPIO 9) | everything: BLE, display, button | |
| 1.54" 200x200 black/white e-paper, SSD1681 controller (e.g. Waveshare / WeAct module) | the screen | SPI, write only, 1 MHz |
| Push button | layouts, hide notification, re-bind (see below) | GPIO, switches to GND, internal pull-up |

No sensors: all values come from SpinTX. Pins are set in
[platform/esp_idf/pins.h](platform/esp_idf/pins.h).

| GPIO | Connects to (e-paper pin name) |
|---|---|
| 2 | CLK (SCK) |
| 4 | DIN (MOSI / SDA) |
| 10 | CS |
| 3 | DC |
| 1 | RST |
| 0 | BUSY |
| 9 | button (the board's BOOT button) |
| 3V3 | VCC of the display |
| GND | GND of the display, other side of the button |
| 5, 6, 8 | reserved (I2C SDA, SCL, LED), not used yet |

GPIO 2, 8 and 9 are strapping pins read at reset: don't connect anything that pulls
them low at power-on. Avoid GPIO 18/19 (USB) and 20/21 (serial console).

## How it gets the values
SpinTX broadcasts its values in a normal BLE advertisement (no connection, no
pairing): the ride values (speed, cadence, distance, ...) are updated every second,
and every 30 s one second goes to the slowly changing ones (temperature, humidity,
pressure, SpinTX battery). So those, and the battery in the status bar, can take up
to 30 s to show. SpinRX only listens. The format is in
[../shared/spinix_broadcast.h](../shared/spinix_broadcast.h), shared by both projects.
The phone app keeps working: SpinTX still advertises to it separately.

- **Binding**: SpinRX follows one SpinTX. The first time, hold SpinRX right next to
  SpinTX (signal stronger than -65 dBm) until the status changes from `SEARCHING`.
  The SpinTX address is saved and survives restarts.
- **Re-bind**: hold the button 2 s; SpinRX forgets the SpinTX and searches again.
- **NO SIGNAL**: nothing heard for 5 s. Live values show `--`; distance, ascent
  and descent keep the last value.
- The broadcast can be read by anyone nearby. It holds no position.

## iPhone notifications
SpinRX shows the iPhone's notifications (calls, messages, ...) using Apple's
Notification Center Service (ANCS), built into iOS. SpinRX reads them straight from
the phone; the SPINIX app only keeps the phone connected, also in the background. The
phone can be connected to SpinTX and SpinRX at the same time.

- **Set up** (once): SPINIX app → Settings → SpinRX display → Set up SpinRX, with
  SpinRX close by. SpinRX shows a 6-digit code: type it on the phone, then allow
  SpinRX to show notifications. The pairing is kept on both sides.
- **Forget**: Forget SpinRX in the app, and remove `spn-r` under iOS Settings →
  Bluetooth. If SpinRX loses its pairing (e.g. flash erased), the app asks for the same.
- A new notification shows for 20 s (a call until it ends), with its category, title
  and message. A short press hides it. Notifications already on the phone when it
  connects are not shown.
- The fonts only have ASCII: accents are dropped (ș → s), emoji are left out.
- The status bar shows a bell while notifications are coming in.
- Each notification received is logged (category and id, not the text) on SpinRX's
  console, and in the app's debug log while the app is connected.
- iPhone only (ANCS is Apple's). Android would need its own app-side forwarding.

BLE details: SpinRX advertises as `spn-r`, connectable, with its service
`25AE1451-05D3-4C5B-8281-93D4E07420CF` and the ANCS solicitation; passkey pairing
with LE Secure Connections, bonds in NVS. See [hal/hal_ble.h](hal/hal_ble.h).

## Screens
Short press on the button switches layout (with a full refresh), or hides the
notification on screen.

| Ride | Sensors |
|---|---|
| clock, status | clock, status |
| speed (big) | temperature, humidity |
| distance, cadence | pressure, altitude |
| ascent, descent | GPS speed, heart rate |

The display updates at most once per second with a partial refresh, and does a full
refresh every 100 updates to clear the ghosting. The pairing code and notifications
show over the current layout.

Time zone: `idf.py menuconfig` → SpinRX (default Romania).

## Layout
ESP32-C3 only:
- `core/` portable app (tasks: receiver, phone, display with LVGL, buttons; `ancs.c`
  and `text.c` are tested on the computer: see `test/test_phone.c`)
- `hal/` the interfaces core uses (`hal_ble.h`, `hal_display.h`, ...)
- `platform/esp_idf/` ESP-IDF implementation (NimBLE scan + peripheral + ANCS client,
  own SSD1681 driver)
- `targets/esp32c3/` the ESP-IDF project

## Build and flash
```
source ~/.espressif/tools/activate_idf_v6.0.sh
cd targets/esp32c3
idf.py build
idf.py flash monitor
```

Exit the monitor with ctrl+]

Host test:
```
cd test
cc -std=c11 -Wall -Wextra -Wconversion -I../core test_phone.c ../core/ancs.c ../core/text.c -o /tmp/t_phone && /tmp/t_phone
```
