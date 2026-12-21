# Super Mario Crossover native port

This directory contains a native C++23 xx12 project converted from \`super-mario-crossover.swf\`.

## Build

Configure the repository with CMake and build the target.

    cmake -S . -B cmake-build-release -G Ninja -DXX12_BUILD_EXAMPLES=ON
    cmake --build cmake-build-release --target super-mario-crossover_gpt63

Run \`cmake-build-release/examples/super-mario-crossover_gpt63/super-mario-crossover_gpt63.exe\`.

Controls use the original keyboard style. Arrow keys move, Z or Space jumps, X attacks, S uses a character special move, P pauses, M toggles sound, and Escape returns to the title screen.

\`extract.py\` documents the SWF conversion pipeline. It extracts the embedded level XML, renders symbol timelines into a pixel atlas, converts embedded sounds to 24 kbps Opus, and writes the resource script. Re-run it with Python and Pillow plus FFmpeg when regenerating assets.

The port includes all 32 stages, alternate rooms and passages, six playable characters, enemies, moving platforms, pipes, vines, teleporters, bosses, audio, score, lives, checkpoints and persistent unlocked-world progress.
