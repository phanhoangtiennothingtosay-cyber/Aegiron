#pragma once
#include "aegiron/waf/core/protocol_adapter.hpp"
namespace aegiron::waf {
class Http3Adapter {
public:
    [[nodiscard]] static AdaptResult adapt(const HostParsedRequest& request) noexcept {
        return adapt_parsed_request(HttpVersion::Http3, request);
    }
};
} // namespace aegiron::waf
