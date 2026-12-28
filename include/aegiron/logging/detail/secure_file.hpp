#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>

#if defined(_WIN32)
// Keep Windows headers from exporting temporary configuration macros into
// the including application's translation unit.
#  pragma push_macro("WIN32_LEAN_AND_MEAN")
#  pragma push_macro("NOMINMAX")
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  pragma pop_macro("NOMINMAX")
#  pragma pop_macro("WIN32_LEAN_AND_MEAN")
#else
#  include <cerrno>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

namespace aegiron::logging::detail {

// The log directory must be owned by the application and not writable by
// untrusted local users. LogWriter serializes writers within this process;
// independent processes are not coordinated for rotation.
inline bool secure_append_log_line(
    const std::filesystem::path& path,
    std::string_view line,
    std::size_t max_bytes,
    bool& rotation_failed) {
    rotation_failed = false;
#if defined(_WIN32)
    // FILE_FLAG_OPEN_REPARSE_POINT protects the final path component. Keep
    // every parent directory application-owned and free of junctions/reparse
    // points; this helper does not claim to secure an attacker-writable tree.
    const auto open_file = [&path](DWORD disposition) -> HANDLE {
        return ::CreateFileW(
            path.c_str(),
            FILE_APPEND_DATA | FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            disposition,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
            nullptr);
    };

    const auto validate_handle = [](HANDLE handle,
                                    BY_HANDLE_FILE_INFORMATION& info) -> bool {
        if (handle == INVALID_HANDLE_VALUE ||
            ::GetFileType(handle) != FILE_TYPE_DISK ||
            !::GetFileInformationByHandle(handle, &info)) {
            return false;
        }
        return (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY |
                                         FILE_ATTRIBUTE_REPARSE_POINT)) == 0 &&
               info.nNumberOfLinks == 1;
    };

    const auto same_path_object = [&](const BY_HANDLE_FILE_INFORMATION& expected) {
        HANDLE current = ::CreateFileW(
            path.c_str(), FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (current == INVALID_HANDLE_VALUE) return false;

        BY_HANDLE_FILE_INFORMATION actual{};
        const bool valid = validate_handle(current, actual);
        const bool same = valid &&
            actual.dwVolumeSerialNumber == expected.dwVolumeSerialNumber &&
            actual.nFileIndexHigh == expected.nFileIndexHigh &&
            actual.nFileIndexLow == expected.nFileIndexLow;
        ::CloseHandle(current);
        return same;
    };

    HANDLE file = open_file(OPEN_ALWAYS);
    if (file == INVALID_HANDLE_VALUE) return false;

    BY_HANDLE_FILE_INFORMATION info{};
    if (!validate_handle(file, info)) {
        ::CloseHandle(file);
        return false;
    }

    LARGE_INTEGER size{};
    if (!::GetFileSizeEx(file, &size) || size.QuadPart < 0) {
        ::CloseHandle(file);
        return false;
    }

    const auto current_size = static_cast<std::uint64_t>(size.QuadPart);
    const auto required = static_cast<std::uint64_t>(line.size()) + 1U;
    if (current_size > max_bytes ||
        required > static_cast<std::uint64_t>(max_bytes) - current_size) {
        rotation_failed = true;
        if (!same_path_object(info)) {
            ::CloseHandle(file);
            return false;
        }

        ::CloseHandle(file);
        auto backup = path;
        backup += L".1";
        if (!::DeleteFileW(backup.c_str())) {
            const DWORD error = ::GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
                return false;
        }
        if (!::MoveFileExW(path.c_str(), backup.c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return false;
        }

        // CREATE_NEW refuses a path planted between rotation and reopen.
        file = ::CreateFileW(
            path.c_str(),
            FILE_APPEND_DATA | FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
            nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;

        info = {};
        if (!validate_handle(file, info)) {
            ::CloseHandle(file);
            return false;
        }
        rotation_failed = false;
    }

    const auto write_bytes = [file](const char* data, std::size_t length) {
        std::size_t offset = 0;
        while (offset < length) {
            const DWORD chunk = static_cast<DWORD>(
                std::min<std::size_t>(
                    length - offset,
                    static_cast<std::size_t>(
                        std::numeric_limits<DWORD>::max())));
            DWORD written = 0;
            if (!::WriteFile(file, data + offset, chunk, &written, nullptr) ||
                written == 0) {
                return false;
            }
            offset += written;
        }
        return true;
    };

    const bool written = write_bytes(line.data(), line.size()) &&
                         write_bytes("\n", 1U) &&
                         ::FlushFileBuffers(file) != 0;
    const bool closed = ::CloseHandle(file) != 0;
    return written && closed;

#else
    // Resolve every parent component from an opened directory descriptor.
    // O_NOFOLLOW on every component prevents symlink traversal on POSIX.
    const auto open_parent = [&path](int& directory, std::string& filename) {
        if (!path.is_absolute() || path.filename().empty()) return false;

        filename = path.filename().string();
        const auto parent = path.parent_path();
        int current = ::open(
            path.root_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (current < 0) return false;

        for (const auto& component : parent.relative_path()) {
            if (component.empty() || component == ".") continue;
            if (component == "..") {
                ::close(current);
                return false;
            }

            const int next = ::openat(
                current, component.c_str(),
                O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            ::close(current);
            if (next < 0) return false;
            current = next;
        }

        directory = current;
        return true;
    };

    const auto valid_file = [](const struct stat& info) {
        return S_ISREG(info.st_mode) && info.st_nlink == 1;
    };

    const auto open_file_at = [&](int directory,
                                  const std::string& filename,
                                  bool exclusive) {
        struct stat before{};
        bool existed = false;
        if (!exclusive) {
            if (::fstatat(directory, filename.c_str(), &before,
                          AT_SYMLINK_NOFOLLOW) == 0) {
                existed = true;
                if (!valid_file(before)) return -1;
            } else if (errno != ENOENT) {
                return -1;
            }
        }

        int flags = O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
        if (exclusive || !existed) flags |= O_CREAT | O_EXCL;
        const int fd = ::openat(
            directory, filename.c_str(), flags, S_IRUSR | S_IWUSR);
        if (fd < 0) return -1;

        struct stat opened{};
        if (::fstat(fd, &opened) != 0 || !valid_file(opened) ||
            (existed && (opened.st_dev != before.st_dev ||
                         opened.st_ino != before.st_ino))) {
            ::close(fd);
            return -1;
        }

        struct stat named{};
        if (::fstatat(directory, filename.c_str(), &named,
                      AT_SYMLINK_NOFOLLOW) != 0 ||
            !valid_file(named) || named.st_dev != opened.st_dev ||
            named.st_ino != opened.st_ino) {
            ::close(fd);
            return -1;
        }
        return fd;
    };

    int directory = -1;
    std::string filename;
    if (!open_parent(directory, filename)) return false;

    int file = open_file_at(directory, filename, false);
    if (file < 0) {
        ::close(directory);
        return false;
    }

    struct stat info{};
    if (::fstat(file, &info) != 0 || info.st_size < 0) {
        ::close(file);
        ::close(directory);
        return false;
    }

    const auto current_size = static_cast<std::uintmax_t>(info.st_size);
    const auto required = static_cast<std::uintmax_t>(line.size()) + 1U;
    if (current_size > max_bytes ||
        required > static_cast<std::uintmax_t>(max_bytes) - current_size) {
        rotation_failed = true;
        struct stat named{};
        if (::fstatat(directory, filename.c_str(), &named,
                      AT_SYMLINK_NOFOLLOW) != 0 ||
            !valid_file(named) || named.st_dev != info.st_dev ||
            named.st_ino != info.st_ino) {
            ::close(file);
            ::close(directory);
            return false;
        }

        ::close(file);
        const std::string backup = filename + ".1";
        if (::unlinkat(directory, backup.c_str(), 0) != 0 && errno != ENOENT) {
            ::close(directory);
            return false;
        }
        if (::renameat(directory, filename.c_str(),
                       directory, backup.c_str()) != 0) {
            ::close(directory);
            return false;
        }

        // Exclusive creation refuses a path planted after rotation.
        file = open_file_at(directory, filename, true);
        if (file < 0) {
            ::close(directory);
            return false;
        }
        rotation_failed = false;
    }

    const auto write_bytes = [file](const char* data, std::size_t length) {
        std::size_t offset = 0;
        while (offset < length) {
            const auto written = ::write(file, data + offset, length - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) return false;
            offset += static_cast<std::size_t>(written);
        }
        return true;
    };

    const bool written = write_bytes(line.data(), line.size()) &&
                         write_bytes("\n", 1U);
    const bool file_closed = ::close(file) == 0;
    const bool directory_closed = ::close(directory) == 0;
    return written && file_closed && directory_closed;
#endif
}

} // namespace aegiron::logging::detail
