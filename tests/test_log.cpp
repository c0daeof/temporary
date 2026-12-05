#include "test_framework.h"

#include <string>
#include <string_view>

#include "neuralworld/log.h"

namespace {

struct Capture {
    static inline int count = 0;
    static inline nw::LogLevel level = nw::LogLevel::Off;
    static inline std::string message;

    static void sink(nw::LogLevel incoming_level, std::string_view incoming_message) {
        ++count;
        level = incoming_level;
        message.assign(incoming_message.data(), incoming_message.size());
    }

    static void reset() {
        count = 0;
        level = nw::LogLevel::Off;
        message.clear();
    }
};

// Restores the process-global logging state after each test. The sink has no
// getter, so it is reset to null; tests never leave a live sink behind.
struct LogGuard {
    nw::LogLevel saved_level;

    LogGuard() : saved_level(nw::Log::level()) {}

    ~LogGuard() {
        nw::Log::set_sink(nullptr);
        nw::Log::set_level(saved_level);
    }
};

} // namespace

TEST(log_default_level_is_info) {
    LogGuard guard;
    CHECK(nw::Log::level() == nw::LogLevel::Info);
    CHECK(nw::Log::enabled(nw::LogLevel::Info));
    CHECK(nw::Log::enabled(nw::LogLevel::Warning));
    CHECK(nw::Log::enabled(nw::LogLevel::Error));
    CHECK(!nw::Log::enabled(nw::LogLevel::Debug));
}

TEST(log_filters_messages_below_level) {
    LogGuard guard;
    Capture::reset();
    nw::Log::set_sink(&Capture::sink);
    nw::Log::set_level(nw::LogLevel::Warning);

    nw::Log::write(nw::LogLevel::Debug, "debug is filtered");
    nw::Log::write(nw::LogLevel::Info, "info is filtered");
    CHECK_EQ(Capture::count, 0);

    nw::Log::write(nw::LogLevel::Warning, "warning passes");
    CHECK_EQ(Capture::count, 1);
    CHECK(Capture::level == nw::LogLevel::Warning);
    CHECK(Capture::message == "warning passes");
}

TEST(log_passes_level_and_text_to_sink) {
    LogGuard guard;
    Capture::reset();
    nw::Log::set_sink(&Capture::sink);
    nw::Log::set_level(nw::LogLevel::Debug);

    nw::Log::write(nw::LogLevel::Debug, "exact text");
    CHECK_EQ(Capture::count, 1);
    CHECK(Capture::level == nw::LogLevel::Debug);
    CHECK(Capture::message == "exact text");

    nw::Log::write(nw::LogLevel::Error, "second");
    CHECK_EQ(Capture::count, 2);
    CHECK(Capture::level == nw::LogLevel::Error);
    CHECK(Capture::message == "second");
}

TEST(log_off_disables_all_output) {
    LogGuard guard;
    Capture::reset();
    nw::Log::set_sink(&Capture::sink);
    nw::Log::set_level(nw::LogLevel::Off);

    CHECK(!nw::Log::enabled(nw::LogLevel::Error));
    nw::Log::write(nw::LogLevel::Error, "never delivered");
    CHECK_EQ(Capture::count, 0);
}

TEST(log_without_sink_is_safe) {
    LogGuard guard;
    nw::Log::set_sink(nullptr);
    nw::Log::set_level(nw::LogLevel::Debug);

    nw::Log::write(nw::LogLevel::Error, "no sink installed");
    CHECK(nw::Log::enabled(nw::LogLevel::Error));
}

TEST(log_restores_state_between_tests) {
    LogGuard guard;
    Capture::reset();
    nw::Log::set_sink(&Capture::sink);
    nw::Log::set_level(nw::LogLevel::Error);
    nw::Log::write(nw::LogLevel::Info, "filtered");
    CHECK_EQ(Capture::count, 0);
}
