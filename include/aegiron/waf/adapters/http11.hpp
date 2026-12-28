#pragma once
#include "aegiron/waf/core/protocol_adapter.hpp"
namespace aegiron::waf {
class Http11Adapter {
public:
    [[nodiscard]] static AdaptResult adapt(const HostParsedRequest& request) noexcept {
        return adapt_parsed_request(HttpVersion::Http11, request);
    }
};
} // namespace aegiron::waf
