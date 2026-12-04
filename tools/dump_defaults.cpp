// Prints every TOXN parameter's id, default, range and kind as JSON, for tools/preset_to_factory.py.
// Build: c++ -std=c++17 -I Source tools/dump_defaults.cpp -o /tmp/dump_defaults
#include "ParamDefs.h"
#include <cstdio>

int main()
{
    std::printf ("{\n");
    const auto& d = toxn::paramDefs();
    for (size_t i = 0; i < d.size(); ++i)
        std::printf ("  \"%s\": {\"def\": %g, \"min\": %g, \"max\": %g, \"kind\": %d}%s\n", d[i].id.c_str(), (double) d[i].def,
                     (double) d[i].min, (double) d[i].max, (int) d[i].kind, i + 1 < d.size() ? "," : "");
    std::printf ("}\n");
    return 0;
}
