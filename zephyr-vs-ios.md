# Zephyr / nRF Connect SDK explained via iOS development

**Zephyr** is the operating system that runs on the chip (like iOS on an iPhone).
**nRF Connect SDK (NCS)** is Nordic's package of Zephyr + Nordic libraries + tools (like the iOS SDK shipped with Xcode).

| iOS world | ESP-IDF (current) | nRF Connect SDK / Zephyr |
|---|---|---|
| iOS (the OS) | FreeRTOS | **Zephyr RTOS** |
| iOS SDK (Apple ships it) | ESP-IDF | **nRF Connect SDK** (Zephyr + Nordic libs + radio stack) |
| Xcode | VS Code + ESP-IDF extension | VS Code + nRF Connect extension |
| `xcodebuild` | `idf.py build` | `west build` |
| Swift Package Manager | Component manager (`idf_component.yml`) | `west.yml` manifest / Zephyr modules |
| Capabilities / `Info.plist` | `menuconfig` / `sdkconfig` | Kconfig / `prj.conf` (e.g. `CONFIG_BT=y`) |
| *(nothing, Apple hardware is fixed)* | `pins.h` `#define`s | **Devicetree** (`.dts` / `.overlay`): which pins, buses, sensors exist |
| Run on device | `idf.py flash` | `west flash` (via J-Link debugger) |
| LLDB debugger | OpenOCD + GDB | `west debug` (GDB + J-Link) |
| Simulator | QEMU (limited) | `native_sim` (runs the app on your Mac) |
| `os_log` / `print` | `ESP_LOGI` | `LOG_INF` |
| `Thread` / GCD queues | `xTaskCreate`, queues | `k_thread`, `k_work`, `k_msgq` |
| `UserDefaults` | NVS | Settings subsystem |
| `FileManager` | VFS + LittleFS component | File system API + LittleFS |
| CoreBluetooth (peripheral role) | NimBLE | Zephyr Bluetooth GATT API |
| CoreMotion / sensor frameworks | esp-idf-lib drivers (3rd party) | Zephyr sensor API (built-in drivers) |
| App Store / TestFlight updates | ESP OTA | MCUboot + firmware update over BLE |
| XCTest | Unity | Ztest + Twister |

## Key differences from iOS

1. **The OS is compiled into your app.** On iPhone, iOS is pre-installed and your app runs on top. On a microcontroller, Zephyr + your code are compiled together into one firmware file that you flash. ESP-IDF + FreeRTOS works the same way.
2. **You pick which OS features exist.** Kconfig is like enabling capabilities, but disabled features are not compiled in at all, which keeps the firmware small.
3. **You describe the hardware yourself.** Apple knows what is inside every iPhone. Zephyr runs on thousands of boards, so the devicetree says e.g. "there is an AHT20 at I2C address 0x38 on pins X/Y". Code then asks for "the temperature sensor", not "pin 5".
4. **Zephyr is not Nordic-only.** It is an open-source OS used by Nordic, ST, NXP, even Espressif. Each vendor ships its SDK on top of it; NCS is Nordic's.

"Writing a Zephyr app with the nRF Connect SDK" for nRF52840 is the equivalent of "writing an iOS app with Xcode + iOS SDK": the official, first-party way.
