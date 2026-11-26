// Device side of transfer.test.mjs: src/transfer/service.cpp and src/settings.cpp on
// the host, USB CDC on stdin/stdout, the flash in RAM.
//
// usage: harness
// FLASH_FILE  the flash is loaded from and saved to it, so a run is a power cycle
// FAULT       program: every flash write fails
// SWITCH_MODE switches to this mode after start-up, as Tap + plate 6 does
// On exit it prints "applied <n>" to stderr: how often the settings were applied.
#include <chrono>
#include <string>
#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include "daisy_seed.h"
#include "usbd_cdc.h"
#include "transfer/service.h"
#include "ram_flash.h"

using namespace synthux::audrey;

extern "C" {
    uint8_t usbd_mode = 0;
    USBD_HandleTypeDef hUsbDeviceFS { nullptr };
    USBD_HandleTypeDef hUsbDeviceHS { nullptr };
}

static daisy::UsbHandle::ReceiveCallback g_rx = nullptr;
static int g_external_writes = 0;

uint32_t daisy::System::GetNow()
{
    using namespace std::chrono;
    static auto t0 = steady_clock::now();
    return duration_cast<milliseconds>(steady_clock::now() - t0).count();
}

daisy::UsbHandle::Result daisy::UsbHandle::TransmitInternal(uint8_t* buf, size_t size)
{
    for (size_t off = 0; off < size;) {
        auto written = write(1, buf + off, size - off);
        if (written <= 0) return Result::ERR;
        off += written;
    }
    return Result::OK;
}

// Audrey's USB is the internal port: nothing may go out on the external one
daisy::UsbHandle::Result daisy::UsbHandle::TransmitExternal(uint8_t*, size_t)
{
    g_external_writes++;
    return Result::ERR;
}

void daisy::UsbHandle::SetReceiveCallback(ReceiveCallback cb, UsbPeriph) { g_rx = cb; }

static RamFlash flash;
static Settings settings;
static transfer::Service service;

int main()
{
    const char* path = getenv("FLASH_FILE");
    if (path) flash.load(path);
    const char* fault = getenv("FAULT");
    flash.fail_program = fault && std::string(fault) == "program";

    settings.init(&flash, [] { return daisy::System::GetNow(); });
    settings.read();
    if (const char* mode = getenv("SWITCH_MODE")) settings.set_current_mode(static_cast<uint8_t>(atoi(mode)));
    int applied = 0;
    service.init(settings, [&](const Settings::Data&, const Settings::Data&) { applied++; });
    service.begin();

    fcntl(0, F_SETFL, O_NONBLOCK);
    uint8_t packet[64]; // USB full speed packets
    while (!service.should_exit()) {
        pollfd pfd { 0, POLLIN, 0 };
        poll(&pfd, 1, 5);
        bool closed = false;
        while (true) {
            auto n = read(0, packet, sizeof(packet));
            if (n == 0) { closed = true; break; }
            if (n < 0) break;
            uint32_t len = n;
            g_rx(packet, &len);
        }
        if (closed) break;
        service.process();
        settings.process();
    }
    service.end();
    while (flash.is_erasing()) {}
    if (path) flash.save(path);
    fprintf(stderr, "applied %d\n", applied);
    if (g_external_writes) {
        fprintf(stderr, "harness: %d writes on the external port\n", g_external_writes);
        return 3;
    }
    return 0;
}
