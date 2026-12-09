// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.
//
// OOP C++20 tests for nota::engine (`libnota_engine_core`), independent of the C ABI.

#include "nota/engine/NotaEngine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

TEST_CASE("Preview: AuditionSession")
{
    nota::engine::AuditionSession aud(48000.0);
    // AuditionSession sets Volt, then adds EQ
    REQUIRE(aud.setInstrument(6));
    REQUIRE(aud.addDevice(0) == 0);

    const nota::engine::AuditionNoteSpec note{0.0, 0.5, 60, 0.8f};
    const auto frames = aud.render(&note, 1, 120.0, 1.0, 0.5, nota::engine::AuditionSession::kRolling);

    SECTION("AuditionSession renders frames")
    {
        CHECK(frames > 0);
    }
    SECTION("AuditionSession reports positive duration")
    {
        CHECK(aud.seconds() > 0.0);
    }
    SECTION("AuditionSession extracts peaks")
    {
        float peaks[32]{};
        CHECK(aud.peaks(peaks, 16) > 0);
    }
}

TEST_CASE("Preview: cached audition and self-test")
{
    nota::Engine eng;
    auto prev = eng.preview();
    REQUIRE(prev.isValid());

    SECTION("Preview built-in self-test passes")
    {
        CHECK(prev.selfTest());
    }

    nota::engine::AuditionSession aud(48000.0);
    REQUIRE(aud.setInstrument(6));
    REQUIRE(aud.addDevice(0) == 0);
    const nota::engine::AuditionNoteSpec note{0.0, 0.5, 60, 0.8f};
    REQUIRE(aud.render(&note, 1, 120.0, 1.0, 0.5, nota::engine::AuditionSession::kRolling) > 0);
    prev.storeAudition("volt_test", aud);

    SECTION("Preview cached audition stored")
    {
        CHECK(prev.cachedAudition("volt_test"));
    }
    SECTION("Preview plays cached audition")
    {
        CHECK(prev.playCached("volt_test", 0.0));
    }
}

} // namespace
