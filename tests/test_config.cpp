#include "test_framework.h"

#include <cstdint>
#include <string>

#include "neuralworld/config.h"

namespace {

bool parse_ok(const std::string& text, nw::Config& out) {
    const nw::ConfigParseResult result = nw::parse_config(text);
    if (!result.ok) {
        return false;
    }
    out = result.config;
    return true;
}

bool parse_fails(const std::string& text) {
    return !nw::parse_config(text).ok;
}

} // namespace

TEST(config_minimal_valid) {
    nw::Config config;
    CHECK(parse_ok("seed=42\n", config));
    CHECK_EQ(config.seed, std::uint64_t{42});
    CHECK(config.log_level == nw::LogLevel::Info);
}

TEST(config_accepts_comments_and_whitespace) {
    nw::Config config;
    const std::string text =
        "# leading comment\n"
        "\n"
        "  seed = 18446744073709551615  # max uint64\n"
        "  log_level = debug\n";
    CHECK(parse_ok(text, config));
    CHECK_EQ(config.seed, UINT64_MAX);
    CHECK(config.log_level == nw::LogLevel::Debug);
}

TEST(config_accepts_crlf_line_endings) {
    nw::Config config;
    CHECK(parse_ok("seed=7\r\nlog_level=warning\r\n", config));
    CHECK_EQ(config.seed, std::uint64_t{7});
    CHECK(config.log_level == nw::LogLevel::Warning);
}

TEST(config_missing_seed_is_error) {
    CHECK(parse_fails(""));
    CHECK(parse_fails("# only a comment\n"));
    CHECK(parse_fails("log_level=info\n"));
}

TEST(config_invalid_seed_is_error) {
    CHECK(parse_fails("seed=\n"));
    CHECK(parse_fails("seed=abc\n"));
    CHECK(parse_fails("seed=-1\n"));
    CHECK(parse_fails("seed=12x\n"));
    CHECK(parse_fails("seed=18446744073709551616\n")); // overflow
}

TEST(config_unknown_key_is_error) {
    CHECK(parse_fails("seed=1\nunknown=2\n"));
}

TEST(config_duplicate_key_is_error) {
    CHECK(parse_fails("seed=1\nseed=2\n"));
    CHECK(parse_fails("seed=1\nlog_level=info\nlog_level=debug\n"));
}

TEST(config_invalid_log_level_is_error) {
    CHECK(parse_fails("seed=1\nlog_level=loud\n"));
}

TEST(config_malformed_line_is_error) {
    CHECK(parse_fails("seed=1\nnot a pair\n"));
    CHECK(parse_fails("seed=1\n=value\n"));
}

TEST(config_reports_line_number) {
    const nw::ConfigParseResult result = nw::parse_config("seed=1\nbogus=2\n");
    CHECK(!result.ok);
    CHECK_EQ(result.error_line, std::size_t{2});
}

TEST(config_offsets_and_seed_boundaries) {
    nw::Config config;
    CHECK(parse_ok("seed=0\n", config));
    CHECK_EQ(config.seed, std::uint64_t{0});
    CHECK(parse_ok("seed=18446744073709551615\n", config));
    CHECK_EQ(config.seed, UINT64_MAX);
}

TEST(config_offsets_log_level_off) {
    nw::Config config;
    CHECK(parse_ok("seed=5\nlog_level=off\n", config));
    CHECK(config.log_level == nw::LogLevel::Off);
}
