#pragma once

#include "aegiron/core/config.hpp"
#include "aegiron/core/types.hpp"
#include "aegiron/core/config.hpp"

#include <stdexcept>

namespace aegiron {

class RequestGuard {
public:
    explicit RequestGuard(GuardConfig config = {})
        : config_(config) {
        if (config_.max_payload_size > hard_max_payload_size ||
            config_.max_header_count > hard_max_header_count ||
            config_.max_target_length > hard_max_target_length) {
            throw std::invalid_argument("Aegiron request-guard configuration exceeds hard limits");
        }
    }

    [[nodiscard]] GuardResult inspect(
        const RequestMetadata& request) const noexcept {
        if (request.payload_size > config_.max_payload_size) {
            return GuardResult::PayloadTooLarge;
        }

        if (request.header_count > config_.max_header_count) {
            return GuardResult::TooManyHeaders;
        }

        if (request.target_length > config_.max_target_length) {
            return GuardResult::TargetTooLarge;
        }

        return GuardResult::Accepted;
    }

private:
    GuardConfig config_;
};

} // namespace aegiron
