extern "C" __declspec(dllimport) int nw_probe_cycle_b_value();

extern "C" __declspec(dllexport) int nw_probe_cycle_a_value() {
    return nw_probe_cycle_b_value();
}
