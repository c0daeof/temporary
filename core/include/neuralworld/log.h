#ifndef NEURALWORLD_LOG_H
#define NEURALWORLD_LOG_H

#include <string_view>

namespace nw {

enum class LogLevel {
    Debug = 0,
    Info,
    Warning,
    Error,
    Off
};

const char* log_level_name(LogLevel level);

// Diagnostic sink. The sink receives a fully formatted message without a
// trailing newline; the host application decides where and how to emit it.
// Core never writes to stdout/stderr, files or the operating system directly.
using LogSink = void (*)(LogLevel level, std::string_view message);

class Log {
public:
    static void set_level(LogLevel level);
    static LogLevel level();

    static void set_sink(LogSink sink);

    static bool enabled(LogLevel level);

    static void write(LogLevel level, std::string_view message);
};

} // namespace nw

#endif // NEURALWORLD_LOG_H
