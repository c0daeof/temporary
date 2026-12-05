#ifndef NEURALWORLD_CONFIG_H
#define NEURALWORLD_CONFIG_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "neuralworld/log.h"

namespace nw {

// Minimal Stage 00/01 configuration. Biological parameters are intentionally
// absent and must not be added here before their stages.
struct Config {
    std::uint64_t seed = 0;
    LogLevel log_level = LogLevel::Info;
    // Stage 01 world dimensions (optional; defaults applied when absent).
    std::uint32_t world_width = 256;
    std::uint32_t world_height = 128;
};

struct ConfigParseResult {
    bool ok = false;
    Config config;
    std::size_t error_line = 0; // 0 means "not tied to a specific line".
    std::string error;
};

// Parses a key=value text buffer. Format:
//   - one key=value per line;
//   - blank lines are ignored;
//   - '#' starts a comment (whole line or trailing);
//   - leading/trailing whitespace around key and value is ignored;
//   - keys are case-sensitive;
//   - "seed" is required and must be a decimal uint64_t;
//   - "log_level" is optional (debug|info|warning|error|off);
//   - unknown or duplicate keys are errors.
//
// This function performs no I/O and never touches the filesystem, so it can
// be reused unchanged on Desktop and on a microcontroller that receives the
// same text from any source.
ConfigParseResult parse_config(std::string_view text);

const char* config_log_level_name(LogLevel level);

} // namespace nw

#endif // NEURALWORLD_CONFIG_H
