# SpinTX


## Layout
- `core/` app logic and tasks (shared by all MCUs), `platform/<sdk>/` SDK-specific code, `targets/<mcu>/` one buildable project per MCU. See [PLAN.md](PLAN.md).

## Getting started (ESP32-C3)
- install esp-idf v6
- source ~/.espressif/tools/activate_idf_v6.0.sh (activates idf.py command in this session)
- cd targets/esp32c3
- idf.py build flash monitor (all at once or 3 separated commands)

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
