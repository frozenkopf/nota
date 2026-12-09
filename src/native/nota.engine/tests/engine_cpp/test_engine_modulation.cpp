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

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

TEST_CASE("Modulation: modulator and CV link lifecycle")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());

    const int32_t fxIdx = tr.devices().add("eq");
    // Added EQ for CV link
    REQUIRE(fxIdx >= 0);
    const int32_t modId = tr.addModulator(0);
    // Modulator added
    REQUIRE(modId > 0);
    auto mod = tr.modulator(modId);
    // Modulator handle valid
    REQUIRE(mod.isValid());
    const int32_t linkIdx = tr.addCvLink(modId, fxIdx, 1);
    // CV link created
    REQUIRE(linkIdx >= 0);
    auto link = tr.cvLink(linkIdx);
    // CvLink handle valid
    REQUIRE(link.isValid());

    SECTION("CvLink depth roundtrip")
    {
        link.setDepth(0.6f);
        CHECK_THAT(link.depth(), Catch::Matchers::WithinAbs(0.6, 1e-4));
    }
    SECTION("CvLink remove expires handle")
    {
        CHECK(link.remove());
        CHECK_FALSE(link.isValid());
    }
    SECTION("Modulator remove expires handle")
    {
        REQUIRE(link.remove());
        CHECK(mod.remove());
        CHECK_FALSE(mod.isValid());
    }
}

} // namespace
