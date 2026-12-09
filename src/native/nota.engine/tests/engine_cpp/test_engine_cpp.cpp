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
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace
{

struct TempDataDirGuard {
    std::filesystem::path dir;
    std::string prevDataDir;
    bool hadPrevDataDir = false;

    explicit TempDataDirGuard(const char *suffix)
    {
        if (const char *prev = std::getenv("NOTA_DATA_DIR")) {
            prevDataDir = prev;
            hadPrevDataDir = true;
        }
        dir = std::filesystem::temp_directory_path() / suffix;
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        setDataDirEnv(dir.string().c_str());
    }
    ~TempDataDirGuard()
    {
        setDataDirEnv(hadPrevDataDir ? prevDataDir.c_str() : nullptr);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }

  private:
    static void setDataDirEnv(const char *value)
    {
#if defined(_WIN32)
        _putenv_s("NOTA_DATA_DIR", value ? value : "");
#else
        if (value != nullptr)
            setenv("NOTA_DATA_DIR", value, 1);
        else
            unsetenv("NOTA_DATA_DIR");
#endif
    }
};

TEST_CASE("Engine: plugin catalog wiring in C++ Engine")
{
    TempDataDirGuard guard("nota_engine_cpp_catalog_test");
    {
        std::ofstream out(guard.dir / "plugins.xml", std::ios::binary);
        out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<KNOWNPLUGINS>\n"
               "  <PLUGIN name=\"MockSynth\" format=\"VST3\" category=\"Synth\" manufacturer=\"Nota\" "
               "version=\"1.0\" file=\"/nonexistent/MockSynth.vst3\" uniqueId=\"1111\" isInstrument=\"1\" "
               "numInputs=\"0\" numOutputs=\"2\" isShell=\"0\" uid=\"1111\"/>\n"
               "  <PLUGIN name=\"MockFx\" format=\"VST3\" category=\"Effect\" manufacturer=\"Nota\" "
               "version=\"1.0\" file=\"/nonexistent/MockFx.vst3\" uniqueId=\"2222\" isInstrument=\"0\" "
               "numInputs=\"2\" numOutputs=\"2\" isShell=\"0\" uid=\"2222\"/>\n"
               "</KNOWNPLUGINS>\n";
    }

    nota::Engine eng;
    auto pluginTr = eng.tracks().addPluginInstrument(0);
    // C++ Engine::Engine wires shared catalog for addPluginInstrument
    REQUIRE(pluginTr.isValid());

    SECTION("Plugin instrument track uses catalog entry name")
    {
        CHECK(pluginTr.devices().instrument().name() == "MockSynth");
    }

    const int32_t fxIdx = pluginTr.devices().addPlugin(1);
    SECTION("C++ Engine::Engine wires shared catalog for DeviceChain::addPlugin")
    {
        CHECK(fxIdx == 0);
    }
    SECTION("Plugin effect uses catalog entry name")
    {
        REQUIRE(fxIdx == 0);
        CHECK(pluginTr.devices().device(fxIdx).name() == "MockFx");
    }

    SECTION("Out-of-bounds plugin catalog index fails cleanly")
    {
        CHECK_FALSE(eng.tracks().addPluginInstrument(99).isValid());
    }

    SECTION("Plugin test track removes cleanly")
    {
        CHECK(eng.tracks().remove(pluginTr.id()));
    }
}

TEST_CASE("Engine: lifecycle")
{
    auto eng = std::make_unique<nota::Engine>();

    SECTION("Engine constructs valid")
    {
        CHECK(eng->isValid());
    }

    SECTION("Engine::version non-empty")
    {
        const char *version = nota::Engine::version();
        REQUIRE(version != nullptr);
        CHECK(std::strlen(version) > 0);
    }

    SECTION("Moved Engine and weak handle expiration")
    {
        REQUIRE(eng->isValid());
        auto t = eng->transport();
        REQUIRE(t.isValid());

        nota::Engine moved = std::move(*eng);
        CHECK_FALSE(eng->isValid()); // Moved-from Engine invalidates
        CHECK(moved.isValid());      // Moved-to Engine remains valid
        CHECK(t.isValid());          // Weak handle stays alive via moved Engine

        eng.reset();
        {
            auto scoped = std::make_unique<nota::Engine>(std::move(moved));
            CHECK(t.isValid()); // Weak handle valid while Engine alive
            scoped.reset();
        }
        CHECK_FALSE(t.isValid()); // Transport weak handle expires after Engine destruction
    }
}

TEST_CASE("Engine: built-in diagnostics self-tests")
{
    nota::Engine eng;
    auto diag = eng.diagnostics();
    REQUIRE(diag.isValid());

    SECTION("xrunSelfTest passes")
    {
        CHECK(diag.xrunSelfTest());
    }
    SECTION("graphRetireSelfTest passes")
    {
        CHECK(diag.graphRetireSelfTest());
    }
    SECTION("automationSelfTest passes")
    {
        CHECK(diag.automationSelfTest());
    }
    SECTION("tempoLaneSelfTest passes")
    {
        CHECK(diag.tempoLaneSelfTest() == 0);
    }
    SECTION("masterAutomationSelfTest passes")
    {
        CHECK(diag.masterAutomationSelfTest() == 0);
    }
    SECTION("automationCurveSelfTest passes")
    {
        CHECK(diag.automationCurveSelfTest());
    }
    SECTION("automationWriteSelfTest passes")
    {
        CHECK(diag.automationWriteSelfTest());
    }
    SECTION("automationDeviceRemapSelfTest passes")
    {
        CHECK(diag.automationDeviceRemapSelfTest());
    }
    SECTION("midiCtlSelfTest passes")
    {
        CHECK(diag.midiCtlSelfTest() == 0);
    }
    SECTION("pluginAutomationSelfTest passes")
    {
        CHECK(diag.pluginAutomationSelfTest());
    }
    SECTION("modulationSelfTest passes")
    {
        CHECK(diag.modulationSelfTest());
    }
    SECTION("rackSelfTest passes")
    {
        CHECK(diag.rackSelfTest());
    }
    SECTION("rackDeviceSelfTest passes")
    {
        CHECK(diag.rackDeviceSelfTest());
    }
    SECTION("timedEventsSelfTest passes")
    {
        CHECK(diag.timedEventsSelfTest());
    }
    SECTION("articulationSelfTest passes")
    {
        CHECK(diag.articulationSelfTest() == 0);
    }
    SECTION("drumRackSelfTest passes")
    {
        CHECK(diag.drumRackSelfTest());
    }
    SECTION("audioRecordSelfTest passes")
    {
        CHECK(diag.audioRecordSelfTest());
    }
    SECTION("sessionAudioRecordSelfTest passes")
    {
        CHECK(diag.sessionAudioRecordSelfTest());
    }
    SECTION("monitorSharedClockSelfTest passes")
    {
        CHECK(diag.monitorSharedClockSelfTest());
    }
    SECTION("sessionPassSelfTest passes")
    {
        CHECK(nota::Engine::Diagnostics::sessionPassSelfTest() == 0);
    }
    SECTION("midiSurfaceSelfTest passes")
    {
        CHECK(nota::Engine::Diagnostics::midiSurfaceSelfTest() == 0);
    }
    SECTION("mixUndoSelfTest passes")
    {
        CHECK(eng.history().mixUndoSelfTest());
    }
    SECTION("presetTagSelfTest passes")
    {
        CHECK(eng.history().presetTagSelfTest());
    }
}

} // namespace
