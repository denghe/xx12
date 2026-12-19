#include <cstdio>

#include "audio.h"

int main() {
    audio::AudioSystem audioSystem;
    const bool ok = audioSystem.init(true, {});
    std::printf("Hello from xx12! AudioSystem headless init: %s\n", ok ? "OK" : "FAILED");
    audioSystem.shutdown();
    return ok ? 0 : 1;
}
