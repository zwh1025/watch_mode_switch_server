#include "watch/crc16.h"

#include <charconv>
#include <cstddef>
#include <string>

namespace watch {
namespace {

constexpr char kHexDigits[] = "0123456789ABCDEF";

bool is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

}  // namespace

uint16_t crc16_ccitt(std::string_view data) {
    uint16_t crc = 0xFFFF;
    for (unsigned char byte : data) {
        crc ^= static_cast<uint16_t>(byte) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000U) != 0) {
                crc = static_cast<uint16_t>((crc << 1U) ^ 0x1021U);
            } else {
                crc = static_cast<uint16_t>(crc << 1U);
            }
        }
    }
    return crc;
}

std::string crc16_hex(uint16_t crc) {
    std::string out(4, '0');
    out[0] = kHexDigits[(crc >> 12U) & 0x0FU];
    out[1] = kHexDigits[(crc >> 8U) & 0x0FU];
    out[2] = kHexDigits[(crc >> 4U) & 0x0FU];
    out[3] = kHexDigits[crc & 0x0FU];
    return out;
}

bool parse_crc16(std::string_view text, uint16_t& out) {
    if (text.size() != 4) {
        return false;
    }
    for (char c : text) {
        if (!is_hex(c)) {
            return false;
        }
    }

    uint16_t value = 0;
    const auto result =
        std::from_chars(text.data(), text.data() + text.size(), value, 16);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
        return false;
    }
    out = value;
    return true;
}

}  // namespace watch
