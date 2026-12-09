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

TEST_CASE("Automation: lane lifecycle and handle invalidation")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());

    const int32_t laneIdx = tr.addAutomationLane(1 /* Volume */, -1, -1);
    // Volume automation lane added
    REQUIRE(laneIdx >= 0);
    auto lane = tr.automationLane(laneIdx);
    // AutomationLane handle valid
    REQUIRE(lane.isValid());

    const nota::engine::AutomationPointData pts[2] = {{0.0, 0.25f, 0.0f}, {4.0, 0.75f, 0.0f}};

    SECTION("Automation points written")
    {
        CHECK(lane.setPoints(pts, 2));
    }
    SECTION("Automation points read back")
    {
        REQUIRE(lane.setPoints(pts, 2));
        nota::engine::AutomationPointData readPts[4]{};
        CHECK(lane.points(readPts, 4) == 2);
    }
    SECTION("Removed AutomationLane handle expires")
    {
        REQUIRE(lane.setPoints(pts, 2));
        REQUIRE(lane.remove()); // Automation lane removed
        CHECK_FALSE(lane.isValid());
    }
}

} // namespace
