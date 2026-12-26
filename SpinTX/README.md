# SpinTX


## Layout
- `core/` app logic and tasks (shared by all MCUs), `platform/<sdk>/` SDK-specific code, `targets/<mcu>/` one buildable project per MCU. See [PLAN.md](PLAN.md).

## Getting started (ESP32-C3)
- install esp-idf v6
- source ~/.espressif/tools/activate_idf_v6.0.sh (activates idf.py command in this session)
- cd targets/esp32c3
- idf.py set-target esp32c3 (without this, the compiler won't know your device is an esp32-c3)
- idf.py menuconfig (activate BLE nimble)
- idf.py add-dependency esp-idf-lib/aht (install 3rd party components, )
- idf.py build flash monitor (all at once or 3 separated commands)
