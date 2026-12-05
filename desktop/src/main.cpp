#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include "neuralworld/config.h"
#include "neuralworld/log.h"
#include "neuralworld/rng.h"

namespace {

constexpr const char* kVersion = "0.0.0-stage00";

void usage(const char* program) {
    std::printf(
        "NeuralWorld smoke program (Stage 00)\n"
        "\n"
        "Usage:\n"
        "  %s --config <file> [--seed <value>]\n"
        "  %s --seed <value>\n"
        "\n"
        "Options:\n"
        "  --config <file>  Load configuration from a key=value file.\n"
        "  --seed <value>   Use this seed (overrides a seed from the file).\n"
        "  --verbose        Force debug logging.\n"
        "  -h, --help       Show this help.\n",
        program, program);
}

bool parse_u64(const char* text, std::uint64_t& out) {
    if (text == nullptr || *text == '\0') {
        return false;
    }
    std::uint64_t value = 0;
    for (const char* cursor = text; *cursor != '\0'; ++cursor) {
        if (*cursor < '0' || *cursor > '9') {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(*cursor - '0');
        if (value > (UINT64_MAX - digit) / 10ULL) {
            return false;
        }
        value = value * 10ULL + digit;
    }
    out = value;
    return true;
}

bool read_file(const std::string& path, std::string& out, std::string& error) {
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        error = "cannot open config file: " + path;
        return false;
    }

    char buffer[4096];
    std::size_t count = 0;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
        out.append(buffer, count);
    }

    if (std::ferror(file) != 0) {
        error = "cannot read config file: " + path;
        std::fclose(file);
        return false;
    }

    std::fclose(file);
    return true;
}

void stderr_sink(nw::LogLevel level, std::string_view message) {
    std::fprintf(stderr, "[%s] %.*s\n", nw::log_level_name(level),
                 static_cast<int>(message.size()), message.data());
}

} // namespace

int main(int argc, char** argv) {
    std::string config_path;
    bool has_config = false;
    bool has_seed = false;
    std::uint64_t seed_override = 0;
    bool verbose = false;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            usage(argv[0]);
            return 0;
        } else if (arg == "--verbose") {
            verbose = true;
        } else if (arg == "--config") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: --config requires a file path\n");
                return 2;
            }
            config_path = argv[++i];
            has_config = true;
        } else if (arg == "--seed") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: --seed requires a value\n");
                return 2;
            }
            if (!parse_u64(argv[++i], seed_override)) {
                std::fprintf(stderr, "error: invalid seed value\n");
                return 2;
            }
            has_seed = true;
        } else {
            std::fprintf(stderr, "error: unknown argument\n");
            usage(argv[0]);
            return 2;
        }
    }

    if (!has_config && !has_seed) {
        std::fprintf(stderr, "error: provide --config <file> or --seed <value>\n");
        usage(argv[0]);
        return 2;
    }

    nw::Config config;
    std::string config_source = "cli";

    if (has_config) {
        std::string text;
        std::string read_error;
        if (!read_file(config_path, text, read_error)) {
            std::fprintf(stderr, "error: %s\n", read_error.c_str());
            return 2;
        }
        const nw::ConfigParseResult parsed = nw::parse_config(text);
        if (!parsed.ok) {
            if (parsed.error_line > 0) {
                std::fprintf(stderr, "config error (line %zu): %s\n", parsed.error_line,
                             parsed.error.c_str());
            } else {
                std::fprintf(stderr, "config error: %s\n", parsed.error.c_str());
            }
            return 2;
        }
        config = parsed.config;
        config_source = config_path;
    }

    if (has_seed) {
        config.seed = seed_override;
    }

    nw::Log::set_sink(&stderr_sink);
    nw::Log::set_level(verbose ? nw::LogLevel::Debug : config.log_level);

    nw::Rng rng(config.seed);

    nw::Log::write(nw::LogLevel::Info, "RNG initialized with explicit seed");

    std::printf("NeuralWorld smoke (stage00)\n");
    std::printf("version: %s\n", kVersion);
    std::printf("config_source: %s\n", config_source.c_str());
    std::printf("seed: %" PRIu64 "\n", config.seed);
    std::printf("log_level: %s\n", nw::config_log_level_name(config.log_level));

    const nw::Rng::State& state = rng.state();
    std::printf(
        "rng_state: %016" PRIX64 " %016" PRIX64 " %016" PRIX64 " %016" PRIX64 "\n",
        state[0], state[1], state[2], state[3]);

    std::printf("rng_u64:");
    for (int i = 0; i < 4; ++i) {
        std::printf(" %" PRIu64, rng.next_u64());
    }
    std::printf("\n");

    std::printf("rng_u32:");
    for (int i = 0; i < 4; ++i) {
        std::printf(" %" PRIu32, rng.next_u32());
    }
    std::printf("\n");

    std::printf("rng_below_1000:");
    for (int i = 0; i < 4; ++i) {
        std::printf(" %" PRIu64, rng.uniform_below(1000));
    }
    std::printf("\n");

    return 0;
}
