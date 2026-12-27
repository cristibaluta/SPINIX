# SpinRX

Handlebar display for SpinTX: ESP32-C3 + 1.54" 200x200 e-paper (SSD1681).

## How it gets the values
SpinTX broadcasts its live values once per second in a BLE 5 extended advertisement
(no connection, no pairing). SpinRX only listens. The format is in
[../shared/spinix_broadcast.h](../shared/spinix_broadcast.h), shared by both projects.
The phone app keeps working: SpinTX still advertises to it separately.

- **Binding**: SpinRX follows one SpinTX. The first time, hold SpinRX right next to
  SpinTX (signal stronger than -65 dBm) until the status changes from `SEARCHING`.
  The SpinTX address is saved and survives restarts.
- **Re-bind**: hold the button 2 s; SpinRX forgets the SpinTX and searches again.
- **NO SIGNAL**: nothing heard for 5 s. Live values show `--`; distance, ascent
  and descent keep the last value.
- The broadcast can be read by anyone nearby. It holds no position.

## Screens
Short press on the button switches layout (with a full refresh).

| Ride | Sensors |
|---|---|
| clock, status | clock, status |
| speed (big) | temperature, humidity |
| distance, cadence | pressure, altitude |
| ascent, descent | GPS speed, heart rate |

The display updates at most once per second with a partial refresh, and does a full
refresh every 100 updates to clear the ghosting.

Time zone: `idf.py menuconfig` → SpinRX (default Romania).

## Layout
Same architecture as SpinTX, ESP32-C3 only:
- `core/` portable app (tasks: receiver, display with LVGL, buttons)
- `hal/` the interfaces core uses (`hal_ble_scan.h`, `hal_display.h`, ...)
- `platform/esp_idf/` ESP-IDF implementation (NimBLE scan, own SSD1681 driver)
- `targets/esp32c3/` the ESP-IDF project

## Build and flash
```
source ~/.espressif/tools/activate_idf_v6.0.sh
cd targets/esp32c3
idf.py build
idf.py flash monitor
```
