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

TEST_CASE("History: structural undo/redo")
{
    nota::Engine eng;
    auto hist = eng.history();
    REQUIRE(hist.isValid());

    const int32_t beforeTracks = eng.tracks().count();
    auto extra = eng.tracks().addAudio();
    // Track added for undo test
    REQUIRE(eng.tracks().count() == beforeTracks + 1);
    REQUIRE(extra.isValid());

    SECTION("Undo removes newly added track")
    {
        REQUIRE(hist.canUndo());
        REQUIRE(hist.undo());
        CHECK(eng.tracks().count() == beforeTracks);
        CHECK_FALSE(extra.isValid()); // Track handle invalid after undo
    }
    SECTION("Redo restores track")
    {
        REQUIRE(hist.canUndo());
        REQUIRE(hist.undo());
        REQUIRE(hist.canRedo());
        REQUIRE(hist.redo());
        CHECK(eng.tracks().count() == beforeTracks + 1);
    }
}

TEST_CASE("History: mix gesture is undoable")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto hist = eng.history();
    REQUIRE(hist.isValid());

    const nota::engine::MixTargetSpec mixTarget{nota::engine::MixTargetKind::TrackVolume, tr.id(), -1, -1};
    const int32_t gh = hist.beginMixGesture(&mixTarget, 1);
    // Mix gesture opened
    REQUIRE(gh > 0);
    tr.setVolume(0.35f);
    hist.endMixGesture(gh);

    CHECK(hist.canUndo());
    CHECK(hist.undo());
}

} // namespace
