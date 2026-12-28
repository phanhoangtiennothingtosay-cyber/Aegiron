#pragma once

#include "aegiron/core/types.hpp"
#include "aegiron/logging/detail/secure_file.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace aegiron {

// Synchronous writer. Same normalized paths share a process-local lock.
// The log directory must not be writable by untrusted local users. Independent
// processes are not coordinated for rotation.
class LogWriter {
private:
    struct PathState {
        explicit PathState(std::size_t initial_max_bytes)
            : max_bytes(initial_max_bytes) {}

        std::mutex mutex;
        // The strictest positive size cap requested by any writer for this
        // path remains in force for this PathState lifetime.
        std::size_t max_bytes;
    };

    struct PathStateRegistry {
        std::mutex mutex;
        std::unordered_map<std::string, std::weak_ptr<PathState>> states;
    };

    static std::shared_ptr<PathState> acquire_path_state(
        const std::string& key, std::size_t requested_max_bytes) {
        static PathStateRegistry registry;
        std::lock_guard<std::mutex> lock(registry.mutex);

        auto it = registry.states.find(key);
        if (it != registry.states.end()) {
            if (auto existing = it->second.lock()) {
                // Lock order: registry -> path state. Writers never acquire
                // registry while holding a path-state mutex.
                std::lock_guard<std::mutex> path_lock(existing->mutex);
                if (requested_max_bytes > 0) {
                    existing->max_bytes = std::min(
                        existing->max_bytes, requested_max_bytes);
                }
                return existing;
            }
        }

        auto created = std::make_shared<PathState>(
            requested_max_bytes == 0
                ? std::numeric_limits<std::size_t>::max()
                : requested_max_bytes);
        registry.states[key] = created;

        if (registry.states.size() > 128) {
            for (auto current = registry.states.begin();
                 current != registry.states.end();) {
                if (current->second.expired()) {
                    current = registry.states.erase(current);
                } else {
                    ++current;
                }
            }
        }
        return created;
    }

    static std::string normalize_path(std::string path) {
        if (path.empty() || path.find('\0') != std::string::npos) return {};

        std::error_code ec;
        const auto absolute = std::filesystem::absolute(path, ec);
        if (ec || absolute.filename().empty()) return {};

        // Resolve trusted parent-directory aliases (for example macOS /var ->
        // /private/var) once, then open that physical directory path without
        // following symlinks in secure_append_log_line(). Keep the final
        // filename unresolved so a symlink at the log entry itself is rejected.
        const auto physical_parent =
            std::filesystem::weakly_canonical(absolute.parent_path(), ec);
        if (ec || physical_parent.empty()) return {};

        return (physical_parent / absolute.filename()).lexically_normal().string();
    }

public:
    explicit LogWriter(std::string path = "aegiron.log",
                       std::size_t max_bytes = 8U * 1024U * 1024U)
        : path_(normalize_path(std::move(path))), max_bytes_(max_bytes) {
        if (!path_.empty()) path_state_ = acquire_path_state(path_, max_bytes_);
    }

    LogWriter(const LogWriter&) = delete;
    LogWriter& operator=(const LogWriter&) = delete;
    LogWriter(LogWriter&&) = delete;
    LogWriter& operator=(LogWriter&&) = delete;

    [[nodiscard]] bool write_line(std::string_view line) {
        if (path_.empty() || max_bytes_ == 0 || !path_state_) {
            record_write_failure();
            return false;
        }

        // A writer emits exactly one physical record per call. Tabs remain
        // available as field separators; other control bytes are rejected.
        for (const unsigned char ch : line) {
            if ((ch < 0x20U && ch != '\t') || ch == 0x7FU) {
                record_write_failure();
                return false;
            }
        }

        std::lock_guard<std::mutex> lock(path_state_->mutex);
        const std::size_t effective_max_bytes = path_state_->max_bytes;
        if (line.size() >= effective_max_bytes) {
            record_write_failure();
            return false;
        }

        bool rotation_failed = false;
        try {
            if (!logging::detail::secure_append_log_line(
                    std::filesystem::path(path_),
                    line, effective_max_bytes, rotation_failed)) {
                if (rotation_failed) {
                    rotation_failures_.fetch_add(1, std::memory_order_relaxed);
                }
                record_write_failure();
                return false;
            }
        } catch (...) {
            if (rotation_failed) {
                rotation_failures_.fetch_add(1, std::memory_order_relaxed);
            }
            record_write_failure();
            return false;
        }

        lines_written_.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    [[nodiscard]] LoggingStatus status() const noexcept {
        return {
            lines_written_.load(std::memory_order_relaxed),
            write_failures_.load(std::memory_order_relaxed),
            rotation_failures_.load(std::memory_order_relaxed)
        };
    }

private:
    void record_write_failure() noexcept {
        write_failures_.fetch_add(1, std::memory_order_relaxed);
    }

    std::string path_;
    std::size_t max_bytes_;
    std::shared_ptr<PathState> path_state_;
    std::atomic<std::uint64_t> lines_written_{0};
    std::atomic<std::uint64_t> write_failures_{0};
    std::atomic<std::uint64_t> rotation_failures_{0};
};

} // namespace aegiron
