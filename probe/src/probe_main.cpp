#include <cstdio>

extern "C" __declspec(dllimport) int nw_probe_a_value();
extern "C" __declspec(dllimport) int nw_probe_c_value();

int main() {
    std::printf("NeuralWorld Stage 02.7.1 Windows x64 probe\n");
    std::printf("A=%d C=%d\n", nw_probe_a_value(), nw_probe_c_value());
    return 0;
}
