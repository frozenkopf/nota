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

double bufferRms(const std::vector<float> &buf)
{
    if (buf.empty())
        return 0.0;
    double sum = 0.0;
    for (float s : buf)
        sum += static_cast<double>(s) * static_cast<double>(s);
    return std::sqrt(sum / static_cast<double>(buf.size()));
}

TEST_CASE("Tracks: collection and track creation")
{
    nota::Engine eng;
    auto tracks = eng.tracks();
    REQUIRE(tracks.isValid());

    SECTION("Master track valid")
    {
        auto master = tracks.master();
        REQUIRE(master.isValid());
        CHECK(master.id() == nota::engine::kMasterTrackId);
    }

    SECTION("All track types created")
    {
        auto audioTr = tracks.addAudio();
        auto instTr = tracks.addInstrument("volt");
        auto grpTr = tracks.addGroup();
        auto retTr = tracks.addReturn();
        CHECK(audioTr.isValid());
        CHECK(instTr.isValid());
        CHECK(grpTr.isValid());
        CHECK(retTr.isValid());
    }

    SECTION("Track count reflects created tracks (master excluded)")
    {
        tracks.addAudio();
        tracks.addInstrument("volt");
        tracks.addGroup();
        tracks.addReturn();
        CHECK(tracks.count() == 4);
    }
}

TEST_CASE("Tracks: name, color, group and send")
{
    nota::Engine eng;
    auto tracks = eng.tracks();
    auto audioTr = tracks.addAudio();
    auto grpTr = tracks.addGroup();
    REQUIRE(audioTr.isValid());
    REQUIRE(grpTr.isValid());

    SECTION("Set/read audio track name")
    {
        CHECK(audioTr.setName("Drums"));
        CHECK(audioTr.name() == "Drums");
    }
    SECTION("Set/get track color index")
    {
        CHECK(audioTr.setColorIndex(3));
        CHECK(audioTr.colorIndex() == 3);
    }
    SECTION("Group assignment succeeds")
    {
        CHECK(audioTr.setGroup(grpTr.id()));
    }
    SECTION("Send level roundtrip")
    {
        audioTr.setSend(0, 0.5f);
        CHECK_THAT(audioTr.send(0), Catch::Matchers::WithinAbs(0.5, 1e-5));
    }
}

TEST_CASE("Tracks: MIDI clip and offline render")
{
    nota::Engine eng;
    auto instTr = eng.tracks().addInstrument("volt");
    REQUIRE(instTr.isValid());

    const int32_t mcIdx = instTr.addMidiClip(0.0, 2.0);
    // MIDI clip added
    REQUIRE(mcIdx == 0);
    auto mc = instTr.clip(mcIdx);
    // MIDI clip handle valid
    REQUIRE(mc.isValid());

    nota::engine::NoteData note{};
    note.pitch = 60;
    note.startBeat = 0.0;
    note.lengthBeats = 1.5;
    note.velocity = 0.9f;

    SECTION("MIDI note stored in clip")
    {
        CHECK(mc.setNotes(&note, 1));
        CHECK(mc.noteCount() == 1);
    }

    SECTION("Volt synth renders non-silent offline audio")
    {
        REQUIRE(mc.setNotes(&note, 1));

        eng.transport().setBpm(120.0);
        eng.transport().seekBeats(0.0);
        eng.transport().play();
        std::vector<float> out(4096 * 2, 0.0f);
        eng.diagnostics().renderOffline(out.data(), 4096, 48000.0);
        CHECK(bufferRms(out) > 1e-3);
        eng.transport().stop();
    }
}

TEST_CASE("Tracks: weak handles expire after track removal")
{
    nota::Engine eng;
    auto tracks = eng.tracks();
    auto instTr = tracks.addInstrument("volt");
    REQUIRE(instTr.isValid());
    auto mc = instTr.clip(instTr.addMidiClip(0.0, 2.0));
    REQUIRE(mc.isValid());

    REQUIRE(tracks.remove(instTr.id())); // Remove instrument track
    CHECK_FALSE(instTr.isValid());       // Removed Track weak handle expires
    CHECK_FALSE(mc.isValid());           // Removed track's Clip weak handle expires
}

} // namespace
