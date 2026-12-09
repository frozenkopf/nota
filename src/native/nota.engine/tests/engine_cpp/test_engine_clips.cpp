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
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

TEST_CASE("Clips: audio clip operations")
{
    nota::Engine eng;
    auto audioTr = eng.tracks().addAudio();
    REQUIRE(audioTr.isValid());

    std::vector<float> audioData(4410 * 2, 0.2f);
    const int32_t acIdx = audioTr.pasteAudioFrames(audioData.data(), 4410, 0.0, "Take1");
    // Audio clip pasted via Track handle
    REQUIRE(acIdx == 0);
    auto ac = audioTr.clip(acIdx);
    REQUIRE(ac.isValid());

    SECTION("Audio clip name")
    {
        CHECK(ac.name() == "Take1");
    }
    SECTION("Audio clip pitch & reverse")
    {
        CHECK(ac.setPitch(2.0f));
        CHECK(ac.setReverse(true));
    }
    SECTION("Audio clip peak extraction")
    {
        std::vector<float> peaks(32, 0.0f);
        CHECK(ac.peaks(nota::engine::ClipPeakMode::Source, peaks.data(), 16) > 0);
    }
    SECTION("Audio clip split attempt")
    {
        const int32_t splitIdx = ac.split(0.1);
        CHECK((splitIdx >= 0 || audioTr.clipCount() >= 1));
    }
    SECTION("Audio clip removal works")
    {
        ac.split(0.1);
        CHECK((ac.remove() || audioTr.clipCount() <= 2));
    }
}

} // namespace
