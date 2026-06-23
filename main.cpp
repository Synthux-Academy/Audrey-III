#include <daisy.h>
#include "app.h"

static synthux::audrey::Application app;

extern "C" int main(void)
{
    app.Init();
    app.Loop();
}
