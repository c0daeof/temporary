#include <string>
#include <vector>

extern "C" __declspec(dllexport) int nw_probe_b_value() {
    std::vector<std::string> values;
    for (int i = 0; i < 4; ++i) {
        values.emplace_back(100, 'B');
    }
    return static_cast<int>(values.size());
}
