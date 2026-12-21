#pragma once

#include <filesystem>
#include <string_view>

// The handler only touches fixed-size buffers so it can still write a useful
// record after an access violation or a failed allocation.
void RoboInstallCrashHandler();
void RoboSetCrashDirectory(std::filesystem::path const& directory);
void RoboCrashCheckpoint(std::string_view line);
void RoboCrashShutdownMarker();
