#include "app.h"
#include "platform.h"

int main(void)
{
    platform_init();
    app_start();
    return 0;  // the app runs in its own threads
}
