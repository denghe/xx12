#include <cstdio>

#include "xx_sound.h"

int main() {
    xx::Sound sound;
    const bool ok = sound.Init(true);
    std::printf("Hello from xx12! xx::Sound headless init: %s\n", ok ? "OK" : "FAILED");
    sound.Shutdown();
    return ok ? 0 : 1;
}
