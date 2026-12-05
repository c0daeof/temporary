#include "neuralworld/log.h"

namespace nw {
namespace {

struct LogState {
    LogLevel level = LogLevel::Info;
    LogSink sink = nullptr;
};

LogState& state() {
    static LogState instance;
    return instance;
}

} // namespace

const char* log_level_name(LogLevel level) {
    switch (level) {
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Info:
        return "info";
    case LogLevel::Warning:
        return "warning";
    case LogLevel::Error:
        return "error";
    case LogLevel::Off:
        return "off";
    }
    return "unknown";
}

void Log::set_level(LogLevel level) {
    state().level = level;
}

LogLevel Log::level() {
    return state().level;
}

void Log::set_sink(LogSink sink) {
    state().sink = sink;
}

bool Log::enabled(LogLevel level) {
    if (level == LogLevel::Off) {
        return false;
    }
    const LogLevel current = state().level;
    if (current == LogLevel::Off) {
        return false;
    }
    return static_cast<int>(level) >= static_cast<int>(current);
}

void Log::write(LogLevel level, std::string_view message) {
    LogSink sink = state().sink;
    if (sink != nullptr && enabled(level)) {
        sink(level, message);
    }
}

} // namespace nw
