#include "app.h"
#include "platform.h"

void app_main(void) {
    platform_init();
    app_start();
}
