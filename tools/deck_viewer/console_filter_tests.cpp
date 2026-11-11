// Checks of the deck viewer's console line filter (console_filter.hpp): chatty tags dropped, everything else and every line that
// mentions an error / failure / missing input kept, partial lines held until their newline.
#include "console_filter.hpp"

#include <cstdio>
#include <sstream>

int main() {
    namespace cf = skate3::viewer::console_filter;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } };
    std::ostringstream sink;
    cf::LineFilter filter(sink.rdbuf());
    std::ostream out(&filter);
    out << "DMO_FADE ah_DMO_UN_GarbageCanContemporary #38 camera distance 84.3 m: `ghost` opacity 0.4\n";
    out << "ANIM tick 739 phys 500\n";
    out << "PARTICLES catalogue: 16 descriptors\n";
    out << "DMO_PHYSICS spawn failed for x\n";
    out << "STATE_SEQUENCE x\nSTATEFUL keep\n";
    out << "LIVING_WORLD tick 0: navmesh paths 0, failures 0\n";
    out << "plain line without a tag\n";
    out << "FPS 60 camera";
    check(sink.str().find("DMO_FADE") == std::string::npos, "DMO_FADE dropped");
    check(sink.str().find("ANIM tick") == std::string::npos, "ANIM dropped");
    check(sink.str().find("STATE_SEQUENCE") == std::string::npos, "STATE_SEQUENCE dropped");
    check(sink.str().find("PARTICLES catalogue") != std::string::npos, "untagged-chatty line kept");
    check(sink.str().find("spawn failed") != std::string::npos, "a failure line is kept even with a chatty tag");
    check(sink.str().find("STATEFUL keep") != std::string::npos, "a tag that only starts like a chatty one is kept");
    check(sink.str().find("plain line") != std::string::npos, "untagged line kept");
    check(sink.str().find("FPS 60") == std::string::npos, "partial line held");
    filter.finish();
    check(sink.str().find("FPS 60") != std::string::npos, "partial line written at finish");
    check(sink.str().find("LIVING_WORLD") == std::string::npos, "a counter named failures is not a failure");
    check(filter.dropped() == 4, "four lines dropped");
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
