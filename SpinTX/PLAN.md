# Plan: Portable core + HAL for ESP32-C3 and nRF52840 (Seeed XIAO nRF52840)

Status: Phase 0 steps 1, 1b, 2 done; Phase 1 done (steps 4-10; step 3 baseline deferred, no ESP board); Phase 3 steps 14-15 built (not run on hardware). Next: Phase 3 step 16 on the XIAO (only board available), or Phase 2 (BLE). Tick steps as they complete.
Background on Zephyr / nRF Connect SDK: [docs/zephyr-vs-ios.md](docs/zephyr-vs-ios.md).

## Order (updated)
No ESP32-C3 board and no sensors are available right now, only a XIAO nRF52840. So: step 4 (HAL headers) -> Phase 3 bring-up (steps 14-16) against the HAL -> back to Phase 1 ESP refactor (steps 5-10) when the ESP board is back. Step 3 (ESP baseline) is deferred; until then the reference is the code as of Phase 0 step 2.

## Decisions
- First-party SDK per MCU: ESP-IDF for ESP32-C3, nRF Connect SDK (Zephyr) for nRF52840. No third-party code or workarounds on the nRF side.
- Shared portable core + thin HAL. Each target is its own build that compiles core + its platform folder.
- BLE: `ble_transport` interface; ESP wraps rc_ble (NimBLE), nRF uses Zephyr GATT.
- Sensors: domain interface `sensors.h`; ESP uses esp-idf-lib, nRF uses Zephyr sensor API.
- Current deliverable: Phases 0-2 (ESP only). nRF build is Phase 3.
- nRF hardware: Seeed XIAO nRF52840. Community board (not Nordic DK), ships with a UF2 bootloader; the standard flow is flashing/debugging over SWD with a J-Link-compatible probe.
  - Development: XIAO nRF52840 (plain). Final product: XIAO nRF52840 Sense, whose IMU is meant to wake the device from deep sleep. Both are variants of the same Zephyr board, so the app stays the same and only the board target changes.
  - Flashing: USB only, through the UF2 bootloader (`west flash` with the uf2 runner, or copy `zephyr.uf2` to the drive). No SWD probe, so no on-chip debugger; logs go over USB CDC ACM.
  - SDK: nRF Connect SDK v3.4.3 (LTS) in `~/ncs`.
- Sensors may be absent (none connected during development): every sensor is probed at startup, a missing one logs a warning and is skipped, and the app keeps running. I2C sensors: probe on init (`sensors_init()` returns a mask of the ones found). GPS: warn if no NMEA line arrives within a timeout. Hall sensors and the presence sensor are plain GPIO inputs and can't be detected.

## Findings (current code)

### Bugs to fix before refactoring (Phase 0)
- `data_init()` is never called in `main.c` -> `s_mutex` is NULL -> first `xSemaphoreTake` asserts.
- `bike_data_t.speed` has two writers with different units: GPS (m/s, float) and hall (km/h through `data_set_speed(uint8_t)`, truncated).
- `hall.c`: `int64_t interval_us` written in ISR, read in task -> torn read on 32-bit RISC-V. After the first pulse `interval_us == 0` -> divide by zero in `task_speed_cadence`. `gpio_install_isr_service` is called once per sensor.
- `pins.h`: `PIN_HALL_WHEEL` = `PIN_HALL_CRANK` = `PIN_SPI_BUSY` = 0.
- All tasks use `configMINIMAL_STACK_SIZE` while logging floats -> likely stack overflow; measure with `uxTaskGetStackHighWaterMark`.
- `task_gps`: `ESP_ERROR_CHECK` on DPS310 init reboots the device if the sensor is missing; `TIME_ZONE (+8)` left over from the example.
- `settings_get_wheel_diameter()` opens NVS on every call (no RAM cache); settings callbacks run in the BLE host context.
- `task_storage` not started, `storage_init` commented out. `timestamp` and `heart_rate` never set.
- `data.h` uses `uint8_t` without `<stdint.h>`.
- Found during step 2 (fixed):
  - `nmea_parser.c`: no `CONFIG_NMEA_STATEMENT_*` defined -> no sentence was decoded and every line posted an empty `GPS_UPDATE` (lat/lon always 0). GGA + RMC now enabled; fixes without `valid` are ignored.
  - `nmea_parser.c`: `item_str[16]` and the line buffer had no bounds check (overflow on a long/garbage line).
  - `PIN_LED` and `PIN_LED_RGB` are both GPIO 8: `task_buttons` drove it as a plain output while `task_rgb_led` drives the WS2812 through RMT. Button task no longer touches it.
  - `configure_button()` was never called.
  - `aht20.h` used `AHT_TYPE_AHT1x` for an AHT20 (different init command).
  - `storage.c`: `ESP_ERROR_CHECK`s rebooted the device; `flash_size` could be used uninitialized.
- Still open after step 2:
  - Hall sensors have no pins (`-1`, disabled). GPIO 0-10, 20, 21 are all assigned; free pins must be chosen when wiring.
  - External flash: SPI2 bus never initialized (`spi_bus_initialize`) and no MISO pin in `pins.h` -> `task_storage` logs an error and exits.
  - Unused `configure_buttons()` (3 buttons) uses GPIO 2/3/4, which clash with flash CS / SPI DC / SPI CLK.
  - `settings` NVS-per-call, `timestamp` / `heart_rate` never set (unchanged).

### Portability
- ESP-specific APIs used in ~15 files: FreeRTOS, esp_log, esp_timer, driver/gpio + IRAM_ATTR (hall, buttons, ld2410c), NVS (settings), esp_flash + littlefs (storage), uart + esp_event (nmea_parser), i2cdev + aht/dps310 (aht20.c, task_gps.c), led_strip (task_rgb_led).
- nmea_parser.c: decode logic portable; UART/event loop/task ESP-bound.
- rc_ble lives OUTSIDE repo: `/Users/cristianbaluta/Documents/Embedded/ESP/components/rc_ble` (EXTRA_COMPONENT_DIRS `../../ESP/components`). One 128-bit service + one chr (R/W/Notify/Indicate), line-based protocol, 253B chunks.
  - `send_gps_data` sends hardcoded demo rows.
  - Command cb has no length; fixed 253B rx buffer -> stale bytes leak into commands.
  - `task_ble` polls `g_transfer_req` every 300ms (race).
- Barometer polled inside `task_gps`.

## Rules for portable code (`core/`)
- Includes only `hal/*.h` and the C standard library (enforced by the grep check in Verification).
- No `#ifdef ESP_PLATFORM` / `__ZEPHYR__` in core. Target differences go through the HAL or capability flags (`APP_HAS_STORAGE`, `APP_HAS_RGB_LED`) set by each target's CMake.
- Static allocation: task stacks and queues sized at compile time (maps to `xTaskCreateStatic` and `K_THREAD_STACK_DEFINE`). No `malloc` after init.
- Units in names (`speed_kmh`, `pressure_hpa`, `temp_c`); fixed-width types.
- Every `bike_data_t` field has exactly one writer task.
- Sensor/driver failures return an error code; never abort the device.

## Target layout
```
SpinTX/
  core/              portable app logic + tasks, core/sources.cmake
  hal/               HAL headers only
  platform/
    esp_idf/         ESP implementations + board_pins.c
    zephyr/          Zephyr implementations (Phase 3)
  targets/
    esp32c3/         ESP-IDF project: CMakeLists.txt, main/, sdkconfig.defaults, idf_component.yml
    nrf52840/        NCS app: CMakeLists.txt, prj.conf, boards/<board>.overlay (Phase 3)
  docs/
```
- Each target's CMake includes `core/sources.cmake` (source list + include dirs) and its platform folder.
- Symmetric `targets/` layout: neither build sees the other's files, and the repo root stays SDK-neutral. `build/` is regenerated after the move.
- Entry point: target calls `platform_init()` then core `app_start()` (ESP: from `app_main`, Zephyr: from `main`).

## HAL interfaces

| Header | Purpose | ESP implementation | Zephyr implementation (Phase 3) |
|---|---|---|---|
| `hal_os.h` | static task create (name, fn, stack, priority enum), `sleep_ms`, mutex, queue with ISR-safe send, `now_us()`, critical section for ISR-shared data | FreeRTOS static API + `esp_timer` | `k_thread_create` + `K_THREAD_STACK_DEFINE`, `k_mutex`, `k_msgq`, `k_uptime_*` / cycle counter |
| `hal_log.h` | `APP_LOG_MODULE(name)` + `APP_LOGI/W/E` (prefixed to avoid clashes) | `ESP_LOGx` with static TAG | `LOG_MODULE_REGISTER` + `LOG_INF/WRN/ERR` |
| `hal_gpio.h` | logical pin enum (wheel, crank, button, presence); config/read/write; edge IRQ callback; `HAL_ISR_ATTR` | `driver/gpio`, `IRAM_ATTR`, ISR service installed once in `platform_init` | `gpio_dt_spec` from devicetree aliases, `gpio_callback` |
| `hal_uart.h` | GPS byte stream, blocking read with timeout (no polling) | UART driver | interrupt/async UART API + ring buffer |
| `hal_kv.h` | `load(key,buf,len)` / `save(key,buf,len)` of a versioned blob; core keeps settings cached in RAM | NVS blob | settings subsystem (`settings_save_one`, `settings_load_subtree_direct`) |
| `hal_fs.h` | `init`/`open_append`/`write`/`close`/`info` (no `FILE*` in core) | `esp_littlefs` + stdio (current `storage.c`) | fs API + LittleFS (XIAO has 2 MB QSPI flash) |
| `hal_led.h` | `set_rgb(r,g,b)` | `led_strip` RMT | `led_strip` API or GPIO/PWM for the XIAO onboard RGB LED |
| `ble_transport.h` | `init(name)`, `set_rx_cb(data,len,conn)`, `indicate(conn,buf,len)`, `max_payload(conn)`, connect/disconnect callbacks | `rc_ble` wrapper | GATT service via `BT_GATT_SERVICE_DEFINE`, `bt_gatt_indicate` |
| `sensors.h` | `env_read(&temp_c,&hum_pct)`, `baro_read(&pressure_hpa)`, return error codes | esp-idf-lib `aht` + `dps310`; `i2cdev_init` in `platform_init` | sensor API (`sensor_sample_fetch` / `sensor_channel_get`) with devicetree nodes |

Pin numbers: ESP in `platform/esp_idf/board_pins.c`; Zephyr in devicetree aliases in `targets/nrf52840/boards/<board>.overlay`.

## Steps

### Phase 0: baseline (ESP, before any refactor)
- [x] 1. Move the ESP-IDF project into `targets/esp32c3/`, sources into `core/` and `platform/esp_idf/` (with `sources.cmake` in each); fix the `EXTRA_COMPONENT_DIRS` path to rc_ble; `idf.py build` passes. Note: files in `core/` still contain ESP code until Phase 1.
- [x] 1b. Generate `targets/esp32c3/sdkconfig.defaults` (`idf.py save-defconfig`) and decide whether `sdkconfig` stays tracked. (Defaults: target esp32c3, BT + NimBLE; a config regenerated from them is identical to the old `sdkconfig`. `sdkconfig` / `sdkconfig.old` are now untracked via `targets/esp32c3/.gitignore`.)
- [x] 2. Fix the bugs listed in Findings: call `data_init()`; split speed into `gps_speed_kmh` / `wheel_speed_kmh` (float); hall ISR safety + zero-interval guard; resolve pin conflicts; size task stacks; don't abort on missing sensor; start the storage task. (Stacks: 4096 B, BLE 8192 B; GPIO ISR service installed once in `app_main`. See "Still open after step 2".)
- [ ] 3. Flash and record a baseline: each sensor's values in logs, BLE command round-trip. This is the reference for "no behavior change" in later phases. (Deferred: no ESP board right now.)

### Phase 1: scaffolding + ESP refactor onto HAL, no behavior change (depends on Phase 0)
- [x] 4. Create `hal/`; add HAL headers (`core/`, `platform/esp_idf/`, `sources.cmake` already exist from step 1). Done: `hal_types.h` (negative `HAL_ERR_*` codes), `hal_os.h`, `hal_log.h`, `hal_gpio.h` (logical pins, active-level semantics), `hal_uart.h`, `hal_kv.h`, `hal_fs.h` (int handles), `hal_led.h`, `sensors.h` (probe mask), `ble_transport.h`, `platform.h`. Types and macros that need SDK types (task/mutex/queue storage, `HAL_TASK_DEFINE`, `HAL_ISR_ATTR`, `APP_LOG*`) come from `platform/<sdk>/hal_port.h`, which each platform provides.
- [x] 5. Implement `hal_os`, `hal_log`, `hal_gpio`, `hal_uart` in `platform/esp_idf`; add `platform_init()` (GPIO ISR service, `i2cdev_init`, NVS init).
  - Done: `hal_port.h` (FreeRTOS static task/mutex/queue, `HAL_ISR_ATTR` = `IRAM_ATTR`, `APP_LOG*` -> `ESP_LOG*`), `hal_os.c` (LOW/NORMAL/HIGH = 4/5/6, one `portMUX` spinlock for critical sections), `hal_gpio.c` + `board_pins.c/.h` (pin, pull, polarity per logical pin), `hal_uart.c` (GPS on UART1, not used until step 7), `platform.c` (chip info log, GPIO ISR service, `i2cdev_init`). Pulled forward because step 6 needs them: `hal_kv.c` (NVS blobs; NVS init lives in `hal_kv_init`, not `platform_init`), `hal_led.c` (WS2812 via `led_strip`), `hal_fs.c` (old `storage.c`; LittleFS on the external SPI flash, VFS file descriptors as handles). `storage.c/.h` removed.
- [x] 6. Replace SDK calls with HAL in `core/`: `data.c`, `settings.c` (RAM cache + `hal_kv`), `sensors/hall.c`, `sensors/ld2410c.c`, `tasks/task_buttons.c`, `tasks/task_speed_cadence.c`, `tasks/task_rgb_led.c`, `tasks/task_storage.c`.
  - Done; all are in `CORE_PORTABLE_SRCS` and also compile in the nRF build. Removed dead code that couldn't be ported: `configure_buttons()` / `button_task()` (3 buttons on clashing pins), `configure_led()` (drove the WS2812 pin as a GPIO). `M_PI` (not standard C) replaced by a constant.
  - Behavior changes: settings are one versioned blob under key `settings`; a wheel diameter saved by the old firmware (u32 key `wheel_diam`) is ignored once and the default is used. Log tags are now lowercase module names (`hall`, `settings`, ...).
- [x] 7. Split `nmea_parser`: pure decoder (bytes in -> `gps_fix_t` out); UART read loop moves to `task_gps` via `hal_uart`; drop `esp_event`.
  - Done: `core/sensors/nmea.c/.h` (new, ~150 lines, replaces the Espressif example `nmea_parser.c/.h`): `nmea_decoder_feed(dec, byte, &fix)` returns `NMEA_FIX` once GGA + RMC of a fix are in; checks the `*HH` checksum; accepts any talker (`GP`, `GN`, ...); no heap, no task, no event loop. GSA/GSV are ignored (the old code parsed them but nothing used them). Checked on the host with the reference GGA/RMC sentences.
  - `task_gps`: `hal_uart_open(HAL_UART_GPS, 9600)` + read loop. Warns `no NMEA data for 5 s: GPS missing or not wired` (once per outage) and logs `GPS detected` when data arrives.
  - Behavior changes: altitude is now GGA altitude above mean sea level (old code added the geoid separation, i.e. height above the ellipsoid). ESP GPS UART is receive-only: the old `nmea_parser` never routed TX; the HAL port briefly did, onto GPIO 21 = UART0 console TX, which is now reverted.
- [x] 8. (parallel with 5-7) Turn `platform/esp_idf/sensors/aht20.c` + the DPS310 code from `core/tasks/task_gps.c` into `platform/esp_idf/sensors_*.c` behind `sensors.h`; baro moves from `task_gps` to `task_weather` (rename to environment).
  - Done as one file, `platform/esp_idf/sensors.c` (AHT20 @0x38 + DPS310 @0x76 via esp-idf-lib). `sensors_init()` probes both and warns per missing sensor; reads return `HAL_ERR_NODEV` for absent ones. `platform/esp_idf/sensors/` removed. Kept the name `task_weather`.
  - Behavior changes: pressure was pascals logged as "hPa"; `sensors_baro_read` now returns hPa (same as the Zephyr port). `task_weather` reads temperature, humidity and pressure every 1 s (temperature was every 500 ms, pressure every 1 s in `task_gps`) and exits if neither sensor is present.
- [x] 9. (after 5-8) `targets/esp32c3/main/main.c` becomes `app_main` calling `platform_init()` then `app_start()` (core: `settings_init` + create tasks with `hal_task_start`); remaining `pins.h` users move to `board_pins.c`. (`storage.c` -> `hal_fs` already done in step 5; `main.c` already calls `platform_init()`.)
  - Done: `core/app.c/.h` (`data_init`, `settings_init`, 7 static tasks via `HAL_TASK_DEFINE` + `hal_task_start`, same stacks/priorities as before). `main.c` is `platform_init(); app_start();`; the commented-out I2C scan stub and the unused `*_TAG` macros in task headers are gone.
  - `pins.h` stays as the ESP board's raw pin list, included only inside `platform/esp_idf/` (`board_pins.c`, `hal_led.c`, `hal_fs.c`, `sensors.c`). Nothing in `core/` uses it.
- [x] 10. Update `core/sources.cmake` / `platform/esp_idf/sources.cmake` for new files; keep `idf_component.yml` deps. (Kept up to date in steps 5-6.)
  - `CORE_PORTABLE_SRCS` now has every core file except `app.c` (starts `task_ble`) and `task_ble.c` (rc_ble), which stay in `CORE_SRCS` until Phase 2. The nRF build compiles `nmea.c`, `task_gps.c` and `task_weather.c` with no warnings.

### Phase 2: BLE split (depends on Phase 1)
- [ ] 11. `core/ble_protocol.c`: command parsing (from `on_ble_command`) + chunking (from `send_gps_data`) using real `bike_data` snapshot / track CSV; chunk size from `max_payload()` (negotiated MTU), not a fixed 253 B.
- [ ] 12. BLE rx cb copies `(data,len)` into a `hal_os` queue; `task_ble` consumes it (removes `g_transfer_req` polling, keeps settings writes out of the BT host context).
- [ ] 13. `platform/esp_idf/ble_transport_nimble.c` wrapping `rc_ble`. Small `rc_ble` changes (external repo): add raw `rc_ble_indicate(conn,buf,len)`; pass length in command cb; drop hardcoded demo data.

### Phase 3: nRF52840 bring-up (later)
- [x] 14. Install nRF Connect SDK + toolchain via nRF Connect for VS Code; confirm the XIAO board target name for that NCS version.
  - NCS v3.4.3 in `~/ncs`, toolchain in `/opt/nordic/ncs/toolchains`. Targets: `xiao_ble/nrf52840`, `xiao_ble/nrf52840/sense`.
- [ ] 15. Create `targets/nrf52840/` (CMakeLists.txt, prj.conf, overlay with aliases for logical pins, I2C sensors, GPS UART). First build with only `hal_os` + `hal_log`: boot, log, blink.
  - Builds with no warnings (FLASH 73 KB, RAM 18 KB); not yet run on hardware. Manual build steps in README. Files: `targets/nrf52840/` (CMakeLists builds `CORE_PORTABLE_SRCS` only, `prj.conf`, `boards/xiao_ble.overlay` with AHT20 @0x38 + DPS310 @0x76 on `xiao_i2c`, aliases `env-sensor`/`baro-sensor`), `platform/zephyr/{platform.c, hal_led.c, sensors.c, sources.cmake}`. Bring-up `main.c`: probe sensors (warn if missing), blink green, log readings.
- [ ] 16. Add `hal_gpio`, `hal_uart`, `sensors.h` (check in-tree drivers for AHT20 / DPS310 in that NCS version), `hal_kv` (settings), `hal_fs` (LittleFS on QSPI flash).
- [ ] 17. `ble_transport` with Zephyr GATT: same 128-bit UUIDs; raise ATT MTU (`CONFIG_BT_L2CAP_TX_MTU`, `CONFIG_BT_BUF_ACL_RX_SIZE`); `CONFIG_CBPRINTF_FP_SUPPORT` for float logs.
- [ ] 18. Flash over SWD; compare against the Phase 0 baseline.

## Relevant files
- ESP target: `targets/esp32c3/CMakeLists.txt`, `targets/esp32c3/main/CMakeLists.txt`, `targets/esp32c3/main/main.c`
- Shared: `core/sources.cmake`, `core/tasks/task_ble.c`, `platform/esp_idf/sources.cmake`, `platform/esp_idf/pins.h`
- rc_ble (outside repo): `../ESP/components/rc_ble/src/gatt_svr.c` and `rc_ble.c`
- Build (ESP): `source ~/.espressif/tools/activate_idf_v6.0.sh && cd targets/esp32c3 && idf.py build`

## Verification
1. After every step: `idf.py build` for esp32c3 passes (from Phase 3 also `west build` for nRF52840).
2. Grep check: `core/` and `hal/` contain no `esp_`, `freertos/`, `driver/`, `nvs`, `zephyr/` includes (can become a CI step).
3. Hardware: compare against the Phase 0 baseline (tasks start, hall pulses -> speed, AHT20/DPS310 values, BLE round-trip with same UUIDs).
4. Optional host unit tests with a fake HAL: NMEA decoder, speed/cadence math, BLE chunking.

## Scope
- Included: Phase 0 bug fixes, ESP refactor onto HAL, BLE transport split, folder + CMake layout. Phase 3 outlined only.
- Excluded for now: e-ink (`ssd1681`), magnetometer (`qmc5883l`), heart rate, firmware updates (MCUboot / ESP OTA).
- Later (final hardware): deep sleep on the XIAO nRF52840 Sense, woken by the IMU (motion interrupt on a GPIO, nRF52840 System OFF).

## Open questions
1. `rc_ble`: keep external + patch (recommended if shared with other projects) vs copy into `platform/esp_idf/`.
2. ~~Baro in `task_weather` vs `task_gps`~~ Decided: `task_weather` (step 8).
3. ~~nRF dev hardware~~ Decided: XIAO nRF52840 directly, flashed over USB (UF2). An SWD probe can be added later for debugging.
