#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

namespace audio {

// CadlPlayer V1 treats every instrument entry as an offset, even the
// absent-entry sentinel. Adapt only the playback copy of full V1 banks.
// Compact banks can have program bytes inside this range.
inline void silenceMissingAdlInstruments(std::string& bytes)
{
    constexpr std::size_t header = 120, table = 500, firstProgram = 1000;
    if (bytes.size() < header + firstProgram)
        return;
    const auto offset = [&](std::size_t at) {
        return static_cast<unsigned char>(bytes[at])
             | (static_cast<unsigned char>(bytes[at + 1]) << 8);
    };
    if (offset(header) != firstProgram)
        return;

    const auto fallback = bytes.size() - header;
    for (auto pos = header + table; pos < header + firstProgram; pos += 2) {
        if (offset(pos) != 0xffff)
            continue;
        if (fallback >= 0xffff)
            throw std::runtime_error("ADL bank too large for a silent instrument");
        if (bytes.size() == header + fallback) {
            // Eleven register values, both operators fully attenuated,
            // zero attack and no sustain. All missing entries share this record.
            bytes.append(11, '\0');
            bytes[header + fallback + 5] = bytes[header + fallback + 6] = 0x3f;
        }
        bytes[pos] = static_cast<char>(fallback & 0xff);
        bytes[pos + 1] = static_cast<char>(fallback >> 8);
    }
}

} // namespace audio
