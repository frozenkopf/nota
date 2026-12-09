// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

#include <catch2/catch_test_macros.hpp>

#include "fixtures/mock_clap.h"
#include "fixtures/test_plugin_common.h"

#include "nota/dsp/PluginContracts.h"
#include "nota/pluginscanner/IPluginFormatBackend.h"
#include "nota/pluginscanner/PluginFormatRegistry.h"
#include "nota/pluginscanner/PluginScannerModule.h"
#include "nota/pluginscanner/wire/ScanWireCodec.h"

#include "nota/core/ConfigFile.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace nota::plugin_test;

TEST_CASE("CLAP: mock backend registry and discovery")
{
    ScopedTempDir tmp("nota-test-pluginscanner-reg");
    const std::string clapBundle = (tmp.path / "MockSynth.clap").string();
    auto mock = std::make_shared<MockClapBackend>(tmp.path, std::vector<std::string>{clapBundle});

    nota::pluginscanner::PluginFormatRegistry registry;
    registry.registerBackend(mock);

    const auto found = registry.find("CLAP");
    REQUIRE(found != nullptr);

    SECTION("descriptor reports the CLAP kind")
    {
        CHECK(found->descriptor().kind == nota::dsp::PluginFormatKind::Clap);
    }
    SECTION("display name is the bundle stem")
    {
        CHECK(found->candidateDisplayName(clapBundle) == "MockSynth");
    }
    SECTION("registry lists exactly one backend and one format")
    {
        CHECK(registry.orderedBackends().size() == 1);
        CHECK(registry.listFormats().size() == 1);
    }
    SECTION("probeInWorker returns the CLAP descriptor")
    {
        std::vector<nota::dsp::PluginDescriptor> probed;
        REQUIRE(found->probeInWorker(clapBundle, probed));
        REQUIRE(probed.size() == 1);
        CHECK(probed[0].format == nota::dsp::PluginFormatKind::Clap);
        CHECK(probed[0].identifier == "CLAP-MockSynth-deadbeef-1234");
    }
    SECTION("unregisterBackend removes the backend")
    {
        REQUIRE(registry.unregisterBackend("CLAP"));
        CHECK(registry.find("CLAP") == nullptr);
    }
}

TEST_CASE("CLAP: scan wire codec round-trip with noisy output")
{
    nota::dsp::PluginDescriptor vst3;
    vst3.identifier = "VST3-Test Gain & EQ-aabbccdd-2a";
    vst3.name = "Test Gain & EQ";
    vst3.descriptiveName = "Test Gain & EQ \"Pro\"";
    vst3.formatName = "VST3";
    vst3.format = nota::dsp::PluginFormatKind::Vst3;
    vst3.category = "Fx|Dynamics";
    vst3.manufacturerName = "Nota & Co";
    vst3.version = "2.1";
    vst3.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/TestGain.vst3";
    vst3.uniqueId = 0x2a;
    vst3.isInstrument = false;
    vst3.numInputChannels = 2;
    vst3.numOutputChannels = 2;
    vst3.serializedXml =
        "<PLUGIN name=\"Test Gain &amp; EQ\" format=\"VST3\" category=\"Fx|Dynamics\" "
        "manufacturer=\"Nota &amp; Co\" version=\"2.1\" file=\"/Library/Audio/Plug-Ins/VST3/TestGain.vst3\" "
        "uniqueId=\"2a\" isInstrument=\"0\" numInputs=\"2\" numOutputs=\"2\" isShell=\"0\" uid=\"0\" "
        "fileTime=\"18c4a00\" infoUpdateTime=\"18c4a01\" hasARAExtension=\"0\"/>";

    nota::dsp::PluginDescriptor clap;
    clap.identifier = "CLAP-Surge-custom-99";
    clap.name = "Surge";
    clap.descriptiveName = "Surge XT";
    clap.formatName = "CLAP";
    clap.format = nota::dsp::PluginFormatKind::Clap;
    clap.category = "Instrument|Synth";
    clap.manufacturerName = "Surge Synth Team";
    clap.version = "1.3.0";
    clap.fileOrIdentifier = "/tmp/Surge XT.clap";
    clap.uniqueId = 0x99;
    clap.isInstrument = true;
    clap.numOutputChannels = 2;

    const std::string framed = "noisy stdout line 1\nnoisy stdout line 2\n" +
                               nota::pluginscanner::encodeScanResults({vst3, clap}) + "\ntrailer\n";
    std::vector<nota::dsp::PluginDescriptor> decoded;
    REQUIRE(nota::pluginscanner::decodeScanResults(framed, decoded));
    REQUIRE(decoded.size() == 2);

    SECTION("VST3 descriptor fields and XML survive")
    {
        CHECK(decoded[0].name == vst3.name);
        CHECK(decoded[0].serializedXml == vst3.serializedXml);
    }
    SECTION("CLAP descriptor fields survive")
    {
        CHECK(decoded[1].identifier == clap.identifier);
        CHECK(decoded[1].format == nota::dsp::PluginFormatKind::Clap);
        CHECK(decoded[1].isInstrument);
    }
}

TEST_CASE("CLAP: catalog migration, missing cleanup and scan paths")
{
    ScopedTempDir tmp("nota-test-pluginscanner-cat");
    const std::string clapBundle = (tmp.path / "MockClap.clap").string();
    const std::string legacyFile = "/nonexistent/legacy.vst3";

    const std::string legacyXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n"
        "<KNOWNPLUGINS>\n"
        "  <PLUGIN name=\"LegacySynth\" format=\"VST3\" category=\"Instrument|Synth\" manufacturer=\"LegacyCo\" "
        "version=\"1.0\" file=\"" +
        legacyFile +
        "\" uniqueId=\"42\" isInstrument=\"1\" numInputs=\"0\" numOutputs=\"2\" isShell=\"0\" "
        "uid=\"0\" fileTime=\"1234\" infoUpdateTime=\"5678\" hasARAExtension=\"1\"/>\n"
        "  <PLUGIN name=\"MockClap\" format=\"CLAP\" category=\"Synth\" manufacturer=\"MockAudio\" version=\"1.0\" "
        "file=\"" +
        clapBundle +
        "\" uniqueId=\"1234\" isInstrument=\"1\" numInputs=\"0\" numOutputs=\"2\" isShell=\"0\" uid=\"0\" "
        "notaId=\"CLAP-MockClap-deadbeef-1234\"/>\n"
        "</KNOWNPLUGINS>\n";
    REQUIRE(nota::core::cfgfile::writeFileAtomic((tmp.path / "plugins.xml").string(), legacyXml));

    auto mockClap = std::make_shared<MockClapBackend>(tmp.path, std::vector<std::string>{clapBundle});
    nota::pluginscanner::PluginFormatRegistry registry;
    registry.registerBackend(mockClap);

    auto catalog = nota::pluginscanner::createCatalog(&registry, tmp.path.string());
    catalog->loadOnce();
    REQUIRE(catalog->count() == 2);

    SECTION("legacy ids are generated and resolved across hash changes")
    {
        const std::string legacyId = catalog->idAt(0);
        CHECK(legacyId.starts_with("VST3-LegacySynth-"));
        CHECK(legacyId.ends_with("-42"));
        CHECK(catalog->indexOfId(legacyId.c_str()) == 0);
        CHECK(catalog->indexOfId("VST3-LegacySynth-deadbeef-42") == 0);
        CHECK(catalog->indexOfId("CLAP-MockClap-deadbeef-1234") == 1);
    }

    SECTION("legacy metadata is preserved losslessly")
    {
        nota::dsp::PluginDescriptor outLegacy;
        REQUIRE(catalog->descriptorAt(0, outLegacy));
        CHECK(outLegacy.serializedXml.find("hasARAExtension=\"1\"") != std::string::npos);
    }

    SECTION("default scan paths are backfilled from the CLAP backend")
    {
        catalog->loadScanPathsOnce();
        CHECK(catalog->scanPathCountFor("CLAP") == 1);
        CHECK(catalog->scanPathAtFor("CLAP", 0) == tmp.path.string());
    }

    SECTION("backend-agnostic cleanup removes only missing bundles")
    {
        const std::string legacyId = catalog->idAt(0);

        mockClap->setExisting({});
        catalog->removeMissingByBackends();

        CHECK(catalog->count() == 1);
        CHECK(catalog->idAt(0) == legacyId);
    }

    SECTION("failed tracking and save/reload round-trip")
    {
        mockClap->setExisting({});
        catalog->removeMissingByBackends();
        REQUIRE(catalog->count() == 1);

        catalog->markFailed("CLAP", clapBundle);
        CHECK(catalog->failedCount() == 1);
        catalog->save();
        catalog->saveFailed();

        auto reloaded = nota::pluginscanner::createCatalog(&registry, tmp.path.string());
        reloaded->loadOnce();
        reloaded->loadFailedOnce();
        CHECK(reloaded->count() == 1);
        CHECK(reloaded->failedCount() == 1);

        nota::dsp::PluginDescriptor reloadedLegacy;
        REQUIRE(reloaded->descriptorAt(0, reloadedLegacy));
        CHECK(reloadedLegacy.serializedXml.find("fileTime=\"1234\"") != std::string::npos);
    }
}
