#ifndef NEURALWORLD_STATUS_H
#define NEURALWORLD_STATUS_H

#include <string>
#include <utility>

namespace nw {

enum class ErrorCode {
    Ok = 0,
    InvalidArgument,
    InvalidConfig,
    IoError,
    CapacityExhausted,
    PlacementFailed
};

struct Status {
    ErrorCode code = ErrorCode::Ok;
    std::string message;

    bool ok() const { return code == ErrorCode::Ok; }

    static Status success() { return Status{}; }

    static Status error(ErrorCode code, std::string message) {
        Status s;
        s.code = code;
        s.message = std::move(message);
        return s;
    }
};

} // namespace nw

#endif // NEURALWORLD_STATUS_H
