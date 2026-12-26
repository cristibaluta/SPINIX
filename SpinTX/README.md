# SpinTX


## Layout
- `core/` app logic and tasks (shared by all MCUs), `platform/<sdk>/` SDK-specific code, `targets/<mcu>/` one buildable project per MCU. See [PLAN.md](PLAN.md).

## Getting started (ESP32-C3)
- install esp-idf v6
- source ~/.espressif/tools/activate_idf_v6.0.sh (activates idf.py command in this session)
- cd targets/esp32c3
- idf.py build flash monitor (all at once or 3 separated commands)

Target (esp32c3) and BLE NimBLE come from `sdkconfig.defaults`; components are fetched from `main/idf_component.yml` on the first build. `sdkconfig` is generated and not tracked. After changing options in `idf.py menuconfig`, run `idf.py save-defconfig` and commit `sdkconfig.defaults`.
