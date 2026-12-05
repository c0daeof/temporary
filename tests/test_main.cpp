#include "test_framework.h"

#include <cstdio>

int main() {
    int executed = 0;
    for (const nwtest::TestCase& test : nwtest::registry()) {
        const int before = nwtest::failure_count();
        test.function();
        ++executed;
        if (nwtest::failure_count() != before) {
            std::fprintf(stderr, "[FAIL] %s\n", test.name);
        } else {
            std::fprintf(stderr, "[ OK ] %s\n", test.name);
        }
    }

    if (executed == 0) {
        std::fprintf(stderr, "no tests were registered\n");
        return 1;
    }

    if (nwtest::failure_count() != 0) {
        std::fprintf(stderr, "%d check(s) failed across %d test(s)\n",
                     nwtest::failure_count(), executed);
        return 1;
    }

    std::fprintf(stderr, "%d test(s) passed\n", executed);
    return 0;
}
