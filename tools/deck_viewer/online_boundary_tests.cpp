// Checks of the online play-area boundary (online_boundary.hpp): the file's points, inside / outside (a notch too), the static's
// rise towards an edge and the 13 m breadcrumb margin (the Skate 2 Rust port's invisible_boundary.rs cases).
#include "online_boundary.hpp"

#include <cmath>
#include <cstdio>

int main() {
    namespace ob = skate3::viewer::online_boundary;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } };

    const auto poly = ob::parse("<?xml version=\"1.0\" encoding=\"us-ascii\"?>\r\n<Boundary>\r\n  <Point>-78, -88</Point>\r\n"
                                "  <Point>156, -79</Point>\r\n  <Point>140, 163</Point>\r\n  <Point>-67, 177</Point>\r\n</Boundary>\r\n");
    check(poly && poly->size() == 4 && (*poly)[0][0] == -78.f && (*poly)[0][1] == -88.f && (*poly)[3][1] == 177.f, "parse four points");
    check(!ob::parse("<Boundary><Point>1, 2</Point><Point>3, 4</Point></Boundary>"), "two points are no boundary");

    ob::Boundaries square{{{{0.f, 0.f}, {100.f, 0.f}, {100.f, 100.f}, {0.f, 100.f}}}};
    check(!square.warning_amount(50.f, 50.f), "no static in the middle");
    check(!square.warning_amount(50.f, 87.f), "none 13 m from the edge");
    const auto nine = square.warning_amount(50.f, 91.f);
    check(nine && std::abs(*nine - 0.3f) < 1e-5f, "halfway between 13 m and 5 m: 0.3");
    check(square.warning_amount(50.f, 97.f) == 0.5f, "0.5 within 5 m");
    check(square.warning_amount(50.f, 103.f) == 0.5f, "0.5 just outside");
    check(square.is_position_ok(50.f, 50.f, 0.f) && square.is_position_ok(1.f, 1.f, 0.f), "inside is OK");
    check(!square.is_position_ok(-1.f, 50.f, 0.f) && !square.is_position_ok(50.f, 101.f, 0.f), "outside is not");
    check(!square.is_position_ok(50.f, 90.f, -1.f) && square.is_position_ok(50.f, 80.f, -1.f), "a breadcrumb stays 13 m inside");
    check(ob::Boundaries{}.is_position_ok(1e6f, 1e6f, 0.f), "no boundary holds no one");

    ob::Boundaries notch{{{{0.f, 0.f}, {100.f, 0.f}, {100.f, 100.f}, {50.f, 50.f}, {0.f, 100.f}}}};
    check(notch.is_position_ok(50.f, 25.f, 0.f), "below the notch");
    check(!notch.is_position_ok(50.f, 75.f, 0.f), "inside the notch is outside");
    check(notch.is_position_ok(90.f, 75.f, 0.f), "beside the notch");

    if (failures == 0) std::printf("online boundary: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
