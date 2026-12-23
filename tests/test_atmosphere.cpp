// Standard atmosphere checked against the published U.S. Standard Atmosphere
// 1976 table (geometric altitudes).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/Atmosphere.h"

using Catch::Approx;
using aw::standardAtmosphere;

TEST_CASE("ISA sea level matches the standard", "[atmosphere]") {
    const auto s = standardAtmosphere(0.0);
    CHECK(s.temperature == Approx(288.15).epsilon(1e-9));
    CHECK(s.pressure == Approx(101325.0).epsilon(1e-9));
    CHECK(s.density == Approx(1.2250).epsilon(1e-4));
    CHECK(s.speedOfSound == Approx(340.294).epsilon(1e-5));
    CHECK(s.viscosity == Approx(1.7894e-5).epsilon(1e-3));
}

TEST_CASE("ISA matches the 1976 table at altitude", "[atmosphere]") {
    struct Row { double z, t, p, rho; };
    // Geometric altitude [m], T [K], p [Pa], rho [kg/m^3] from the 1976 tables.
    const Row rows[] = {
        {1000.0, 281.651, 89874.6, 1.11166},
        {5000.0, 255.676, 54048.3, 0.736429},
        {11000.0, 216.774, 22699.9, 0.364801},
        {20000.0, 216.650, 5529.30, 0.0889097},
        {30000.0, 226.509, 1197.03, 0.0184101},
    };
    for (const auto& r : rows) {
        INFO("altitude " << r.z << " m");
        const auto s = standardAtmosphere(r.z);
        CHECK(s.temperature == Approx(r.t).epsilon(1e-4));
        CHECK(s.pressure == Approx(r.p).epsilon(1e-3));
        CHECK(s.density == Approx(r.rho).epsilon(1e-3));
    }
}

TEST_CASE("Hot day keeps pressure and lowers density", "[atmosphere]") {
    const auto standard = standardAtmosphere(1500.0);
    const auto hot = standardAtmosphere(1500.0, 15.0);
    CHECK(hot.pressure == Approx(standard.pressure));
    CHECK(hot.temperature == Approx(standard.temperature + 15.0));
    CHECK(hot.density < standard.density);
}

TEST_CASE("Small altitude changes change the air", "[atmosphere][sensitivity]") {
    // Simulation rule: no rounding. One metre higher must give thinner air.
    const auto a = standardAtmosphere(1000.0);
    const auto b = standardAtmosphere(1001.0);
    CHECK(b.density < a.density);
    CHECK(b.pressure < a.pressure);
    // Same input twice gives exactly the same answer.
    CHECK(standardAtmosphere(1000.0).density == a.density);
}

TEST_CASE("Reynolds and Mach numbers", "[atmosphere]") {
    const auto s = standardAtmosphere(0.0);
    // 0.25 m chord at 20 m/s: Re = 1.225 * 20 * 0.25 / 1.7894e-5 ~ 342,300
    CHECK(aw::reynoldsNumber(s.density, 20.0, 0.25, s.viscosity) == Approx(342300.0).epsilon(2e-3));
    CHECK(aw::machNumber(340.294, s.speedOfSound) == Approx(1.0).epsilon(1e-5));
    CHECK(aw::dynamicPressure(1.225, 20.0) == Approx(245.0));
}
