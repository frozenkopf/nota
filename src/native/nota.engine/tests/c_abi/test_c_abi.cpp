// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

// Tests bout-en-bout de l'ABI C de `libnota_engine` (`modules/c_abi/`).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "nota/nota_engine.h"
#include <nota/math/Constants.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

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

} // namespace

TEST_CASE("C ABI: engine lifecycle and self-tests")
{
    REQUIRE(nota_engine_version() != nullptr);
    CHECK(std::strlen(nota_engine_version()) > 0);
    CHECK(nota_asio_selftest() == 1);

    NotaEngine *eng = nota_engine_create();
    REQUIRE(eng != nullptr);

    CHECK(nota_engine_preset_tag_selftest(eng) == 1);

    nota_engine_destroy(eng);
}

TEST_CASE("C ABI: transport, pan law and sections")
{
    NotaEngine *eng = nota_engine_create();
    REQUIRE(eng != nullptr);

    CHECK(nota_transport_set_bpm(eng, 128.0) == NOTA_OK);
    std::vector<float> tmp(512, 0.0f);
    CHECK(nota_engine_render_offline_at(eng, tmp.data(), 256, 48000.0) == NOTA_OK);
    CHECK_THAT(nota_transport_bpm(eng), Catch::Matchers::WithinAbs(128.0, 1e-6));
    CHECK_THAT(nota_tempo_bpm_at(eng, 0.0), Catch::Matchers::WithinAbs(128.0, 1e-6));

    CHECK(nota_engine_set_pan_law(eng, 1, 0) == NOTA_OK);
    CHECK(nota_engine_pan_law(eng) == 1);

    const NotaSection sections[2] = {
        {0.0, 8.0, "Intro"},
        {8.0, 16.0, "Drop"},
    };
    CHECK(nota_engine_set_sections(eng, sections, 2, 0) == NOTA_OK);
    CHECK(nota_engine_section_count(eng) == 2);
    CHECK(std::strcmp(nota_engine_section_name(eng, 0), "Intro") == 0);
    CHECK(std::strcmp(nota_engine_section_name(eng, 1), "Drop") == 0);
    CHECK_THAT(nota_engine_section_start(eng, 1), Catch::Matchers::WithinAbs(8.0, 1e-6));
    CHECK_THAT(nota_engine_section_length(eng, 1), Catch::Matchers::WithinAbs(16.0, 1e-6));

    const int32_t ports = nota_midi_port_count(eng);
    CHECK(ports >= 0);

    nota_engine_destroy(eng);
}

TEST_CASE("C ABI: preset tag surfaces across devices")
{
    NotaEngine *eng = nota_engine_create();
    REQUIRE(eng != nullptr);

    const int32_t voltTrack = nota_engine_add_volt_synth_track(eng);
    REQUIRE(voltTrack > 0);

    // Surfaces de tag de preset : 0 = Audio FX, 1 = Instrument, 2 = MIDI FX.
    const int32_t midiFxIdx = nota_track_add_midi_effect(eng, voltTrack, 1);
    const int32_t fxIdx = nota_track_add_builtin_device(eng, voltTrack, 1);
    REQUIRE(midiFxIdx >= 0);
    REQUIRE(fxIdx >= 0);

    CHECK(std::strlen(nota_device_name(eng, voltTrack, -1)) > 0);
    CHECK(std::strlen(nota_device_name(eng, voltTrack, fxIdx)) > 0);

    const int32_t instTag = nota_track_device_set_preset_tag(eng, voltTrack, 1, 0, "inst.p", "Inst", nullptr, 0);
    const int32_t fxTag = nota_track_device_set_preset_tag(eng, voltTrack, 0, fxIdx, "fx.p", "FX", nullptr, 0);
    const int32_t mfxTag = nota_track_device_set_preset_tag(eng, voltTrack, 2, midiFxIdx, "mfx.p", "MFX", nullptr, 0);
    CHECK(instTag > 0);
    CHECK(fxTag > 0);
    CHECK(mfxTag > 0);
    CHECK(nota_track_device_preset_tag(eng, voltTrack, 1, 0) == instTag);
    CHECK(nota_track_device_preset_tag(eng, voltTrack, 0, fxIdx) == fxTag);
    CHECK(nota_track_device_preset_tag(eng, voltTrack, 2, midiFxIdx) == mfxTag);
    CHECK(nota_track_device_preset_modified(eng, voltTrack, 1, 0) == 0);

    // Une piste non-Aurora renvoie 0 pour nota_track_aurora_table_info.
    NotaAuroraTableInfo nonAuroraInfo{};
    CHECK(nota_track_aurora_table_info(eng, voltTrack, 0, &nonAuroraInfo) == 0);

    nota_engine_destroy(eng);
}

TEST_CASE("C ABI: Aurora wavetable state sizing and caps")
{
    NotaEngine *eng = nota_engine_create();
    REQUIRE(eng != nullptr);

    const int32_t auroraTrack = nota_engine_add_wavetable_synth_track(eng);
    REQUIRE(auroraTrack > 0);

    std::vector<float> frame(2048, 0.0f);
    for (size_t i = 0; i < frame.size(); ++i)
        frame[i] = std::sin(static_cast<float>(i) * nota::math::tau<float> / 2048.0f) * 0.5f;
    NotaAuroraTable *table = nullptr;
    CHECK(nota_aurora_table_from_frames(frame.data(), 1, "Sine", 1, &table) == NOTA_AURORA_OK);
    REQUIRE(table != nullptr);

    CHECK(nota_track_aurora_set_table(eng, auroraTrack, 0, table, 0) == 1);
    nota_aurora_table_free(table);

    NotaAuroraTableInfo auroraInfo{};
    CHECK(nota_track_aurora_table_info(eng, auroraTrack, 0, &auroraInfo) == 1);
    CHECK(auroraInfo.frames == 1);

    const int32_t stateBytes = nota_track_aurora_state(eng, auroraTrack, 1, nullptr, 0);
    CHECK(stateBytes > 0);
    std::vector<uint8_t> smallBuf(static_cast<size_t>(stateBytes > 1 ? stateBytes - 1 : 0), 0xAAu);
    if (!smallBuf.empty()) {
        CHECK(nota_track_aurora_state(
                  eng, auroraTrack, 1, smallBuf.data(), static_cast<int32_t>(smallBuf.size())) == stateBytes);
        CHECK(smallBuf[0] == 0xAAu);
    }
    std::vector<uint8_t> fullBuf(static_cast<size_t>(stateBytes), 0u);
    CHECK(nota_track_aurora_state(eng, auroraTrack, 1, fullBuf.data(), stateBytes) == stateBytes);

    nota_engine_destroy(eng);
}

TEST_CASE("C ABI: offline render produces audio and meters reflect it")
{
    NotaEngine *eng = nota_engine_create();
    REQUIRE(eng != nullptr);

    const int32_t voltTrack = nota_engine_add_volt_synth_track(eng);
    REQUIRE(voltTrack > 0);

    const int32_t clip = nota_track_add_midi_clip(eng, voltTrack, 0.0, 4.0);
    REQUIRE(clip >= 0);
    const NotaNoteData note{60, 0.0, 2.0, 0.9f, 0, 0, 0};
    CHECK(nota_clip_set_notes(eng, voltTrack, clip, &note, 1) == NOTA_OK);

    CHECK(nota_transport_seek(eng, 0.0) == NOTA_OK);
    CHECK(nota_transport_play(eng) == NOTA_OK);
    std::vector<float> audio(2 * 4096, 0.0f);
    CHECK(nota_engine_render_offline_at(eng, audio.data(), 4096, 48000.0) == NOTA_OK);
    CHECK(bufferRms(audio) > 1e-4);

    NotaMeter masterMeter{};
    CHECK(nota_engine_master_meter(eng, &masterMeter) == NOTA_OK);
    CHECK(masterMeter.peak_l > 0.0f);
    NotaTrackMeterEntry entries[8]{};
    CHECK(nota_engine_read_track_meters(eng, entries, 8));
    CHECK(nota_session_slot_state(eng, voltTrack, 0) == 0);
    CHECK(nota_engine_session_pass_spans(eng, nullptr, 0) >= 0);

    CHECK(nota_transport_stop(eng) == NOTA_OK);
    nota_engine_destroy(eng);
}

TEST_CASE("C ABI: audition rig renders and reports peaks")
{
    NotaAudition *rig = nota_audition_create(48000.0);
    REQUIRE(rig != nullptr);

    CHECK(nota_audition_set_instrument(rig, 6) == 1);
    const NotaAuditionNote note{0.0, 0.25, 60, 0.8f};
    const int64_t rendered = nota_audition_render(rig, &note, 1, 120.0, 0.5, 0.25, 0);
    CHECK(rendered > 0);
    float peaks[32]{};
    CHECK(nota_audition_peaks(rig, peaks, 16) > 0);

    nota_audition_destroy(rig);
}

TEST_CASE("C ABI: plugin formats and per-format scan paths")
{
    const auto tmp = std::filesystem::temp_directory_path() / "nota_c_abi_plugin_formats_test";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp);
    nota_set_data_dir(tmp.string().c_str());

    const int32_t fmtCount = nota_pluginhost_format_count();
    CHECK(fmtCount >= 2);
    bool sawVst3 = false;
    bool sawVst2 = false;
    for (int32_t i = 0; i < fmtCount; ++i) {
        const char *id = nota_pluginhost_format_id(i);
        CHECK(id != nullptr);
        if (id != nullptr) {
            const std::string s(id);
            if (s == "VST3") {
                sawVst3 = true;
                CHECK(nota_pluginhost_format_is_file_based(id) == 1);
            }
            if (s == "VST2") {
                sawVst2 = true;
                CHECK(nota_pluginhost_format_is_file_based(id) == 1);
            }
            CHECK(nota_pluginhost_format_display_name(id) != nullptr);
        }
    }
    CHECK(sawVst3);
    CHECK(sawVst2);
    CHECK(nota_pluginhost_format_id(fmtCount) == nullptr);

    const std::string extraVst2 = (tmp / "custom-vst2").string();
    std::filesystem::create_directories(extraVst2);
    const int32_t vst3Before = nota_pluginhost_scan_path_count_for("VST3");
    const int32_t vst2Before = nota_pluginhost_scan_path_count_for("VST2");
    CHECK(nota_pluginhost_add_scan_path_for("VST2", extraVst2.c_str()) == NOTA_OK);
    CHECK(nota_pluginhost_scan_path_count_for("VST2") == vst2Before + 1);
    CHECK(nota_pluginhost_scan_path_count_for("VST3") == vst3Before);
    CHECK(nota_pluginhost_add_scan_path_for("CLAP", extraVst2.c_str()) == NOTA_ERR_INVALID_ARG);

    std::filesystem::remove_all(tmp);
}
