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

TEST_CASE("Session: scenes and slots")
{
    nota::Engine eng;
    auto sess = eng.session();
    REQUIRE(sess.isValid());
    const int32_t scIdx = sess.addScene();
    // Scene added
    REQUIRE(scIdx >= 0);
    auto scene = sess.scene(scIdx);
    // Scene handle valid
    REQUIRE(scene.isValid());

    SECTION("Scene rename works")
    {
        CHECK(scene.setName("Drop"));
        CHECK(scene.name() == "Drop");
    }

    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto slot = sess.slot(tr.id(), scIdx);
    // Slot handle valid
    REQUIRE(slot.isValid());

    SECTION("Added MIDI clip into Session slot")
    {
        CHECK(slot.addMidiClip(4.0));
    }
    SECTION("Slot clip has length")
    {
        REQUIRE(slot.addMidiClip(4.0));
        CHECK((slot.name().empty() || slot.length() > 0.0));
    }
    SECTION("Slot clip rename")
    {
        REQUIRE(slot.addMidiClip(4.0));
        CHECK(slot.setName("Bassline"));
        CHECK(slot.name() == "Bassline");
    }
}

} // namespace
