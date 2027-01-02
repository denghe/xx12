#pragma once
#include <filesystem>
#include <windows.h>

namespace terra_star {

// The handle, not the presence of the file, owns the lock. A crash releases it too.
class DataDirectoryLock {
    HANDLE handle = INVALID_HANDLE_VALUE;
public:
    DataDirectoryLock() = default;
    DataDirectoryLock(DataDirectoryLock const&) = delete;
    DataDirectoryLock& operator=(DataDirectoryLock const&) = delete;
    ~DataDirectoryLock() {
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    }

    std::error_code Acquire(std::filesystem::path const& root) {
        if (handle != INVALID_HANDLE_VALUE) return std::make_error_code(std::errc::already_connected);
        std::error_code ec;
        std::filesystem::create_directories(root, ec);
        if (ec) return ec;
        auto file = root / L".terra_star_ship3.lock";
        handle = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                             OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return {int(GetLastError()), std::system_category()};
        return {};
    }
};

} // namespace terra_star
