#include <daisy.h>
#include "app.h"

const char* USBD_MANUFACTURER_STRING = "Synthux";
const char* USBD_PRODUCT_STRING_HS = "Audrey III";
const char* USBD_PRODUCT_STRING_FS = "Audrey III";

static synthux::audrey::Application app;

extern "C" int main(void)
{
    app.init();
    app.loop();
}
