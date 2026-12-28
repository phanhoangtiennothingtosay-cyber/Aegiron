#pragma once

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace aegiron::waf::proxy {

enum class IpFamily : std::uint8_t { V4, V6 };

struct IpAddress {
    IpFamily family = IpFamily::V4;
    std::array<std::uint8_t, 16> bytes{};

    friend bool operator==(const IpAddress&, const IpAddress&) = default;

    [[nodiscard]] static bool parse(
        std::string_view input, IpAddress& output) noexcept {
        if (input.empty() || input.size() > 45 ||
            input.find('%') != std::string_view::npos) {
            return false;
        }

        if (input.find(':') == std::string_view::npos) {
            std::array<std::uint8_t, 4> v4{};
            if (!parse_ipv4(input, v4)) return false;

            IpAddress parsed{};
            parsed.family = IpFamily::V4;
            for (std::size_t i = 0; i < v4.size(); ++i) {
                parsed.bytes[i] = v4[i];
            }
            output = parsed;
            return true;
        }

        std::array<std::uint16_t, 8> groups{};
        const auto compression = input.find("::");
        if (compression == std::string_view::npos) {
            std::size_t count = 0;
            if (!parse_groups(input, true, groups, count) || count != 8) {
                return false;
            }
        } else {
            if (input.find("::", compression + 2) != std::string_view::npos) {
                return false;
            }

            const auto left = input.substr(0, compression);
            const auto right = input.substr(compression + 2);
            std::array<std::uint16_t, 8> left_groups{};
            std::array<std::uint16_t, 8> right_groups{};
            std::size_t left_count = 0;
            std::size_t right_count = 0;

            if (!parse_groups(left, false, left_groups, left_count) ||
                !parse_groups(right, true, right_groups, right_count) ||
                left_count + right_count >= groups.size()) {
                return false;
            }

            for (std::size_t i = 0; i < left_count; ++i) {
                groups[i] = left_groups[i];
            }

            const auto right_start = groups.size() - right_count;
            for (std::size_t i = 0; i < right_count; ++i) {
                groups[right_start + i] = right_groups[i];
            }
        }

        IpAddress parsed{};
        parsed.family = IpFamily::V6;
        for (std::size_t i = 0; i < groups.size(); ++i) {
            parsed.bytes[2 * i] = static_cast<std::uint8_t>(groups[i] >> 8U);
            parsed.bytes[2 * i + 1] =
                static_cast<std::uint8_t>(groups[i] & 0xFFU);
        }
        output = parsed;
        return true;
    }

    [[nodiscard]] std::string to_string() const {
        if (family == IpFamily::V4) {
            std::string output;
            for (std::size_t i = 0; i < 4; ++i) {
                if (i != 0) output.push_back('.');
                output += std::to_string(bytes[i]);
            }
            return output;
        }

        std::array<std::uint16_t, 8> groups{};
        for (std::size_t i = 0; i < groups.size(); ++i) {
            groups[i] = static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(bytes[2 * i]) << 8U) |
                bytes[2 * i + 1]);
        }

        std::size_t best_start = groups.size();
        std::size_t best_length = 1;
        for (std::size_t i = 0; i < groups.size();) {
            if (groups[i] != 0) {
                ++i;
                continue;
            }

            const auto start = i;
            while (i < groups.size() && groups[i] == 0) ++i;
            if (i - start > best_length) {
                best_start = start;
                best_length = i - start;
            }
        }

        std::string output;
        for (std::size_t i = 0; i < groups.size();) {
            if (i == best_start) {
                output += "::";
                i += best_length;
                if (i == groups.size()) break;
                continue;
            }

            if (!output.empty() && output.back() != ':') {
                output.push_back(':');
            }

            char buffer[4]{};
            const auto converted =
                std::to_chars(buffer, buffer + sizeof(buffer), groups[i], 16);
            if (converted.ec == std::errc{}) {
                output.append(buffer, converted.ptr);
            }
            ++i;
        }
        return output;
    }

private:
    [[nodiscard]] static bool parse_ipv4(
        std::string_view input, std::array<std::uint8_t, 4>& output) noexcept {
        std::size_t position = 0;
        for (std::size_t part = 0; part < output.size(); ++part) {
            const auto end = input.find('.', position);
            const auto stop = end == std::string_view::npos
                ? input.size() : end;
            const auto token = input.substr(position, stop - position);

            if (token.empty() || token.size() > 3 ||
                (token.size() > 1 && token.front() == '0')) {
                return false;
            }

            unsigned value = 0;
            for (const char raw : token) {
                const auto ch = static_cast<unsigned char>(raw);
                if (ch < '0' || ch > '9') return false;
                value = value * 10U + static_cast<unsigned>(ch - '0');
            }
            if (value > 255U) return false;
            output[part] = static_cast<std::uint8_t>(value);

            if (part < 3) {
                if (end == std::string_view::npos) return false;
                position = end + 1;
            } else if (end != std::string_view::npos) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] static bool parse_groups(
        std::string_view part,
        bool allow_ipv4,
        std::array<std::uint16_t, 8>& output,
        std::size_t& count) noexcept {
        count = 0;
        if (part.empty()) return true;

        std::size_t position = 0;
        while (position < part.size()) {
            const auto end = part.find(':', position);
            const auto stop = end == std::string_view::npos
                ? part.size() : end;
            const auto token = part.substr(position, stop - position);
            if (token.empty()) return false;

            if (token.find('.') != std::string_view::npos) {
                if (!allow_ipv4 || end != std::string_view::npos ||
                    count > 6) {
                    return false;
                }

                std::array<std::uint8_t, 4> v4{};
                if (!parse_ipv4(token, v4)) return false;
                output[count++] = static_cast<std::uint16_t>(
                    (static_cast<unsigned>(v4[0]) << 8U) | v4[1]);
                output[count++] = static_cast<std::uint16_t>(
                    (static_cast<unsigned>(v4[2]) << 8U) | v4[3]);
            } else {
                if (token.size() > 4 || count >= output.size()) return false;

                unsigned value = 0;
                for (const char raw : token) {
                    const auto ch = static_cast<unsigned char>(raw);
                    unsigned digit = 0;
                    if (ch >= '0' && ch <= '9') {
                        digit = ch - '0';
                    } else if (ch >= 'a' && ch <= 'f') {
                        digit = ch - 'a' + 10U;
                    } else if (ch >= 'A' && ch <= 'F') {
                        digit = ch - 'A' + 10U;
                    } else {
                        return false;
                    }
                    value = (value << 4U) | digit;
                }
                output[count++] = static_cast<std::uint16_t>(value);
            }

            if (end == std::string_view::npos) break;
            position = end + 1;
            if (position == part.size()) return false;
        }
        return true;
    }
};

struct IpCidr {
    IpAddress network{};
    std::uint8_t prefix = 0;

    [[nodiscard]] static bool parse(
        std::string_view input, IpCidr& output) noexcept {
        const auto slash = input.find('/');
        if (slash != std::string_view::npos &&
            input.find('/', slash + 1) != std::string_view::npos) {
            return false;
        }

        IpAddress address;
        const auto address_text = slash == std::string_view::npos
            ? input : input.substr(0, slash);
        if (!IpAddress::parse(address_text, address)) return false;

        const unsigned max_prefix =
            address.family == IpFamily::V4 ? 32U : 128U;
        unsigned prefix = max_prefix;
        if (slash != std::string_view::npos) {
            const auto token = input.substr(slash + 1);
            if (token.empty() || token.size() > 3) return false;

            prefix = 0;
            for (const char raw : token) {
                const auto ch = static_cast<unsigned char>(raw);
                if (ch < '0' || ch > '9') return false;
                prefix = prefix * 10U + static_cast<unsigned>(ch - '0');
            }
            if (prefix > max_prefix) return false;
        }

        IpCidr parsed{};
        parsed.network = address;
        parsed.prefix = static_cast<std::uint8_t>(prefix);

        const std::size_t width =
            address.family == IpFamily::V4 ? 4U : 16U;
        unsigned remaining = prefix;
        for (std::size_t i = 0; i < width; ++i) {
            const unsigned bits = remaining >= 8U ? 8U : remaining;
            const unsigned mask = bits == 0U
                ? 0U : (0xFFU << (8U - bits)) & 0xFFU;
            parsed.network.bytes[i] &=
                static_cast<std::uint8_t>(mask);
            remaining -= bits;
        }

        output = parsed;
        return true;
    }

    [[nodiscard]] bool contains(const IpAddress& address) const noexcept {
        if (network.family != address.family) return false;

        const std::size_t width =
            address.family == IpFamily::V4 ? 4U : 16U;
        unsigned remaining = prefix;
        for (std::size_t i = 0; i < width; ++i) {
            const unsigned bits = remaining >= 8U ? 8U : remaining;
            const auto mask = static_cast<std::uint8_t>(
                bits == 0U ? 0U : (0xFFU << (8U - bits)) & 0xFFU);
            if ((network.bytes[i] & mask) != (address.bytes[i] & mask)) {
                return false;
            }
            remaining -= bits;
        }
        return true;
    }
};

} // namespace aegiron::waf::proxy
