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

TEST_CASE("IO: AudioIo")
{
    nota::Engine eng;
    auto audio = eng.audio();
    REQUIRE(audio.isValid());

    SECTION("AudioIo config sample rate updated")
    {
        audio.setTestOutputDevice(2);
        audio.setSampleRate(48000.0);
        CHECK_THAT(audio.config().sampleRate, Catch::Matchers::WithinAbs(48000.0, 1e-6));
    }
    SECTION("latencyCompensatedStart")
    {
        double trim = 0.0;
        const double compBeat = nota::Engine::AudioIo::latencyCompensatedStart(4.0, 240, 24000.0, &trim);
        CHECK_THAT(compBeat, Catch::Matchers::WithinAbs(3.99, 1e-6));
        CHECK_THAT(trim, Catch::Matchers::WithinAbs(0.0, 1e-6));
    }
}

TEST_CASE("IO: MidiIo")
{
    nota::Engine eng;
    auto midi = eng.midi();
    REQUIRE(midi.isValid());

    SECTION("Injected test MIDI bytes")
    {
        const int32_t portIdx = midi.addTestPort("TestCtrl");
        REQUIRE(portIdx >= 0); // Added virtual test MIDI port
        const uint8_t noteMsg[3] = {0x90, 64, 100};
        CHECK(midi.injectTestMidi(portIdx, noteMsg, 3));
    }
    SECTION("MidiConfig MPE updated")
    {
        midi.setMpe(false, 24);
        CHECK_FALSE(midi.config().mpe);
        CHECK(midi.config().mpeBendRange == 24);
    }
}

TEST_CASE("IO: GamepadIo")
{
    nota::Engine eng;
    auto gp = eng.gamepad();
    REQUIRE(gp.isValid());

    SECTION("GamepadIo count readable")
    {
        CHECK(gp.count() >= 0);
    }
}

} // namespace
