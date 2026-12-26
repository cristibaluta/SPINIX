#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "i2cdev.h"
#include "pins.h"
#include "data.h"
#include "settings.h"
#include "storage.h"

// Components


// Tasks
#include "task_ble.h"
#include "task_buttons.h"
#include "task_storage.h"
#include "task_rgb_led.h"
#include "task_weather.h"
#include "task_gps.h"
#include "task_speed_cadence.h"


#define I2C_PORT  0
#define I2C_FREQ 100000
#define DEBOUNCE_MS 1000

// Stack sizes in bytes. configMINIMAL_STACK_SIZE (1536) is too small for tasks
// that log floats. Tune with uxTaskGetStackHighWaterMark() (PLAN.md step 3).
#define STACK_DEFAULT   4096
#define STACK_BLE       8192

// i2c_master_bus_handle_t i2c_bus;
// i2c_master_dev_handle_t aht_handle;
// adc_oneshot_unit_handle_t soil_handle;

void i2c_master_init() {
	// i2c_master_bus_config_t i2c_mst_config = {
	//     .clk_source = I2C_CLK_SRC_DEFAULT,
	//     .i2c_port = I2C_PORT,
	//     .sda_io_num = PIN_I2C_SDA,
	//     .scl_io_num = PIN_I2C_SCL,
	//     .glitch_ignore_cnt = 7,
	//     .flags.enable_internal_pullup = true,
	// };
	// ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_mst_config, &i2c_bus));
}

void i2c_scan(int sda, int scl) {
	// i2c_master_bus_handle_t bus;
    // i2c_master_bus_config_t cfg = {
    //     .i2c_port = I2C_NUM_0,
    //     .sda_io_num = sda,
    //     .scl_io_num = scl,
    //     .clk_source = I2C_CLK_SRC_DEFAULT,
    // };
    // ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &bus));
    // printf("Scanning SDA=%d SCL=%d\n", sda, scl);
    // for (int addr = 1; addr < 127; addr++) {
    //     if (i2c_master_probe(bus, addr, 100) == ESP_OK) {
    //         printf("Found device with address: 0x%02X\n", addr);
    //     }
    // }
    // i2c_del_master_bus(bus);
}

void app_main(void)
{
    printf("-------- init app\n");
    data_init();  // must run before any task touches the shared data
    ESP_ERROR_CHECK(gpio_install_isr_service(0));  // once, shared by all GPIO interrupts
	ESP_ERROR_CHECK(i2cdev_init());

    // This is for testing purposes. Run it first so it can delete the master bus and left free to use later
	i2c_scan(PIN_I2C_SDA, PIN_I2C_SCL);

    settings_init();

    xTaskCreatePinnedToCore(task_gps, GPS_TAG, STACK_DEFAULT, NULL, 5, NULL, tskNO_AFFINITY);
    xTaskCreatePinnedToCore(task_weather, WEATHER_TAG, STACK_DEFAULT, NULL, 5, NULL, tskNO_AFFINITY);
    xTaskCreatePinnedToCore(task_buttons, BUTTONS_TAG, STACK_DEFAULT, NULL, 5, NULL, tskNO_AFFINITY);
    xTaskCreatePinnedToCore(task_ble, BLE_TAG, STACK_BLE, NULL, 5, NULL, tskNO_AFFINITY);
    xTaskCreatePinnedToCore(task_rgb_led, LED_TAG, STACK_DEFAULT, NULL, 5, NULL, tskNO_AFFINITY);
    xTaskCreatePinnedToCore(task_speed_cadence, SPEED_CADENCE_TAG, STACK_DEFAULT, NULL, 5, NULL, tskNO_AFFINITY);
    xTaskCreatePinnedToCore(task_storage, STORAGE_TAG, STACK_DEFAULT, NULL, 4, NULL, tskNO_AFFINITY);
}
