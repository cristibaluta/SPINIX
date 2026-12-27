# Plan: Portable core + HAL for ESP32-C3 and nRF52840 (Seeed XIAO nRF52840)

Status: Phase 0 steps 1, 1b, 2 done; Phase 1 done (steps 4-10; step 3 baseline deferred, no ESP board); Phase 2 done (steps 11-13, rc_ble dropped); Phase 3 steps 14-17 done (both targets build the full app, nothing run on hardware yet); Phase 4 step 19 done (track line format + live BLE data). Next: step 18, flash the XIAO and test. Tick steps as they complete.
Background on Zephyr / nRF Connect SDK: [docs/zephyr-vs-ios.md](docs/zephyr-vs-ios.md).

## Order (updated)
No ESP32-C3 board and no sensors are available right now, only a XIAO nRF52840. So: step 4 (HAL headers) -> Phase 3 bring-up (steps 14-16) against the HAL -> back to Phase 1 ESP refactor (steps 5-10) when the ESP board is back. Step 3 (ESP baseline) is deferred; until then the reference is the code as of Phase 0 step 2.

## Decisions
- First-party SDK per MCU: ESP-IDF for ESP32-C3, nRF Connect SDK (Zephyr) for nRF52840. No third-party code or workarounds on the nRF side.
- Shared portable core + thin HAL. Each target is its own build that compiles core + its platform folder.
- BLE: `hal_ble.h` interface (named so because NimBLE already owns `ble_transport_*`); ESP uses NimBLE directly (rc_ble dropped), nRF uses Zephyr Bluetooth.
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
| `hal_ble.h` | `init(name, rx_cb, conn_cb)`, `subscribed(conn)`, `send(conn,buf,len)` (indication if the peer enabled indications, blocks until acked; otherwise notification), `max_payload(conn)` | NimBLE (`ble_gatts_indicate_custom` / `ble_gatts_notify_custom`) | GATT service via `BT_GATT_SERVICE_DEFINE`, `bt_gatt_indicate` / `bt_gatt_notify` |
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
Decided: no rc_ble. The ESP port talks to ESP-IDF's NimBLE directly (`platform/esp_idf/hal_ble.c`), so the external `../ESP/components` directory is no longer used. The BLE HAL is `hal/hal_ble.h` (renamed from `ble_transport.h`: NimBLE already defines `ble_transport_init`).
- [x] 11. `core/ble_protocol.c`: command parsing (from `on_ble_command`) + chunking (from `send_gps_data`) using real `bike_data` snapshot / track CSV; chunk size from `max_payload()` (negotiated MTU), not a fixed 253 B.
  - Done: `ble_protocol_parse(data, len)` -> `ble_cmd_t` (length-bounded; `SET_WHEEL:` checks the number fully parses and is in 0.3-1.5 m), `ble_protocol_whole_lines()`. Chunking lives in `task_ble.c` `send_track()`: reads `track.csv` and packs whole lines into each indication (up to `min(max_payload, 256)`), skips a line longer than that with a warning, then `END\n`. Host-tested (parser + chunking with short reads, long lines, missing file).
- [x] 12. BLE rx cb copies `(data,len)` into a `hal_os` queue; `task_ble` consumes it (removes `g_transfer_req` polling, keeps settings writes out of the BT host context).
  - Done: queue of 4 x 64 B commands; longer commands and a full queue are dropped with a warning. `task_ble` is portable and in `CORE_SRCS`; `CORE_PORTABLE_SRCS` is gone (every core file is portable).
- [x] 13. ESP BLE port (was: wrap rc_ble).
  - Done: `platform/esp_idf/hal_ble.c` on NimBLE: same service/characteristic UUIDs and properties; re-advertises after disconnect; indication completion via `BLE_GAP_EVENT_NOTIFY_TX` (`BLE_HS_EDONE`) on a static semaphore. NVS init moved from `hal_kv_init` to `platform_init` (shared with the BT stack). `rc_ble` removed from `main/CMakeLists.txt` and `EXTRA_COMPONENT_DIRS`.
  - Behavior changes (phone side): `GET_GPS` sends the recorded `track.csv` instead of demo rows (just `END` if nothing is recorded); chunks may be smaller than 253 B if the negotiated MTU is smaller; the device name moved from the advertising packet to the scan response (UUID + flags in the advertising packet); the unused descriptor `...1444` is gone; a read of the characteristic returns an empty value (was 253 zero bytes); indications are only sent once the phone has enabled them (CCCD), as BLE requires.
  - `task_storage` now calls `hal_fs_sync()` every 10 lines (new in `hal_fs.h`), so the track survives a power loss and the BLE transfer sees recent lines. `TRACK_FILE` moved to `task_storage.h`.

### Phase 3: nRF52840 bring-up (later)
- [x] 14. Install nRF Connect SDK + toolchain via nRF Connect for VS Code; confirm the XIAO board target name for that NCS version.
  - NCS v3.4.3 in `~/ncs`, toolchain in `/opt/nordic/ncs/toolchains`. Targets: `xiao_ble/nrf52840`, `xiao_ble/nrf52840/sense`.
- [x] 15. Create `targets/nrf52840/` (CMakeLists.txt, prj.conf, overlay with aliases for logical pins, I2C sensors, GPS UART). First build with only `hal_os` + `hal_log`: boot, log, blink.
  - Built with no warnings; not yet run on hardware. Manual build steps in README. Files: `targets/nrf52840/` (CMakeLists, `prj.conf`, `boards/xiao_ble.overlay`), `platform/zephyr/{platform.c, hal_os.c, hal_led.c, sensors.c, sources.cmake}`. The bring-up `main.c` was replaced in step 17 by `platform_init(); app_start();`.
- [x] 16. Add `hal_gpio`, `hal_uart`, `sensors.h` (check in-tree drivers for AHT20 / DPS310 in that NCS version), `hal_kv` (settings), `hal_fs` (LittleFS on QSPI flash).
  - Done (`platform/zephyr/`): `hal_gpio.c` (aliases `wheel-sensor`, `crank-sensor`, `sw0`, `presence-sensor` -> `gpio_dt_spec`; missing alias = `HAL_ERR_NODEV`), `hal_uart.c` (alias `gps-uart`; interrupt-driven RX into a 512 B ring buffer, reader sleeps on a semaphore), `hal_kv.c` (settings subsystem on NVS in the internal `storage_partition`, keys under `spintx/`), `hal_fs.c` (LittleFS on `lfs_partition` = the whole 2 MB QSPI flash, mounted at `/lfs`, formatted on first mount; 2 open files max). Sensors were done in step 15 (in-tree `aosong,aht20` and `infineon,dps310` drivers).
  - Overlay pins: D0 wheel, D1 crank, D2 button (all to GND, internal pull-up), D4/D5 I2C, D7 = UART RX <- GPS TX. Presence sensor not assigned yet (commented alias).
  - Core module `settings` renamed `app_settings` (files and API): Zephyr's settings subsystem already defines `settings_init` and the `settings` log module.
- [x] 17. `ble_transport` with Zephyr GATT: same 128-bit UUIDs; raise ATT MTU (`CONFIG_BT_L2CAP_TX_MTU`, `CONFIG_BT_BUF_ACL_RX_SIZE`); `CONFIG_CBPRINTF_FP_SUPPORT` for float logs.
  - Done: `platform/zephyr/hal_ble.c` (`BT_GATT_SERVICE_DEFINE`, advertising restarted from the connection `recycled` callback, `bt_gatt_indicate` waits for the params' `destroy`). ATT MTU 247 (payload 244). `targets/nrf52840/src/main.c` = `platform_init(); app_start();` and the target builds all of `CORE_SRCS`: FLASH 218 KB / 788 KB, RAM 77 KB / 256 KB.
- [ ] 18. Flash over USB (UF2, no SWD probe); compare against the Phase 0 baseline.

### Phase 4: recorded and live data
- [x] 19. Every sensor value is recorded and sent; G-code-like track lines; live BLE data every second.
  - Track line (`core/track_line.c/.h`, format documented there): one line per second, space-separated `<letter><value>` words, a value left out when unchanged at its written resolution, `<letter>-` when unavailable, `T` always written. Letters: T time (Unix s), X/Y lon/lat (5 decimals), Z altitude, V GPS speed, S wheel speed, C cadence, E temperature, H humidity, P pressure. First line after boot (and after a failed write) is full. Integer formatting of its own, no float `printf`.
    `T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2`
  - `task_storage` writes these to `track.txt` (was `track.csv`).
  - `bike_data_t`: units in every name, validity flags (`gps_valid`, `time_valid`, `env_valid`, `baro_valid`), `time_unix_s` from the GPS RMC date/time (also before a position fix), kept running on `hal_now_us()` between updates. `data_clear_gps/temperature/barometer` on lost fix, 5 s without NMEA, or a failed sensor read. Latitude/longitude are `double` end to end (a float loses ~1 m at 5 decimals). `nmea_fix_unix_time()`.
  - BLE: `hal_ble_indicate` replaced by `hal_ble_send` + `hal_ble_subscribed`. iOS CoreBluetooth `setNotifyValue(true)` enables notifications, not indications, so both ports now send the way the phone subscribed. NimBLE: notifications retry on mbuf exhaustion (10 ms, up to 3 s) to pace long transfers; Zephyr: `bt_gatt_notify` waits for an ATT buffer when called from a thread.
  - `task_ble`: while the phone is subscribed, one live track line per second (own encoder, first line full). `GET_GPS` now sends `BEGIN\n`, the file's lines, `END\n`; live lines pause during the transfer.
  - `GET_WHEEL` replies `WHEEL:<metres>\n` (4 decimals, integer-formatted); `SET_WHEEL` replies the same after storing, so the phone reads the wheel size from the device and keeps no copy.
  - Host-tested: encoder (skipping, `-`, negatives, rounding, overflow), Unix time, chunking with BEGIN/END.
- [x] 20. Startup sensor check on the status LED (`core/sensor_status.c`): temperature/humidity, pressure and GPS report found/failed (GPS: first NMEA line, or failed after 5 s without data; no result within 8 s counts as failed). The LED blinks red once per failed sensor, then stays green (all found), orange (some failed; red + green on the XIAO) or red (all failed). `SET_RED/GREEN/BLUE` over BLE still override it.

## Relevant files
- ESP target: `targets/esp32c3/CMakeLists.txt`, `targets/esp32c3/main/CMakeLists.txt`, `targets/esp32c3/main/main.c`
- Shared: `core/sources.cmake`, `core/tasks/task_ble.c`, `core/ble_protocol.c`, `hal/hal_ble.h`, `platform/esp_idf/sources.cmake`, `platform/esp_idf/pins.h`
- nRF target: `targets/nrf52840/prj.conf`, `targets/nrf52840/boards/xiao_ble.overlay`, `platform/zephyr/sources.cmake`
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
1. ~~`rc_ble`: keep external + patch vs copy into `platform/esp_idf/`~~ Decided: neither; NimBLE directly (Phase 2).
2. ~~Baro in `task_weather` vs `task_gps`~~ Decided: `task_weather` (step 8).
3. ~~nRF dev hardware~~ Decided: XIAO nRF52840 directly, flashed over USB (UF2). An SWD probe can be added later for debugging.
