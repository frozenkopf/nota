// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.
//
// OOP C++20 tests for nota::engine (`libnota_engine_core`), independent of the C ABI.

#include "nota/engine/NotaEngine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

TEST_CASE("Transport: tempo, time signature and loop")
{
    nota::Engine eng;
    REQUIRE(eng.isValid());
    auto t = eng.transport();
    REQUIRE(t.isValid());
    std::vector<float> renderTmp(512, 0.0f);

    SECTION("setBpm accepts valid tempo")
    {
        CHECK(t.setBpm(132.0));
    }

    SECTION("bpm reflects setBpm after RT drain")
    {
        REQUIRE(t.setBpm(132.0));
        eng.diagnostics().renderOffline(renderTmp.data(), 256, 48000.0);
        CHECK_THAT(t.bpm(), Catch::Matchers::WithinAbs(132.0, 1e-6));
    }

    SECTION("loop enabled")
    {
        t.setTimeSignature(3, 4);
        t.setLoop(true, 1.0, 5.0);
        CHECK(t.loopEnabled());
    }

    SECTION("loop bounds")
    {
        t.setTimeSignature(3, 4);
        t.setLoop(true, 1.0, 5.0);
        CHECK_THAT(t.loopStart(), Catch::Matchers::WithinAbs(1.0, 1e-6));
        CHECK_THAT(t.loopEnd(), Catch::Matchers::WithinAbs(5.0, 1e-6));
    }
}

TEST_CASE("Transport: seek and beat/seconds conversion")
{
    nota::Engine eng;
    REQUIRE(eng.isValid());
    auto t = eng.transport();
    REQUIRE(t.isValid());
    std::vector<float> renderTmp(512, 0.0f);

    REQUIRE(t.setBpm(132.0));
    t.setTimeSignature(3, 4);
    t.setLoop(true, 1.0, 5.0);
    t.seekBeats(2.0);
    eng.diagnostics().renderOffline(renderTmp.data(), 256, 48000.0);

    SECTION("seekBeats updates position after RT drain")
    {
        CHECK_THAT(t.positionBeats(), Catch::Matchers::WithinAbs(2.0, 1e-3));
    }
    SECTION("beatToSeconds positive")
    {
        CHECK(t.beatToSeconds(4.0) > 0.0);
    }
    SECTION("seconds <-> beats roundtrip")
    {
        CHECK_THAT(t.secondsToBeat(t.beatToSeconds(4.0)), Catch::Matchers::WithinAbs(4.0, 1e-5));
    }
}

TEST_CASE("Transport: play and stop")
{
    nota::Engine eng;
    REQUIRE(eng.isValid());
    auto t = eng.transport();
    REQUIRE(t.isValid());
    std::vector<float> renderTmp(512, 0.0f);

    t.play();
    eng.diagnostics().renderOffline(renderTmp.data(), 256, 48000.0);

    SECTION("play sets playing after RT drain")
    {
        CHECK(t.isPlaying());
    }
    SECTION("snapshot valid after render")
    {
        nota::engine::TransportSnapshot snap{};
        CHECK(t.snapshot(snap));
    }
    SECTION("stop stops playback after RT drain")
    {
        t.stop();
        eng.diagnostics().renderOffline(renderTmp.data(), 256, 48000.0);
        CHECK_FALSE(t.isPlaying());
    }
}

} // namespace
