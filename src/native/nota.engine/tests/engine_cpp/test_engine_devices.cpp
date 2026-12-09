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

TEST_CASE("Devices: MIDI effect in chain")
{
    nota::Engine eng;
    auto tr = eng.tracks().addInstrument("volt");
    REQUIRE(tr.isValid());
    auto chain = tr.devices();
    REQUIRE(chain.isValid());

    const int32_t arpIdx = chain.addMidiEffect("arpeggiator");
    // Added MIDI effect by slug
    REQUIRE(arpIdx == 0);
    auto arp = chain.midiEffect(arpIdx);

    SECTION("MidiEffect Device handle valid")
    {
        CHECK(arp.isValid());
    }
    SECTION("MidiEffect has params")
    {
        CHECK(arp.paramCount() > 0);
    }
}

} // namespace
