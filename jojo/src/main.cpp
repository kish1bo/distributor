#include "console.h"
#include "kernel.h"
#include <exception>

int main() {
    Console::init();

    Kernel kernel;
    g_kernel = &kernel;
    kernel.boot();
    try {
        kernel.run();
    } catch (const std::exception& e) {
        Console::errormsg("FATAL", e.what());
    }

    return 0;
}