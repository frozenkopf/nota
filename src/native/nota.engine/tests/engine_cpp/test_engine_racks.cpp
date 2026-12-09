// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.
//
// OOP C++20 tests for nota::engine (`libnota_engine_core`), independent of the C ABI.

#include "nota/engine/NotaEngine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

TEST_CASE("Racks: instrument rack, chains and macros")
{
    nota::Engine eng;
    auto rackTr = eng.tracks().addInstrumentRack();
    // Instrument rack track created
    REQUIRE(rackTr.isValid());
    auto instDev = rackTr.devices().instrument();
    auto rack = instDev.asRack();
    // Rack handle obtained from instrument device
    REQUIRE(rack.isValid());

    const int32_t c0 = rack.addChain(static_cast<int32_t>(6)); // VoltSynth kind
    SECTION("Added Volt chain to rack")
    {
        CHECK(c0 >= 0);
        CHECK(rack.chainCount() >= 1);
    }

    SECTION("RackChain rename and chain FX")
    {
        REQUIRE(c0 >= 0);
        auto rChain = rack.chain(c0);
        REQUIRE(rChain.isValid()); // RackChain handle valid

        SECTION("RackChain rename works")
        {
            rChain.setName("Lead Layer");
            CHECK(rChain.name() == "Lead Layer");
        }
        SECTION("Added chain FX to RackChain")
        {
            const int32_t eqSlot = rChain.addDevice(0); // Eq kind
            CHECK(eqSlot >= 0);
            CHECK(rChain.deviceCount() == 1);
        }
    }

    SECTION("Macro value set/get")
    {
        auto macro = rack.macro(0);
        REQUIRE(macro.isValid()); // Macro handle valid
        macro.set(0.42f);
        CHECK_THAT(macro.get(), Catch::Matchers::WithinAbs(0.42, 1e-4));
    }

    SECTION("Removed RackChain")
    {
        REQUIRE(c0 >= 0);
        CHECK(rack.removeChain(c0));
    }
}

} // namespace
