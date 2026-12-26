#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace Board {
    // Unpacks into a folder. False when the archive is broken or tries to write outside it.
    bool ExtractZip(uint8_t const* data, size_t size, std::string const& folder);
}
