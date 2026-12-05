extern "C" __declspec(dllimport) int nw_probe_b_value();

extern "C" __declspec(dllexport) int nw_probe_c_value() {
    return nw_probe_b_value() + 2;
}
