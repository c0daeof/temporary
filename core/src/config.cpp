#include "neuralworld/config.h"

#include "neuralworld/limits.h"

#include <cctype>
#include <optional>

namespace nw {
namespace {

std::string_view trim(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return text.substr(begin, end - begin);
}

ConfigParseResult make_error(std::size_t line, const std::string& message) {
    ConfigParseResult result;
    result.ok = false;
    result.error_line = line;
    result.error = message;
    return result;
}

bool parse_u64(std::string_view text, std::uint64_t& out) {
    if (text.empty()) {
        return false;
    }
    std::uint64_t value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
        if (value > (UINT64_MAX - digit) / 10ULL) {
            return false;
        }
        value = value * 10ULL + digit;
    }
    out = value;
    return true;
}

bool parse_u32(std::string_view text, std::uint32_t& out) {
    std::uint64_t value = 0;
    if (!parse_u64(text, value)) {
        return false;
    }
    if (value == 0 || value > 65536ULL) {
        return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

std::optional<LogLevel> parse_log_level(std::string_view text) {
    if (text == "debug") {
        return LogLevel::Debug;
    }
    if (text == "info") {
        return LogLevel::Info;
    }
    if (text == "warning") {
        return LogLevel::Warning;
    }
    if (text == "error") {
        return LogLevel::Error;
    }
    if (text == "off") {
        return LogLevel::Off;
    }
    return std::nullopt;
}

} // namespace

const char* config_log_level_name(LogLevel level) {
    return log_level_name(level);
}

ConfigParseResult parse_config(std::string_view text) {
    ConfigParseResult result;
    result.ok = false;
    result.error_line = 0;

    bool seen_seed = false;
    bool seen_log_level = false;
    bool seen_world_width = false;
    bool seen_world_height = false;

    std::size_t line_number = 0;
    std::size_t position = 0;
    while (position <= text.size()) {
        const std::size_t newline = text.find('\n', position);
        const std::size_t line_end = (newline == std::string_view::npos) ? text.size() : newline;
        std::string_view line = text.substr(position, line_end - position);
        ++line_number;

        const std::size_t comment = line.find('#');
        if (comment != std::string_view::npos) {
            line = line.substr(0, comment);
        }
        line = trim(line);

        if (!line.empty()) {
            const std::size_t equals = line.find('=');
            if (equals == std::string_view::npos) {
                return make_error(line_number, "expected key=value");
            }
            const std::string_view key = trim(line.substr(0, equals));
            const std::string_view value = trim(line.substr(equals + 1));

            if (key.empty()) {
                return make_error(line_number, "empty key");
            }

            if (key == "seed") {
                if (seen_seed) {
                    return make_error(line_number, "duplicate key 'seed'");
                }
                std::uint64_t seed_value = 0;
                if (!parse_u64(value, seed_value)) {
                    return make_error(line_number, "invalid uint64 value for 'seed'");
                }
                result.config.seed = seed_value;
                seen_seed = true;
            } else if (key == "log_level") {
                if (seen_log_level) {
                    return make_error(line_number, "duplicate key 'log_level'");
                }
                const std::optional<LogLevel> level = parse_log_level(value);
                if (!level.has_value()) {
                    return make_error(line_number,
                                      "invalid 'log_level' (expected debug|info|warning|error|off)");
                }
                result.config.log_level = level.value();
                seen_log_level = true;
            } else if (key == "world_width") {
                if (seen_world_width) {
                    return make_error(line_number, "duplicate key 'world_width'");
                }
                std::uint32_t width_value = 0;
                if (!parse_u32(value, width_value)) {
                    return make_error(line_number,
                                      "invalid uint32 value for 'world_width' (1..65536)");
                }
                result.config.world_width = width_value;
                seen_world_width = true;
            } else if (key == "world_height") {
                if (seen_world_height) {
                    return make_error(line_number, "duplicate key 'world_height'");
                }
                std::uint32_t height_value = 0;
                if (!parse_u32(value, height_value)) {
                    return make_error(line_number,
                                      "invalid uint32 value for 'world_height' (1..65536)");
                }
                result.config.world_height = height_value;
                seen_world_height = true;
            } else {
                return make_error(line_number, "unknown key '" + std::string(key) + "'");
            }
        }

        if (newline == std::string_view::npos) {
            break;
        }
        position = newline + 1;
    }

    if (!seen_seed) {
        return make_error(0, "missing required key 'seed'");
    }

    const std::uint64_t area =
        static_cast<std::uint64_t>(result.config.world_width) *
        static_cast<std::uint64_t>(result.config.world_height);
    if (area > kMaxWorldCells) {
        return make_error(0,
                          "world area " + std::to_string(area) +
                              " cells exceeds limit " +
                              std::to_string(kMaxWorldCells));
    }

    result.ok = true;
    return result;
}

} // namespace nw
