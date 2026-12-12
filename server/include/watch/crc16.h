#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace watch {

uint16_t crc16_ccitt(std::string_view data);

std::string crc16_hex(uint16_t crc);

bool parse_crc16(std::string_view text, uint16_t& out);

}  // namespace watch
