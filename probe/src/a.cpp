extern "C" __declspec(dllimport) int nw_probe_b_value();

extern "C" __declspec(dllexport) int nw_probe_a_value() {
    return nw_probe_b_value() + 1;
}
