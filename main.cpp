#include <daisy.h>
#include "app.h"

static audrey::Application app;

extern "C" int main(void)
{
    app.Init();
    app.Loop();
}
