# SpinTX


## Layout
- `core/` app logic and tasks (shared by all MCUs), `platform/<sdk>/` SDK-specific code, `targets/<mcu>/` one buildable project per MCU.

## Hardware
Main board: Seeed XIAO nRF52840 Sense Plus. The ESP32-C3 build is for bench tests and
lacks a few features (see below). Every part is optional: a missing one is reported at
boot and skipped. All parts run on 3.3 V. Wiring diagrams: [docs/schematic.md](docs/schematic.md);
KiCad 9 schematic: [hardware/spintx.kicad_pro](hardware/spintx.kicad_pro) ([PDF](hardware/spintx.pdf)).

### Parts
| Part | What for | Bus | Address / speed | If missing |
|---|---|---|---|---|
| XIAO nRF52840 Sense Plus | MCU, BLE, charger, IMU (wake on motion) | | | Sense without Plus: no D11, so no 3V3_SW switch; plain XIAO: no deep sleep |
| GEP-M10-DQ GPS (u-blox M10) | position, GPS speed, altitude, time | UART, both ways | 115200 baud from the factory; 9600 and 38400 also tried | no GPS values |
| - DPS310 (on the GPS module) | air pressure: ascent/descent | I2C | 0x76 | BMP280 used instead |
| - QMC5883L (on the GPS module) | heading (`D` field) | I2C | 0x0D | no heading |
| AHT20 + BMP280 board | temperature, humidity; pressure fallback | I2C | 0x38, 0x77 | no temperature/humidity |
| VL6180X ToF (TOF050C) | cadence: distance to the crank arm | I2C | 0x29 | crank hall sensor used |
| A3144 hall sensor + magnet on a spoke | speed, distance | GPIO, switches to GND | internal pull-up | no wheel speed |
| A3144 hall sensor + magnet on the crank | cadence, only without the VL6180X | GPIO, switches to GND | internal pull-up | no cadence |
| W25Q128FV | ride recording (LittleFS, 16 MB) | SPI | 8 MHz | XIAO's 2 MB QSPI flash used |
| BQ25570 + solar panel | battery charging from light | on the battery | | USB-C charging only |
| Push button | nothing yet (only logs a press) | GPIO, switches to GND | internal pull-up | |
| LD2410C presence radar | planned, not wired yet | GPIO (OUT pin) | | |

Heart rate has a field in the data but no sensor yet.

Notes:
- The A3144 is rated for 4.5-24 V. At 3.3 V most work, but not all, and each draws
  about 4 mA all the time. A 3 V part with the same pins (DRV5032, AH180, SI7201)
  is better. Either way it's powered from 3V3_SW so it's off in deep sleep.
- The GPS is set to 1 fix per second with NMEA GGA + RMC at boot (UBX messages,
  RAM only). These haven't been tested on the module yet; if they're rejected, it keeps
  its own settings (10 fixes per second), which also works.
- Heading is magnetic, not true north. It's only sent after the bike has turned
  enough to calibrate (about a full circle), and again after each boot. The GPS module
  must lie flat with its X axis pointing forward, or `HEADING_OFFSET_DEG` in
  [core/tasks/task_compass.c](core/tasks/task_compass.c) must be set. QMC5883P chips
  (ID at another register) aren't supported.
- DPS310 and BMP280 must have different addresses: 0x76 and 0x77 as set here. Check
  your boards' SDO pins.
- Deep sleep after 10 minutes without motion, wheel or crank turning, phone connection
  or USB. Moving the bike wakes it up (a restart; the ride continues in the same file).

### Seeed XIAO nRF52840 Sense Plus (current board)
Pins are set in [targets/nrf52840/boards/xiao_ble.overlay](targets/nrf52840/boards/xiao_ble.overlay).
Build: `west build -b xiao_ble/nrf52840/sense` in `targets/nrf52840`.

| XIAO pin | Connects to |
|---|---|
| D0 | wheel hall sensor OUT |
| D1 | crank hall sensor OUT |
| D2 | button (other side to GND) |
| D3 | W25Q128 /CS |
| D4 (SDA) | SDA of the GPS module, the AHT20+BMP280 board and the VL6180X |
| D5 (SCL) | SCL of the same |
| D6 (TX) | GPS RX |
| D7 (RX) | GPS TX |
| D8 (SCK) | W25Q128 CLK |
| D9 (MISO) | W25Q128 DO |
| D10 (MOSI) | W25Q128 DI |
| D11 (Plus pad) | gate of the 3V3_SW P-MOSFET |
| 3V3 | source of the 3V3_SW P-MOSFET |
| 3V3_SW | VCC of every external part |
| GND | GND of everything |
| BAT+/BAT- | battery, and the BQ25570 VBAT |

Free: D12, D13, D14/D15 (NFC pads), D17-D19. Don't use D16 (battery voltage).

On board: RGB LED (status), 2 MB QSPI flash, battery charger (BAT+/BAT- pads on the
back), LSM6DS3TR-C IMU. Battery level and charging state are sent to the phone over BLE;
the level is estimated from the voltage, so it's rough, especially while charging.
On USB with no battery connected the reading is meaningless.

### ESP32-C3
Expects the ESP32-C3-DevKitM-1 layout: WS2812 LED on GPIO 8, BOOT button on GPIO 9.
Pins are set in [platform/esp_idf/pins.h](platform/esp_idf/pins.h) and
[platform/esp_idf/board_pins.c](platform/esp_idf/board_pins.c).

| GPIO | Connects to |
|---|---|
| 5 | I2C SDA (same parts as on the XIAO) |
| 6 | I2C SCL |
| 20 | GPS TX (UART1 receive; GPIO 20 is also the UART0 console RX) |
| 9 | button (the board's BOOT button) |
| 8 | status LED (the board's WS2812) |
| 2 | external SPI flash CS |
| not set | wheel and crank hall sensors: pick free GPIOs and set `PIN_HALL_WHEEL` / `PIN_HALL_CRANK` |
| 3V3, GND | as on the XIAO |

Not finished on the ESP32-C3: no GPS TX (so the GPS keeps its own settings), no
BMP280 fallback, no deep sleep, and the external flash has no SPI bus pins yet, so
track recording is off (TODO in `platform/esp_idf/hal_fs.c`). Avoid GPIO 18/19 (USB).
`pins.h` still lists e-paper pins from when the display was on SpinTX: the display is
now on SpinRX.

## Getting started (ESP32-C3)
- install esp-idf v6
- source ~/.espressif/tools/activate_idf_v6.0.sh (activates idf.py command in this session)
- cd targets/esp32c3
- idf.py build flash monitor (all at once or 3 separated commands)

Exit the monitor with ctrl+]

Target (esp32c3) and BLE NimBLE come from `sdkconfig.defaults`; components are fetched from `main/idf_component.yml` on the first build. `sdkconfig` is generated and not tracked. After changing options in `idf.py menuconfig`, run `idf.py save-defconfig` and commit `sdkconfig.defaults`.

## Getting started (nRF52840, Seeed XIAO nRF52840)
- install nRF Connect SDK v3.4.3 + its toolchain into `~/ncs` (from nRF Connect for VS Code, or `nrfutil install sdk-manager` then `nrfutil sdk-manager install v3.4.3`)
- nrfutil sdk-manager toolchain launch --ncs-version v3.4.3 --shell (opens a shell with west, cmake and the compiler on PATH)
- export ZEPHYR_BASE=~/ncs/zephyr (the app lives outside the SDK folder, so west needs to be told where Zephyr is)
- cd targets/nrf52840
- west build -b xiao_ble/nrf52840 (add `-p` for a clean rebuild; use `xiao_ble/nrf52840/sense` for the Sense board)
- flash: double-tap reset on the board, it mounts as a USB drive; copy `build/nrf52840/zephyr/zephyr.uf2` onto it
- monitor: logs are on the board's USB serial port at 115200 (e.g. `screen /dev/tty.usbmodem* 115200`)

### Alternative: plain terminal (no VS Code, no nrfutil)
The toolchain installed above is self-contained; `west` only needs these variables (the same ones `nrfutil sdk-manager toolchain launch` sets, from the toolchain's `environment.json`). Add to `~/.zshrc`:
```sh
# nRF Connect SDK v3.4.3. Toolchain folder: ls /opt/nordic/ncs/toolchains
ncs_env() {
    local T=/opt/nordic/ncs/toolchains/fa36dcc52a
    export PATH="$T/bin:$T/opt/bin:$T/opt/zephyr-sdk/gnu/arm-zephyr-eabi/bin:$PATH"
    export ZEPHYR_TOOLCHAIN_VARIANT=zephyr/gnu
    export ZEPHYR_SDK_INSTALL_DIR=$T/opt/zephyr-sdk
    export ZEPHYR_BASE=~/ncs/zephyr
}
```
Then, in a new terminal (not one with the ESP-IDF environment active):
- ncs_env (once per terminal)
- cd targets/nrf52840
- west build -b xiao_ble/nrf52840 (later builds: just `west build`)
- flash: double-tap reset, then `cp build/nrf52840/zephyr/zephyr.uf2 /Volumes/XIAO*/`
- monitor: `screen /dev/tty.usbmodem* 115200` (quit: Ctrl-A, K, Y)

### Cleaning (any of the ways above)
- west build -p -b xiao_ble/nrf52840: delete the build and rebuild from scratch. Needed after changing `prj.conf`, the overlay, a `CMakeLists.txt` or the board (e.g. switching to `/sense`).
- west build -t pristine: delete the build without rebuilding.
- rm -rf build: same, by hand; the next `west build -b xiao_ble/nrf52840` recreates it.

Kconfig options are in `prj.conf`; sensors and other board wiring are in `boards/<board>.overlay`. `build/` is generated and not tracked. To try options, `west build -t menuconfig`, then copy the ones you keep into `prj.conf`.

XIAO wiring (from `boards/xiao_ble.overlay`; every part is optional):
- D0 wheel hall sensor, D1 crank hall sensor, D2 button: each switches to GND (internal pull-up)
- D4 SDA, D5 SCL: AHT20 (0x38) and DPS310 (0x76)
- D7: GPS TX (9600 baud)
- Track log: LittleFS on the onboard 2 MB QSPI flash. Settings: internal flash.
- BLE name `spn-t`, same service and commands as the ESP32-C3 build. Protocol: `core/ble_protocol.h`; track line format: `core/track_line.h`.
